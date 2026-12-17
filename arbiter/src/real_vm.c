#include "real_vm.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RVM_REGISTER_COUNT 16
#define RVM_MEMORY_SIZE 256
#define RVM_VERSION 1

enum {
    RVM_OP_HALT = 0,
    RVM_OP_LDA = 1,
    RVM_OP_MOV = 2,
    RVM_OP_ADD = 3,
    RVM_OP_SUB = 4,
    RVM_OP_MUL = 5,
    RVM_OP_DIV = 6,
    RVM_OP_PRINT = 7,
    RVM_OP_STA = 8,
    RVM_OP_LDM = 9,
    RVM_OP_JMP = 10,
    RVM_OP_BEQ = 11,
    RVM_OP_BNE = 12,
    RVM_OP_BLT = 13,
    RVM_OP_BGT = 14,
    RVM_OP_BLE = 15,
    RVM_OP_BGE = 16,
    RVM_OP_INC = 17,
    RVM_OP_DEC = 18,
    RVM_OP_PUSH = 19,
    RVM_OP_POP = 20,
    RVM_OP_CALL = 21,
    RVM_OP_RET = 22,
    RVM_OP_ENTER = 23,
    RVM_OP_LEAVE = 24,
    RVM_OP_LDL = 25,
    RVM_OP_STL = 26,
    RVM_OP_LDR = 27,
    RVM_OP_STR = 28,
};

static lisp_value *vm_field(lisp_value *record, const char *key) {
    if (!record || record->type != LISP_CONS) return NULL;
    for (lisp_value *cur = record->data.cons.cdr; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *entry = cur->data.cons.car;
        if (entry && entry->type == LISP_CONS &&
            entry->data.cons.car->type == LISP_SYMBOL &&
            strcmp(entry->data.cons.car->data.symbol, key) == 0)
            return entry;
    }
    return NULL;
}

static lisp_value *vm_field_values(lisp_value *field) {
    if (!field || field->type != LISP_CONS) return NULL;
    lisp_value *values = field->data.cons.cdr;
    if (!values || values->type != LISP_CONS) return NULL;
    return values->data.cons.car;
}

static bool vm_extract_words(lisp_value *values, uint32_t **out, size_t *count) {
    if (!values || (values->type != LISP_NIL && values->type != LISP_CONS))
        return false;
    size_t length = 0;
    for (lisp_value *cur = values; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr)
        length++;
    uint32_t *words = NULL;
    if (length > 0) {
        words = malloc(length * sizeof(uint32_t));
        if (!words) return false;
    }
    size_t index = 0;
    for (lisp_value *cur = values; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *item = cur->data.cons.car;
        if (!item || item->type != LISP_NUMBER) {
            free(words);
            return false;
        }
        double number = item->data.number;
        if (!isfinite(number) || number < 0.0 || number > 4294967295.0 ||
            floor(number) != number) {
            free(words);
            return false;
        }
        words[index++] = (uint32_t)number;
    }
    *out = words;
    *count = length;
    return true;
}

static void vm_set_value(lisp_value **slot, lisp_value *value) {
    if (!value) value = lisp_nil();
    lisp_value *old = *slot;
    *slot = lisp_retain(value);
    if (old && old->type != LISP_NIL) lisp_release(&old);
}

static void vm_release_values(lisp_value **values, size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (values[i] && values[i]->type != LISP_NIL)
            lisp_release(&values[i]);
        values[i] = lisp_nil();
    }
}

static lisp_value *vm_append_output(lisp_value *outputs, lisp_value **tail,
                                    lisp_value *value) {
    lisp_value *cell = lisp_cons(value, lisp_nil());
    if (!cell) return outputs;
    if (*tail) (*tail)->data.cons.cdr = cell;
    else outputs = cell;
    *tail = cell;
    return outputs;
}

static bool vm_branch_compare(unsigned op, lisp_value *left, lisp_value *right,
                               bool *taken, const char **error) {
    if (!left || left->type != LISP_NUMBER ||
        !right || right->type != LISP_NUMBER) {
        *error = "rvm: branch comparison requires numeric registers";
        return false;
    }
    double a = left->data.number;
    double b = right->data.number;
    if (op == RVM_OP_BEQ) *taken = a == b;
    else if (op == RVM_OP_BNE) *taken = a != b;
    else if (op == RVM_OP_BLT) *taken = a < b;
    else if (op == RVM_OP_BGT) *taken = a > b;
    else if (op == RVM_OP_BLE) *taken = a <= b;
    else *taken = a >= b;
    return true;
}

typedef struct {
    lisp_value **values;
    size_t count;
    size_t capacity;
} VmStack;

typedef struct {
    uint32_t *values;
    size_t count;
    size_t capacity;
} VmCallStack;

typedef struct {
    size_t previous_fp;
    size_t local_count;
} VmFrame;

typedef struct {
    VmFrame *values;
    size_t count;
    size_t capacity;
} VmFrames;

static bool vm_stack_push(VmStack *stack, lisp_value *value) {
    if (stack->count >= stack->capacity) {
        size_t next = stack->capacity ? stack->capacity * 2 : 64;
        lisp_value **grown = realloc(stack->values, next * sizeof(lisp_value *));
        if (!grown) return false;
        stack->values = grown;
        stack->capacity = next;
    }
    stack->values[stack->count++] = lisp_retain(value ? value : lisp_nil());
    return true;
}

static bool vm_frame_push(VmFrames *frames, size_t previous_fp, size_t local_count) {
    if (frames->count >= frames->capacity) {
        size_t next = frames->capacity ? frames->capacity * 2 : 16;
        VmFrame *grown = realloc(frames->values, next * sizeof(VmFrame));
        if (!grown) return false;
        frames->values = grown;
        frames->capacity = next;
    }
    frames->values[frames->count].previous_fp = previous_fp;
    frames->values[frames->count].local_count = local_count;
    frames->count++;
    return true;
}

static bool vm_address_value(lisp_value *value, unsigned *address) {
    if (!value || value->type != LISP_NUMBER) return false;
    double number = value->data.number;
    if (!isfinite(number) || number < 0.0 || number >= RVM_MEMORY_SIZE ||
        floor(number) != number)
        return false;
    *address = (unsigned)number;
    return true;
}

static bool vm_call_push(VmCallStack *stack, uint32_t return_ip) {
    if (stack->count >= stack->capacity) {
        size_t next = stack->capacity ? stack->capacity * 2 : 32;
        uint32_t *grown = realloc(stack->values, next * sizeof(uint32_t));
        if (!grown) return false;
        stack->values = grown;
        stack->capacity = next;
    }
    stack->values[stack->count++] = return_ip;
    return true;
}

static lisp_value *vm_execute(lisp_env *env, lisp_value *args) {
    (void)env;
    if (!args || args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("rvm-run expects one bytecode value");
        return lisp_nil();
    }
    lisp_value *program = args->data.cons.car;
    if (!program || program->type != LISP_CONS ||
        program->data.cons.car->type != LISP_SYMBOL ||
        strcmp(program->data.cons.car->data.symbol, "rvm-code") != 0) {
        lisp_transaction_error("rvm-run expects (rvm-code ...) bytecode");
        return lisp_nil();
    }
    lisp_value *version_field = vm_field(program, "version");
    lisp_value *words_field = vm_field(program, "words");
    lisp_value *consts_field = vm_field(program, "consts");
    lisp_value *version_values = vm_field_values(version_field);
    if (!version_values || version_values->type != LISP_NUMBER ||
        version_values->data.number != RVM_VERSION) {
        lisp_transaction_error("rvm-run: unsupported bytecode version");
        return lisp_nil();
    }
    uint32_t *words = NULL;
    size_t word_count = 0;
    lisp_value *words_values = vm_field_values(words_field);
    if (!vm_extract_words(words_values, &words, &word_count) || word_count == 0) {
        free(words);
        lisp_transaction_error("rvm-run: invalid bytecode words");
        return lisp_nil();
    }
    lisp_value *consts = vm_field_values(consts_field);
    size_t const_count = 0;
    for (lisp_value *cur = consts; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr)
        const_count++;

    lisp_gc_pause();
    lisp_value *registers[RVM_REGISTER_COUNT];
    lisp_value *memory[RVM_MEMORY_SIZE];
    for (size_t i = 0; i < RVM_REGISTER_COUNT; i++) registers[i] = lisp_nil();
    for (size_t i = 0; i < RVM_MEMORY_SIZE; i++) memory[i] = lisp_nil();
    lisp_value *outputs = lisp_nil();
    lisp_value *output_tail = NULL;
    VmStack data_stack = {0};
    VmCallStack call_stack = {0};
    VmFrames frames = {0};
    size_t fp = 0;
    size_t ip = 0;
    bool ok = true;
    bool halted = false;

    while (ok && ip < word_count) {
        uint32_t word = words[ip++];
        unsigned op = (word >> 24) & 0xffu;
        unsigned a = (word >> 16) & 0xffu;
        unsigned b = (word >> 8) & 0xffu;
        unsigned c = word & 0xffu;
        if (op == RVM_OP_HALT) {
            halted = true;
            break;
        } else if (op == RVM_OP_ENTER) {
            if (!vm_frame_push(&frames, fp, a)) {
                lisp_transaction_error("rvm: out of memory growing frame stack");
                ok = false;
                break;
            }
            fp = data_stack.count;
            for (unsigned i = 0; i < a; i++) {
                if (!vm_stack_push(&data_stack, lisp_nil())) {
                    lisp_transaction_error("rvm: out of memory allocating locals");
                    ok = false;
                    break;
                }
            }
            if (!ok) break;
        } else if (op == RVM_OP_LEAVE) {
            if (frames.count == 0) {
                lisp_transaction_error("rvm: leave without matching enter");
                ok = false;
                break;
            }
            VmFrame frame = frames.values[--frames.count];
            while (data_stack.count > fp) {
                lisp_value *value = data_stack.values[--data_stack.count];
                data_stack.values[data_stack.count] = lisp_nil();
                if (value && value->type != LISP_NIL) lisp_release(&value);
            }
            fp = frame.previous_fp;
        } else if (op == RVM_OP_LDL) {
            if (frames.count == 0 || a >= RVM_REGISTER_COUNT ||
                frames.values[frames.count - 1].local_count <= b) {
                lisp_transaction_error("rvm: invalid local load");
                ok = false;
                break;
            }
            size_t slot = fp + b;
            if (slot >= data_stack.count) {
                lisp_transaction_error("rvm: local slot out of range");
                ok = false;
                break;
            }
            vm_set_value(&registers[a], data_stack.values[slot]);
        } else if (op == RVM_OP_STL) {
            if (frames.count == 0 || b >= RVM_REGISTER_COUNT ||
                frames.values[frames.count - 1].local_count <= a) {
                lisp_transaction_error("rvm: invalid local store");
                ok = false;
                break;
            }
            size_t slot = fp + a;
            if (slot >= data_stack.count) {
                lisp_transaction_error("rvm: local slot out of range");
                ok = false;
                break;
            }
            vm_set_value(&data_stack.values[slot], registers[b]);
        } else if (op == RVM_OP_LDR) {
            if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid register");
                ok = false;
                break;
            }
            unsigned address = 0;
            if (!vm_address_value(registers[b], &address)) {
                lisp_transaction_error("rvm: indirect address must be 0..255");
                ok = false;
                break;
            }
            vm_set_value(&registers[a], memory[address]);
        } else if (op == RVM_OP_STR) {
            if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid register");
                ok = false;
                break;
            }
            unsigned address = 0;
            if (!vm_address_value(registers[b], &address)) {
                lisp_transaction_error("rvm: indirect address must be 0..255");
                ok = false;
                break;
            }
            vm_set_value(&memory[address], registers[a]);
        } else if (op == RVM_OP_CALL) {
            if (ip >= word_count) {
                lisp_transaction_error("rvm: call missing target word");
                ok = false;
                break;
            }
            uint32_t target = words[ip++];
            if (target >= word_count) {
                lisp_transaction_error("rvm: call target out of range");
                ok = false;
                break;
            }
            if (!vm_call_push(&call_stack, (uint32_t)ip)) {
                lisp_transaction_error("rvm: out of memory growing call stack");
                ok = false;
                break;
            }
            ip = target;
        } else if (op == RVM_OP_RET) {
            if (call_stack.count == 0) {
                lisp_transaction_error("rvm: ret with empty call stack");
                ok = false;
                break;
            }
            ip = call_stack.values[--call_stack.count];
            if (ip > word_count) {
                lisp_transaction_error("rvm: invalid return address");
                ok = false;
                break;
            }
        } else if (op == RVM_OP_PUSH) {
            if (a >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid register");
                ok = false;
                break;
            }
            if (!vm_stack_push(&data_stack, registers[a])) {
                lisp_transaction_error("rvm: out of memory growing stack");
                ok = false;
                break;
            }
        } else if (op == RVM_OP_POP) {
            if (a >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid register");
                ok = false;
                break;
            }
            if (data_stack.count == 0) {
                lisp_transaction_error("rvm: stack underflow");
                ok = false;
                break;
            }
            lisp_value *value = data_stack.values[--data_stack.count];
            data_stack.values[data_stack.count] = lisp_nil();
            vm_set_value(&registers[a], value);
            lisp_release(&value);
        } else if (op == RVM_OP_JMP || (op >= RVM_OP_BEQ && op <= RVM_OP_BGE)) {
            if (ip >= word_count) {
                lisp_transaction_error("rvm: branch missing target word");
                ok = false;
                break;
            }
            uint32_t target = words[ip++];
            if (target >= word_count) {
                lisp_transaction_error("rvm: branch target out of range");
                ok = false;
                break;
            }
            bool take = true;
            if (op != RVM_OP_JMP) {
                if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
                    lisp_transaction_error("rvm: invalid register");
                    ok = false;
                    break;
                }
                const char *compare_error = NULL;
                if (!vm_branch_compare(op, registers[a], registers[b],
                                       &take, &compare_error)) {
                    lisp_transaction_error(compare_error);
                    ok = false;
                    break;
                }
            }
            if (take) ip = target;
        } else if (op == RVM_OP_INC || op == RVM_OP_DEC) {
            if (a >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid register");
                ok = false;
                break;
            }
            if (!registers[a] || registers[a]->type != LISP_NUMBER) {
                lisp_transaction_error("rvm: inc/dec requires a numeric register");
                ok = false;
                break;
            }
            double result = registers[a]->data.number +
                            (op == RVM_OP_INC ? 1.0 : -1.0);
            lisp_value *created = lisp_number(result);
            vm_set_value(&registers[a], created);
            lisp_release(&created);
        } else if (op == RVM_OP_LDA) {
            if (a >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid destination register");
                ok = false;
                break;
            }
            unsigned index = (b << 8) | c;
            if (index >= const_count) {
                lisp_transaction_error("rvm: constant index out of range");
                ok = false;
                break;
            }
            lisp_value *value = consts;
            for (unsigned i = 0; i < index && value && value->type == LISP_CONS; i++)
                value = value->data.cons.cdr;
            if (!value || value->type != LISP_CONS) {
                lisp_transaction_error("rvm: invalid constant table");
                ok = false;
                break;
            }
            vm_set_value(&registers[a], value->data.cons.car);
        } else if (op == RVM_OP_MOV) {
            if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid register");
                ok = false;
                break;
            }
            vm_set_value(&registers[a], registers[b]);
        } else if (op == RVM_OP_ADD || op == RVM_OP_SUB ||
                   op == RVM_OP_MUL || op == RVM_OP_DIV) {
            if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
                c >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid register");
                ok = false;
                break;
            }
            lisp_value *left = registers[b];
            lisp_value *right = registers[c];
            if (!left || left->type != LISP_NUMBER ||
                !right || right->type != LISP_NUMBER) {
                lisp_transaction_error("rvm: arithmetic requires numeric registers");
                ok = false;
                break;
            }
            double result = left->data.number;
            double operand = right->data.number;
            if (op == RVM_OP_ADD) result += operand;
            else if (op == RVM_OP_SUB) result -= operand;
            else if (op == RVM_OP_MUL) result *= operand;
            else {
                if (operand == 0.0) {
                    lisp_transaction_error("rvm: division by zero");
                    ok = false;
                    break;
                }
                result /= operand;
            }
            lisp_value *created = lisp_number(result);
            vm_set_value(&registers[a], created);
            lisp_release(&created);
        } else if (op == RVM_OP_PRINT) {
            if (a >= RVM_REGISTER_COUNT) {
                lisp_transaction_error("rvm: invalid register");
                ok = false;
                break;
            }
            char *text = lisp_write(registers[a]);
            if (lisp_error_occurred()) {
                ok = false;
                break;
            }
            printf("%s\n", text);
            outputs = vm_append_output(outputs, &output_tail, registers[a]);
        } else if (op == RVM_OP_STA) {
            if (a >= RVM_REGISTER_COUNT || b >= RVM_MEMORY_SIZE) {
                lisp_transaction_error("rvm: invalid register or memory address");
                ok = false;
                break;
            }
            vm_set_value(&memory[b], registers[a]);
        } else if (op == RVM_OP_LDM) {
            if (a >= RVM_REGISTER_COUNT || b >= RVM_MEMORY_SIZE) {
                lisp_transaction_error("rvm: invalid register or memory address");
                ok = false;
                break;
            }
            vm_set_value(&registers[a], memory[b]);
        } else {
            lisp_transaction_error("rvm: unknown opcode");
            ok = false;
            break;
        }
    }
    if (ok && !halted) {
        lisp_transaction_error("rvm: program ended without HALT");
        ok = false;
    }
    free(words);
    lisp_value *result = ok ? outputs : lisp_nil();
    if (!ok && outputs && outputs->type != LISP_NIL) lisp_release(&outputs);
    vm_release_values(registers, RVM_REGISTER_COUNT);
    vm_release_values(memory, RVM_MEMORY_SIZE);
    if (data_stack.values) {
        vm_release_values(data_stack.values, data_stack.count);
        free(data_stack.values);
    }
    free(call_stack.values);
    free(frames.values);
    lisp_gc_resume();
    return result;
}

static lisp_value *builtin_rvm_run(lisp_env *env, lisp_value *args) {
    return vm_execute(env, args);
}

static lisp_value *builtin_rvm_version(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("rvm-version expects no arguments");
        return lisp_nil();
    }
    return lisp_number(RVM_VERSION);
}

void real_vm_bindings_register(lisp_env *env) {
    if (!env) return;
    lisp_env_define(env, "rvm-run", lisp_builtin(builtin_rvm_run, "rvm-run"));
    lisp_env_define(env, "rvm-version", lisp_builtin(builtin_rvm_version, "rvm-version"));
}
