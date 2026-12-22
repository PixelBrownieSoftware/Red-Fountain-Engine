#include "real_vm.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RVM_REGISTER_COUNT 16
#define RVM_MEMORY_SIZE 1024
#define RVM_VERSION 13
#define RVM_SENTINEL_RETURN UINT32_MAX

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
    RVM_OP_BT = 29,
    RVM_OP_BOX = 30,
    RVM_OP_UNBOX = 31,
    RVM_OP_CELLSET = 32,
    RVM_OP_CLOSURE = 33,
    RVM_OP_CALLR = 34,
    RVM_OP_GETCAPTURE = 35,
    RVM_OP_EQ = 36,
    RVM_OP_EQUAL = 37,
    RVM_OP_STRCAT = 38,
    RVM_OP_STRLEN = 39,
    RVM_OP_STRTAKE = 40,
    RVM_OP_STRDROP = 41,
    RVM_OP_CONS = 42,
    RVM_OP_CAR = 43,
    RVM_OP_CDR = 44,
    RVM_OP_NULLP = 45,
    RVM_OP_PAIRP = 46,
    RVM_OP_LENGTH = 47,
    RVM_OP_NTH = 48,
    RVM_OP_APPEND = 49,
    RVM_OP_REVERSE = 50,
    RVM_OP_SPLITLINES = 51,
    RVM_OP_TOSTRING = 52,
    RVM_OP_GENSYM = 53,
    RVM_OP_RAISE = 54,
    RVM_OP_LOCATION = 55,
    RVM_OP_NUMBERP = 56,
    RVM_OP_STRINGP = 57,
    RVM_OP_SYMBOLP = 58,
    RVM_OP_UTF8LEN = 59,
    RVM_OP_UTF8TAKE = 60,
    RVM_OP_UTF8DROP = 61,
    RVM_OP_LISTP = 62,
    RVM_OP_BOOLP = 63,
    RVM_OP_INTP = 64,
    RVM_OP_FLOOR = 65,
    RVM_OP_CEIL = 66,
    RVM_OP_ABS = 67,
    RVM_OP_SQRT = 68,
    RVM_OP_READFILE = 69,
    RVM_OP_READALL = 70,
    RVM_OP_TAILCALL = 71,
    RVM_OP_TAILCALLR = 72,
    RVM_OP_HOSTCALL = 73,
    RVM_OP_SETARGC = 74,
    RVM_OP_RESTLIST = 75,
    RVM_OP_MKVALUES = 76,
    RVM_OP_VALUESLIST = 77,
    RVM_OP_CALLLIST = 78,
    RVM_OP_CATCH = 79,
    RVM_OP_CATCHPOP = 80,
    RVM_OP_THROW = 81,
    RVM_OP_GETARGC = 82,
};

typedef struct {
    lisp_value **values;
    size_t count;
    size_t capacity;
} VmStack;

typedef struct {
    uint32_t *values;
    lisp_value **closures;
    lisp_value **tail_saved;
    bool *tail_active;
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

typedef struct {
    lisp_value *tag;
    lisp_value *saved_regs[RVM_REGISTER_COUNT];
    uint32_t handler_ip;
    size_t data_count;
    size_t frames_count;
    size_t fp;
    size_t call_count;
    unsigned argc;
} VmCatch;

typedef struct {
    VmCatch *values;
    size_t count;
    size_t capacity;
} VmCatches;

typedef struct {
    char *name;
    uint32_t target;
} VmLabel;

typedef struct {
    uint32_t word;
    char *file;
    int32_t line;
    int32_t column;
} VmSource;

typedef struct {
    lisp_value *program;
    uint32_t *words;
    size_t word_count;
    lisp_value *consts;
    size_t const_count;
    int32_t *line_map;
    size_t line_count;
    lisp_value *registers[RVM_REGISTER_COUNT];
    lisp_value *memory[RVM_MEMORY_SIZE];
    VmStack data_stack;
    VmCallStack call_stack;
    VmFrames frames;
    VmCatches catches;
    VmLabel *labels;
    size_t label_count;
    VmSource *sources;
    size_t source_count;
    long last_source_index;
    size_t fp;
    lisp_value **output_values;
    size_t output_count;
    size_t output_capacity;
    size_t ip;
    size_t steps;
    int32_t last_line;
    unsigned long gensym_counter;
    bool halted;
    bool error;
    bool print_stdout;
    lisp_env *host_env;
    unsigned argc;
    char error_message[256];
} VmMachine;

static VmMachine debug_machine;
static bool debug_active = false;
static VmMachine world_machine;
static bool world_active = false;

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

static bool vm_extract_lines(lisp_value *values, int32_t **out, size_t *count) {
    if (!values || values->type == LISP_NIL) {
        *out = NULL;
        *count = 0;
        return true;
    }
    if (values->type != LISP_CONS) return false;
    size_t length = 0;
    for (lisp_value *cur = values; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr)
        length++;
    int32_t *lines = malloc(length * sizeof(int32_t));
    if (!lines) return false;
    size_t index = 0;
    for (lisp_value *cur = values; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *item = cur->data.cons.car;
        if (!item || item->type != LISP_NUMBER || !isfinite(item->data.number) ||
            item->data.number < 0 || item->data.number > 1000000 ||
            floor(item->data.number) != item->data.number) {
            free(lines);
            return false;
        }
        lines[index++] = (int32_t)item->data.number;
    }
    *out = lines;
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

static bool vm_call_push(VmCallStack *stack, uint32_t return_ip,
                         lisp_value *closure) {
    if (stack->count >= stack->capacity) {
        size_t next = stack->capacity ? stack->capacity * 2 : 32;
        uint32_t *grown_values = realloc(stack->values, next * sizeof(uint32_t));
        if (!grown_values) return false;
        stack->values = grown_values;
        lisp_value **grown_closures =
            realloc(stack->closures, next * sizeof(lisp_value *));
        if (!grown_closures) return false;
        stack->closures = grown_closures;
        lisp_value **grown_tail = realloc(stack->tail_saved,
            next * RVM_REGISTER_COUNT * sizeof(lisp_value *));
        if (!grown_tail) return false;
        stack->tail_saved = grown_tail;
        bool *grown_active = realloc(stack->tail_active, next * sizeof(bool));
        if (!grown_active) return false;
        stack->tail_active = grown_active;
        stack->capacity = next;
    }
    stack->values[stack->count] = return_ip;
    stack->closures[stack->count] = lisp_retain(closure ? closure : lisp_nil());
    for (size_t i = 0; i < RVM_REGISTER_COUNT; i++)
        stack->tail_saved[stack->count * RVM_REGISTER_COUNT + i] = lisp_nil();
    stack->tail_active[stack->count] = false;
    stack->count++;
    return true;
}

static bool vm_call_pop(VmCallStack *stack, uint32_t *return_ip) {
    if (!stack || stack->count == 0) return false;
    size_t index = --stack->count;
    *return_ip = stack->values[index];
    lisp_value *closure = stack->closures[index];
    stack->closures[index] = lisp_nil();
    if (closure && closure->type != LISP_NIL) lisp_release(&closure);
    for (size_t i = 0; i < RVM_REGISTER_COUNT; i++) {
        lisp_value **slot = &stack->tail_saved[index * RVM_REGISTER_COUNT + i];
        if (*slot && (*slot)->type != LISP_NIL) lisp_release(slot);
        *slot = lisp_nil();
    }
    stack->tail_active[index] = false;
    return true;
}

static void vm_catch_release(VmCatch *record) {
    if (!record) return;
    if (record->tag && record->tag->type != LISP_NIL) {
        lisp_release(&record->tag);
    }
    record->tag = lisp_nil();
    for (size_t i = 0; i < RVM_REGISTER_COUNT; i++) {
        if (record->saved_regs[i] && record->saved_regs[i]->type != LISP_NIL)
            lisp_release(&record->saved_regs[i]);
        record->saved_regs[i] = lisp_nil();
    }
}

static bool vm_catch_push(VmCatches *catches, const VmCatch *record) {
    if (catches->count >= catches->capacity) {
        size_t next = catches->capacity ? catches->capacity * 2 : 16;
        VmCatch *grown = realloc(catches->values, next * sizeof(VmCatch));
        if (!grown) return false;
        catches->values = grown;
        catches->capacity = next;
    }
    catches->values[catches->count++] = *record;
    return true;
}

static bool vm_scalar_equal(lisp_value *left, lisp_value *right) {
    if (!left || !right || left->type != right->type) return false;
    switch (left->type) {
        case LISP_NUMBER:
            return left->data.number == right->data.number;
        case LISP_BOOL:
            return left->data.boolean == right->data.boolean;
        case LISP_STRING:
            return strcmp(left->data.string, right->data.string) == 0;
        case LISP_SYMBOL:
            return strcmp(left->data.symbol, right->data.symbol) == 0;
        default:
            return false;
    }
}

static bool vm_data_equal(lisp_value *left, lisp_value *right) {
    if (!left || !right || left->type != right->type) return false;
    switch (left->type) {
        case LISP_NIL:
            return true;
        case LISP_BOOL:
            return left->data.boolean == right->data.boolean;
        case LISP_NUMBER:
            return left->data.number == right->data.number;
        case LISP_STRING:
            return strcmp(left->data.string, right->data.string) == 0;
        case LISP_SYMBOL:
            return strcmp(left->data.symbol, right->data.symbol) == 0;
        case LISP_CONS: {
            lisp_value *a = left;
            lisp_value *b = right;
            while (a && b && a->type == LISP_CONS && b->type == LISP_CONS) {
                if (!vm_data_equal(a->data.cons.car, b->data.cons.car))
                    return false;
                a = a->data.cons.cdr;
                b = b->data.cons.cdr;
            }
            return a && b && a->type == LISP_NIL && b->type == LISP_NIL;
        }
        default:
            return false;
    }
}

static bool vm_cell_p(lisp_value *value) {
    return value && value->type == LISP_CONS &&
           value->data.cons.cdr && value->data.cons.cdr->type == LISP_SYMBOL &&
           strcmp(value->data.cons.cdr->data.symbol, "rvm-cell") == 0;
}

static bool vm_closure_parts(lisp_value *value, lisp_value **captures,
                             uint32_t *target) {
    if (!value || value->type != LISP_CONS) return false;
    lisp_value *marker = value->data.cons.car;
    if (!marker || marker->type != LISP_SYMBOL ||
        strcmp(marker->data.symbol, "rvm-closure") != 0)
        return false;
    lisp_value *rest = value->data.cons.cdr;
    if (!rest || rest->type != LISP_CONS) return false;
    lisp_value *target_value = rest->data.cons.car;
    if (!target_value || target_value->type != LISP_NUMBER) return false;
    double number = target_value->data.number;
    if (!isfinite(number) || number < 0.0 || number > 4294967295.0 ||
        floor(number) != number)
        return false;
    if (captures) *captures = rest->data.cons.cdr;
    if (target) *target = (uint32_t)number;
    return true;
}

static void vm_set_error(VmMachine *m, const char *message) {
    m->error = true;
    snprintf(m->error_message, sizeof(m->error_message), "%s", message);
}

static void vm_tail_save_registers(VmMachine *m) {
    if (m->call_stack.count == 0) return;
    size_t top = m->call_stack.count - 1;
    if (m->call_stack.tail_active[top]) return;
    for (size_t i = 3; i < RVM_REGISTER_COUNT; i++) {
        lisp_value **slot =
            &m->call_stack.tail_saved[top * RVM_REGISTER_COUNT + i];
        vm_set_value(slot, m->registers[i]);
    }
    m->call_stack.tail_active[top] = true;
}

static void vm_tail_restore_registers(VmMachine *m, size_t index) {
    if (!m->call_stack.tail_active[index]) return;
    for (size_t i = 3; i < RVM_REGISTER_COUNT; i++) {
        lisp_value **slot =
            &m->call_stack.tail_saved[index * RVM_REGISTER_COUNT + i];
        vm_set_value(&m->registers[i], *slot);
        if (*slot && (*slot)->type != LISP_NIL) lisp_release(slot);
        *slot = lisp_nil();
    }
    m->call_stack.tail_active[index] = false;
}

static bool vm_tail_drop_frame(VmMachine *m) {
    if (m->frames.count == 0) {
        vm_set_error(m, "rvm: tailcall without function frame");
        return false;
    }
    VmFrame frame = m->frames.values[--m->frames.count];
    while (m->data_stack.count > m->fp) {
        lisp_value *value = m->data_stack.values[--m->data_stack.count];
        m->data_stack.values[m->data_stack.count] = lisp_nil();
        if (value && value->type != LISP_NIL) lisp_release(&value);
    }
    m->fp = frame.previous_fp;
    return true;
}

static bool vm_output_push(VmMachine *m, lisp_value *value) {
    if (m->output_count >= m->output_capacity) {
        size_t next = m->output_capacity ? m->output_capacity * 2 : 16;
        lisp_value **grown = realloc(m->output_values, next * sizeof(lisp_value *));
        if (!grown) return false;
        m->output_values = grown;
        m->output_capacity = next;
    }
    m->output_values[m->output_count++] = lisp_retain(value ? value : lisp_nil());
    if (m->print_stdout) {
        char *text = lisp_write_data(value);
        if (!text) {
            lisp_clear_error();
            text = lisp_write(value);
            printf("%s\n", text);
        } else {
            printf("%s\n", text);
            free(text);
        }
    }
    return true;
}

static void vm_machine_release_state(VmMachine *m) {
    vm_release_values(m->registers, RVM_REGISTER_COUNT);
    vm_release_values(m->memory, RVM_MEMORY_SIZE);
    if (m->data_stack.values) {
        vm_release_values(m->data_stack.values, m->data_stack.count);
        free(m->data_stack.values);
    }
    if (m->call_stack.closures) {
        for (size_t i = 0; i < m->call_stack.count; i++) {
            lisp_value *closure = m->call_stack.closures[i];
            if (closure && closure->type != LISP_NIL) lisp_release(&closure);
            m->call_stack.closures[i] = NULL;
            if (m->call_stack.tail_saved) {
                for (size_t r = 0; r < RVM_REGISTER_COUNT; r++) {
                    lisp_value **slot =
                        &m->call_stack.tail_saved[i * RVM_REGISTER_COUNT + r];
                    if (*slot && (*slot)->type != LISP_NIL) lisp_release(slot);
                    *slot = lisp_nil();
                }
            }
        }
        free(m->call_stack.closures);
    }
    free(m->call_stack.tail_saved);
    free(m->call_stack.tail_active);
    free(m->call_stack.values);
    for (size_t i = 0; i < m->catches.count; i++)
        vm_catch_release(&m->catches.values[i]);
    free(m->catches.values);
    free(m->frames.values);
    for (size_t i = 0; i < m->output_count; i++) {
        if (m->output_values[i] && m->output_values[i]->type != LISP_NIL)
            lisp_release(&m->output_values[i]);
    }
    free(m->output_values);
    m->data_stack = (VmStack){0};
    m->call_stack = (VmCallStack){0};
    m->frames = (VmFrames){0};
    m->catches = (VmCatches){0};
    m->output_values = NULL;
    m->output_count = 0;
    m->output_capacity = 0;
    m->fp = 0;
    m->ip = 0;
    m->steps = 0;
    m->last_line = -1;
    m->last_source_index = -1;
    m->gensym_counter = 0;
    m->halted = false;
    m->error = false;
    m->error_message[0] = '\0';
    m->print_stdout = false;
    m->host_env = NULL;
    m->argc = 0;
    for (size_t i = 0; i < RVM_REGISTER_COUNT; i++) m->registers[i] = lisp_nil();
    for (size_t i = 0; i < RVM_MEMORY_SIZE; i++) m->memory[i] = lisp_nil();
}

static void vm_machine_reset_state(VmMachine *m) {
    vm_machine_release_state(m);
}

static void vm_machine_destroy(VmMachine *m) {
    vm_machine_release_state(m);
    free(m->words);
    m->words = NULL;
    m->word_count = 0;
    free(m->line_map);
    m->line_map = NULL;
    m->line_count = 0;
    for (size_t i = 0; i < m->label_count; i++) {
        free(m->labels[i].name);
        m->labels[i].name = NULL;
    }
    free(m->labels);
    m->labels = NULL;
    m->label_count = 0;
    for (size_t i = 0; i < m->source_count; i++) {
        free(m->sources[i].file);
        m->sources[i].file = NULL;
    }
    free(m->sources);
    m->sources = NULL;
    m->source_count = 0;
    m->last_source_index = -1;
    if (m->program && m->program->type != LISP_NIL)
        lisp_release(&m->program);
    m->program = NULL;
    m->consts = NULL;
    m->const_count = 0;
}

static bool vm_machine_load(VmMachine *m, lisp_value *program, const char **error) {
    memset(m, 0, sizeof(*m));
    for (size_t i = 0; i < RVM_REGISTER_COUNT; i++) m->registers[i] = lisp_nil();
    for (size_t i = 0; i < RVM_MEMORY_SIZE; i++) m->memory[i] = lisp_nil();
    m->last_line = -1;
    if (!program || program->type != LISP_CONS ||
        program->data.cons.car->type != LISP_SYMBOL ||
        strcmp(program->data.cons.car->data.symbol, "rvm-code") != 0) {
        *error = "rvm: expected (rvm-code ...) bytecode";
        return false;
    }
    lisp_value *version_values = vm_field_values(vm_field(program, "version"));
    if (!version_values || version_values->type != LISP_NUMBER ||
        version_values->data.number != RVM_VERSION) {
        *error = "rvm: unsupported bytecode version";
        return false;
    }
    if (!vm_extract_words(vm_field_values(vm_field(program, "words")),
                          &m->words, &m->word_count) || m->word_count == 0) {
        *error = "rvm: invalid bytecode words";
        return false;
    }
    m->consts = vm_field_values(vm_field(program, "consts"));
    m->const_count = 0;
    for (lisp_value *cur = m->consts; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr)
        m->const_count++;
    int32_t *lines = NULL;
    size_t line_count = 0;
    if (vm_extract_lines(vm_field_values(vm_field(program, "lines")),
                         &lines, &line_count) && line_count == m->word_count) {
        m->line_map = lines;
        m->line_count = line_count;
    } else {
        free(lines);
        m->line_map = NULL;
        m->line_count = 0;
    }
    lisp_value *labels_field = vm_field(program, "labels");
    if (labels_field) {
        lisp_value *entries = vm_field_values(labels_field);
        size_t label_count = 0;
        for (lisp_value *cur = entries; cur && cur->type == LISP_CONS;
             cur = cur->data.cons.cdr)
            label_count++;
        if (label_count > 0) {
            m->labels = calloc(label_count, sizeof(VmLabel));
            if (!m->labels) {
                *error = "rvm: out of memory reading labels";
                return false;
            }
            size_t index = 0;
            for (lisp_value *cur = entries; cur && cur->type == LISP_CONS;
                 cur = cur->data.cons.cdr) {
                lisp_value *entry = cur->data.cons.car;
                if (!entry || entry->type != LISP_CONS ||
                    !entry->data.cons.car ||
                    (entry->data.cons.car->type != LISP_SYMBOL &&
                     entry->data.cons.car->type != LISP_STRING)) {
                    *error = "rvm: invalid label entry";
                    return false;
                }
                const char *name = entry->data.cons.car->type == LISP_SYMBOL
                                       ? entry->data.cons.car->data.symbol
                                       : entry->data.cons.car->data.string;
                lisp_value *rest = entry->data.cons.cdr;
                if (!rest || rest->type != LISP_CONS ||
                    !rest->data.cons.car ||
                    rest->data.cons.car->type != LISP_NUMBER) {
                    *error = "rvm: invalid label target";
                    return false;
                }
                double target_number = rest->data.cons.car->data.number;
                if (!isfinite(target_number) || target_number < 0.0 ||
                    target_number > 4294967295.0 ||
                    floor(target_number) != target_number) {
                    *error = "rvm: invalid label target";
                    return false;
                }
                m->labels[index].name = malloc(strlen(name) + 1);
                if (!m->labels[index].name) {
                    *error = "rvm: out of memory copying label";
                    return false;
                }
                strcpy(m->labels[index].name, name);
                m->labels[index].target = (uint32_t)target_number;
                index++;
            }
            m->label_count = label_count;
        }
    }
    lisp_value *sources_field = vm_field(program, "sources");
    if (sources_field) {
        lisp_value *entries = vm_field_values(sources_field);
        size_t source_count = 0;
        for (lisp_value *cur = entries; cur && cur->type == LISP_CONS;
             cur = cur->data.cons.cdr)
            source_count++;
        if (source_count > 0) {
            m->sources = calloc(source_count, sizeof(VmSource));
            if (!m->sources) {
                *error = "rvm: out of memory reading sources";
                return false;
            }
            size_t index = 0;
            for (lisp_value *cur = entries; cur && cur->type == LISP_CONS;
                 cur = cur->data.cons.cdr) {
                lisp_value *entry = cur->data.cons.car;
                if (!entry || entry->type != LISP_CONS)
                    continue;
                lisp_value *word_v = entry->data.cons.car;
                lisp_value *rest = entry->data.cons.cdr;
                if (!word_v || word_v->type != LISP_NUMBER ||
                    !rest || rest->type != LISP_CONS)
                    continue;
                lisp_value *file_v = rest->data.cons.car;
                lisp_value *r2 = rest->data.cons.cdr;
                if (!file_v || file_v->type != LISP_STRING ||
                    !r2 || r2->type != LISP_CONS)
                    continue;
                lisp_value *line_v = r2->data.cons.car;
                lisp_value *r3 = r2->data.cons.cdr;
                if (!line_v || line_v->type != LISP_NUMBER ||
                    !r3 || r3->type != LISP_CONS)
                    continue;
                lisp_value *col_v = r3->data.cons.car;
                if (!col_v || col_v->type != LISP_NUMBER)
                    continue;
                double word_n = word_v->data.number;
                double line_n = line_v->data.number;
                double col_n = col_v->data.number;
                if (!isfinite(word_n) || word_n < 0 || word_n > 4294967295.0 ||
                    floor(word_n) != word_n)
                    continue;
                m->sources[index].word = (uint32_t)word_n;
                m->sources[index].file = malloc(strlen(file_v->data.string) + 1);
                if (!m->sources[index].file) {
                    *error = "rvm: out of memory copying source path";
                    return false;
                }
                strcpy(m->sources[index].file, file_v->data.string);
                m->sources[index].line = (int32_t)line_n;
                m->sources[index].column = (int32_t)col_n;
                index++;
            }
            m->source_count = index;
        }
    }
    m->last_source_index = -1;
    m->program = lisp_retain(program);
    return true;
}

static bool vm_machine_find_label(VmMachine *m, const char *name,
                                  uint32_t *target) {
    for (size_t i = 0; i < m->label_count; i++) {
        if (m->labels[i].name && strcmp(m->labels[i].name, name) == 0) {
            *target = m->labels[i].target;
            return true;
        }
    }
    return false;
}

static int32_t vm_current_line(const VmMachine *m) {
    if (m->line_map && m->ip < m->word_count)
        return m->line_map[m->ip];
    return m->last_line;
}

static long vm_source_at(const VmMachine *m, size_t word) {
    if (!m->sources || m->source_count == 0) return -1;
    size_t lo = 0, hi = m->source_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (m->sources[mid].word <= word)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo == 0 ? -1 : (long)(lo - 1);
}

static void vm_format_error(const VmMachine *m, char *out, size_t out_size) {
    long index = m->last_source_index;
    if (index >= 0 && (size_t)index < m->source_count &&
        m->sources[index].file && m->sources[index].file[0]) {
        snprintf(out, out_size, "%s at %s:%d:%d", m->error_message,
                 m->sources[index].file, (int)m->sources[index].line,
                 (int)m->sources[index].column);
    } else if (m->last_line >= 0) {
        snprintf(out, out_size, "%s at bytecode line %d", m->error_message,
                 (int)m->last_line);
    } else {
        snprintf(out, out_size, "%s", m->error_message);
    }
}

static bool vm_proper_list_p(lisp_value *value) {
    lisp_value *cursor = value;
    while (cursor && cursor->type == LISP_CONS) cursor = cursor->data.cons.cdr;
    return cursor && cursor->type == LISP_NIL;
}

static int vm_list_length(lisp_value *value) {
    int length = 0;
    lisp_value *cursor = value;
    while (cursor && cursor->type == LISP_CONS) {
        length++;
        cursor = cursor->data.cons.cdr;
    }
    return (cursor && cursor->type == LISP_NIL) ? length : -1;
}

static lisp_value *vm_append_lists(lisp_value *left, lisp_value *right) {
    if (!left || left->type == LISP_NIL) return lisp_retain(right ? right : lisp_nil());
    lisp_value *tail = vm_append_lists(left->data.cons.cdr, right);
    if (!tail) return NULL;
    lisp_value *node = lisp_cons(left->data.cons.car, tail);
    lisp_release(&tail);
    return node;
}

static lisp_value *vm_reverse_list(lisp_value *list) {
    lisp_value *result = lisp_nil();
    lisp_value *cursor = list;
    while (cursor && cursor->type == LISP_CONS) {
        lisp_value *node = lisp_cons(cursor->data.cons.car, result);
        lisp_release(&result);
        result = node;
        cursor = cursor->data.cons.cdr;
    }
    return result;
}

static lisp_value *vm_slice_string(lisp_value *value, lisp_value *count_value,
                                   bool take) {
    if (!value || value->type != LISP_STRING || !count_value ||
        count_value->type != LISP_NUMBER || !isfinite(count_value->data.number)) {
        return NULL;
    }
    const char *text = value->data.string;
    size_t length = strlen(text);
    double raw = count_value->data.number;
    size_t count = (raw < 0 || raw > (double)length) ? length : (size_t)raw;
    if (!take) {
        if (count > length) count = length;
        size_t out_length = length - count;
        char *out = malloc(out_length + 1);
        if (!out) return NULL;
        memcpy(out, text + count, out_length);
        out[out_length] = '\0';
        lisp_value *result = lisp_string(out);
        free(out);
        return result;
    }
    char *out = malloc(count + 1);
    if (!out) return NULL;
    memcpy(out, text, count);
    out[count] = '\0';
    lisp_value *result = lisp_string(out);
    free(out);
    return result;
}

static size_t vm_utf8_count(const char *text) {
    size_t count = 0;
    for (size_t i = 0; text[i]; i++)
        if (((unsigned char)text[i] & 0xC0) != 0x80) count++;
    return count;
}

static size_t vm_utf8_offset(const char *text, size_t target) {
    size_t count = 0, i = 0;
    while (text[i] && count < target) {
        i++;
        while (text[i] && (((unsigned char)text[i] & 0xC0) == 0x80)) i++;
        count++;
    }
    return i;
}

static lisp_value *vm_slice_utf8(lisp_value *value, lisp_value *count_value,
                                 bool take) {
    if (!value || value->type != LISP_STRING || !count_value ||
        count_value->type != LISP_NUMBER || !isfinite(count_value->data.number) ||
        count_value->data.number < 0 ||
        floor(count_value->data.number) != count_value->data.number)
        return NULL;
    const char *text = value->data.string;
    size_t total = vm_utf8_count(text);
    size_t count = (size_t)count_value->data.number;
    if (count > total) count = total;
    size_t offset = take ? 0 : vm_utf8_offset(text, count);
    size_t end = take ? vm_utf8_offset(text, count) : strlen(text);
    size_t length = end - offset;
    char *out = malloc(length + 1);
    if (!out) return NULL;
    memcpy(out, text + offset, length);
    out[length] = '\0';
    lisp_value *result = lisp_string(out);
    free(out);
    return result;
}

static lisp_value *vm_split_lines(lisp_value *value) {
    if (!value || value->type != LISP_STRING) return NULL;
    const char *text = value->data.string;
    size_t length = strlen(text);
    lisp_value *result = lisp_nil();
    size_t start = 0;
    for (size_t i = 0; i <= length; i++) {
        if (i != length && text[i] != '\n') continue;
        size_t segment = i - start;
        char *part = malloc(segment + 1);
        if (!part) {
            lisp_release(&result);
            return NULL;
        }
        memcpy(part, text + start, segment);
        part[segment] = '\0';
        lisp_value *line = lisp_string(part);
        free(part);
        lisp_value *node = lisp_cons(line, result);
        lisp_release(&line);
        lisp_release(&result);
        result = node;
        start = i + 1;
    }
    lisp_value *ordered = vm_reverse_list(result);
    lisp_release(&result);
    return ordered;
}

static char *vm_read_entire_file(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return NULL; }
    long length = ftell(file);
    if (length < 0) { fclose(file); return NULL; }
    if (fseek(file, 0, SEEK_SET) != 0) { fclose(file); return NULL; }
    char *buffer = malloc((size_t)length + 1);
    if (!buffer) { fclose(file); return NULL; }
    size_t read = fread(buffer, 1, (size_t)length, file);
    fclose(file);
    buffer[read] = '\0';
    return buffer;
}

static bool vm_step(VmMachine *m) {
    if (!m || m->halted || m->error) return false;
    if (m->ip >= m->word_count) {
        vm_set_error(m, "rvm: program ended without HALT");
        return false;
    }
    int32_t source_line = (m->line_map && m->ip < m->line_count)
                              ? m->line_map[m->ip] : -1;
    m->last_line = source_line;
    m->last_source_index = vm_source_at(m, m->ip);
    uint32_t word = m->words[m->ip++];
    unsigned op = (word >> 24) & 0xffu;
    unsigned a = (word >> 16) & 0xffu;
    unsigned b = (word >> 8) & 0xffu;
    unsigned c = word & 0xffu;
    bool ok = true;

    if (op == RVM_OP_HALT) {
        m->halted = true;
    } else if (op == RVM_OP_ENTER) {
        if (!vm_frame_push(&m->frames, m->fp, a)) {
            vm_set_error(m, "rvm: out of memory growing frame stack");
            return false;
        }
        m->fp = m->data_stack.count;
        for (unsigned i = 0; i < a; i++) {
            if (!vm_stack_push(&m->data_stack, lisp_nil())) {
                vm_set_error(m, "rvm: out of memory allocating locals");
                return false;
            }
        }
    } else if (op == RVM_OP_LEAVE) {
        if (m->frames.count == 0) {
            vm_set_error(m, "rvm: leave without matching enter");
            ok = false;
        } else {
            VmFrame frame = m->frames.values[--m->frames.count];
            while (m->data_stack.count > m->fp) {
                lisp_value *value = m->data_stack.values[--m->data_stack.count];
                m->data_stack.values[m->data_stack.count] = lisp_nil();
                if (value && value->type != LISP_NIL) lisp_release(&value);
            }
            m->fp = frame.previous_fp;
        }
    } else if (op == RVM_OP_LDL) {
        if (m->frames.count == 0 || a >= RVM_REGISTER_COUNT ||
            m->frames.values[m->frames.count - 1].local_count <= b ||
            m->fp + b >= m->data_stack.count) {
            vm_set_error(m, "rvm: invalid local load");
            ok = false;
        } else {
            vm_set_value(&m->registers[a], m->data_stack.values[m->fp + b]);
        }
    } else if (op == RVM_OP_STL) {
        if (m->frames.count == 0 || b >= RVM_REGISTER_COUNT ||
            m->frames.values[m->frames.count - 1].local_count <= a ||
            m->fp + a >= m->data_stack.count) {
            vm_set_error(m, "rvm: invalid local store");
            ok = false;
        } else {
            vm_set_value(&m->data_stack.values[m->fp + a], m->registers[b]);
        }
    } else if (op == RVM_OP_LDR) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            unsigned address = 0;
            if (!vm_address_value(m->registers[b], &address)) {
                vm_set_error(m, "rvm: indirect address must be 0..1023");
                ok = false;
            } else {
                vm_set_value(&m->registers[a], m->memory[address]);
            }
        }
    } else if (op == RVM_OP_STR) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            unsigned address = 0;
            if (!vm_address_value(m->registers[b], &address)) {
                vm_set_error(m, "rvm: indirect address must be 0..1023");
                ok = false;
            } else {
                vm_set_value(&m->memory[address], m->registers[a]);
            }
        }
    } else if (op == RVM_OP_CALL) {
        if (m->ip >= m->word_count) {
            vm_set_error(m, "rvm: call missing target word");
            ok = false;
        } else {
            uint32_t target = m->words[m->ip++];
            if (target >= m->word_count) {
                vm_set_error(m, "rvm: call target out of range");
                ok = false;
            } else if (!vm_call_push(&m->call_stack, (uint32_t)m->ip, NULL)) {
                vm_set_error(m, "rvm: out of memory growing call stack");
                ok = false;
            } else {
                m->ip = target;
            }
        }
    } else if (op == RVM_OP_CALLR) {
        if (m->data_stack.count == 0) {
            vm_set_error(m, "rvm: callr requires closure on data stack");
            ok = false;
        } else {
            lisp_value *closure = m->data_stack.values[--m->data_stack.count];
            m->data_stack.values[m->data_stack.count] = lisp_nil();
            lisp_value *captures = lisp_nil();
            uint32_t target = 0;
            if (!vm_closure_parts(closure, &captures, &target)) {
                vm_set_error(m, "rvm: callr expects a closure");
                ok = false;
            } else if (target >= m->word_count) {
                vm_set_error(m, "rvm: closure target out of range");
                ok = false;
            } else if (!vm_call_push(&m->call_stack, (uint32_t)m->ip, closure)) {
                vm_set_error(m, "rvm: out of memory growing call stack");
                ok = false;
            } else {
                m->ip = target;
            }
            if (closure && closure->type != LISP_NIL) lisp_release(&closure);
        }
    } else if (op == RVM_OP_TAILCALL) {
        if (m->ip >= m->word_count) {
            vm_set_error(m, "rvm: tailcall missing target word");
            ok = false;
        } else {
            uint32_t target = m->words[m->ip++];
            unsigned argc = a;
            if (argc > RVM_REGISTER_COUNT) {
                vm_set_error(m, "rvm: tailcall argument count out of range");
                ok = false;
            } else if (target >= m->word_count) {
                vm_set_error(m, "rvm: tailcall target out of range");
                ok = false;
            } else if (m->data_stack.count < argc) {
                vm_set_error(m, "rvm: tailcall stack underflow");
                ok = false;
            } else {
                vm_tail_save_registers(m);
                for (unsigned i = argc; i > 0; i--) {
                    lisp_value *value = m->data_stack.values[--m->data_stack.count];
                    m->data_stack.values[m->data_stack.count] = lisp_nil();
                    vm_set_value(&m->registers[i - 1], value);
                    lisp_release(&value);
                }
                if (vm_tail_drop_frame(m)) {
                    m->argc = argc;
                    m->ip = target;
                } else ok = false;
            }
        }
    } else if (op == RVM_OP_TAILCALLR) {
        unsigned argc = a;
        if (argc > RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: tailcallr argument count out of range");
            ok = false;
        } else if (m->data_stack.count < argc + 1) {
            vm_set_error(m, "rvm: tailcallr requires closure and arguments on stack");
            ok = false;
        } else if (m->call_stack.count == 0) {
            vm_set_error(m, "rvm: tailcallr without call context");
            ok = false;
        } else {
            lisp_value *closure =
                m->data_stack.values[m->data_stack.count - argc - 1];
            lisp_value *captures = lisp_nil();
            uint32_t target = 0;
            if (!vm_closure_parts(closure, &captures, &target)) {
                vm_set_error(m, "rvm: tailcallr expects a closure");
                ok = false;
            } else if (target >= m->word_count) {
                vm_set_error(m, "rvm: closure target out of range");
                ok = false;
            } else {
                vm_tail_save_registers(m);
                size_t top = m->call_stack.count - 1;
                lisp_value *old_closure = m->call_stack.closures[top];
                m->call_stack.closures[top] = lisp_retain(closure);
                if (old_closure && old_closure->type != LISP_NIL)
                    lisp_release(&old_closure);
                for (unsigned i = argc; i > 0; i--) {
                    lisp_value *value = m->data_stack.values[--m->data_stack.count];
                    m->data_stack.values[m->data_stack.count] = lisp_nil();
                    vm_set_value(&m->registers[i - 1], value);
                    lisp_release(&value);
                }
                lisp_value *popped = m->data_stack.values[--m->data_stack.count];
                m->data_stack.values[m->data_stack.count] = lisp_nil();
                if (popped && popped->type != LISP_NIL) lisp_release(&popped);
                if (vm_tail_drop_frame(m)) {
                    m->argc = argc;
                    m->ip = target;
                } else ok = false;
            }
        }
    } else if (op == RVM_OP_RET) {
        uint32_t return_ip = 0;
        if (m->call_stack.count == 0) {
            vm_set_error(m, "rvm: ret with empty call stack");
            ok = false;
        } else {
            size_t top = m->call_stack.count - 1;
            vm_tail_restore_registers(m, top);
            vm_call_pop(&m->call_stack, &return_ip);
            if (return_ip == RVM_SENTINEL_RETURN) {
                m->halted = true;
            } else {
                m->ip = return_ip;
                if (m->ip > m->word_count) {
                    vm_set_error(m, "rvm: invalid return address");
                    ok = false;
                }
            }
        }
    } else if (op == RVM_OP_PUSH) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!vm_stack_push(&m->data_stack, m->registers[a])) {
            vm_set_error(m, "rvm: out of memory growing stack");
            ok = false;
        }
    } else if (op == RVM_OP_POP) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (m->data_stack.count == 0) {
            vm_set_error(m, "rvm: stack underflow");
            ok = false;
        } else {
            lisp_value *value = m->data_stack.values[--m->data_stack.count];
            m->data_stack.values[m->data_stack.count] = lisp_nil();
            vm_set_value(&m->registers[a], value);
            lisp_release(&value);
        }
    } else if (op == RVM_OP_JMP || op == RVM_OP_BT ||
               (op >= RVM_OP_BEQ && op <= RVM_OP_BGE)) {
        if (m->ip >= m->word_count) {
            vm_set_error(m, "rvm: branch missing target word");
            ok = false;
        } else {
            uint32_t target = m->words[m->ip++];
            if (target >= m->word_count) {
                vm_set_error(m, "rvm: branch target out of range");
                ok = false;
            } else {
                bool take = true;
                if (op == RVM_OP_BT) {
                    if (a >= RVM_REGISTER_COUNT) {
                        vm_set_error(m, "rvm: invalid register");
                        ok = false;
                    } else {
                        lisp_value *value = m->registers[a];
                        take = value && value->type != LISP_NIL &&
                               !(value->type == LISP_BOOL && !value->data.boolean);
                    }
                } else if (op != RVM_OP_JMP) {
                    if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
                        vm_set_error(m, "rvm: invalid register");
                        ok = false;
                    } else {
                        const char *compare_error = NULL;
                        if (!vm_branch_compare(op, m->registers[a], m->registers[b],
                                               &take, &compare_error)) {
                            vm_set_error(m, compare_error);
                            ok = false;
                        }
                    }
                }
                if (ok && take) m->ip = target;
            }
        }
    } else if (op == RVM_OP_BOX) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *marker = lisp_symbol("rvm-cell");
            lisp_value *cell = lisp_cons(m->registers[b], marker);
            lisp_release(&marker);
            if (!cell) {
                vm_set_error(m, "rvm: out of memory creating cell");
                ok = false;
            } else {
                vm_set_value(&m->registers[a], cell);
                lisp_release(&cell);
            }
        }
    } else if (op == RVM_OP_UNBOX) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!vm_cell_p(m->registers[b])) {
            vm_set_error(m, "rvm: unbox expects a cell");
            ok = false;
        } else {
            vm_set_value(&m->registers[a], m->registers[b]->data.cons.car);
        }
    } else if (op == RVM_OP_CELLSET) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!vm_cell_p(m->registers[a])) {
            vm_set_error(m, "rvm: cellset expects a cell");
            ok = false;
        } else {
            vm_set_value(&m->registers[a]->data.cons.car, m->registers[b]);
        }
    } else if (op == RVM_OP_CLOSURE) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid destination register");
            ok = false;
        } else if (m->ip >= m->word_count) {
            vm_set_error(m, "rvm: closure missing target word");
            ok = false;
        } else {
            uint32_t target = m->words[m->ip++];
            unsigned capture_count = b;
            if (target >= m->word_count) {
                vm_set_error(m, "rvm: closure target out of range");
                ok = false;
            } else if (m->ip + capture_count > m->word_count) {
                vm_set_error(m, "rvm: closure capture list truncated");
                ok = false;
            } else {
                size_t slots_start = m->ip;
                m->ip += capture_count;
                if (capture_count > 0 &&
                    (m->frames.count == 0 ||
                     m->frames.values[m->frames.count - 1].local_count == 0)) {
                    vm_set_error(m, "rvm: closure capture outside frame");
                    ok = false;
                } else {
                    lisp_value *captures = lisp_nil();
                    bool valid = true;
                    for (size_t j = capture_count; j > 0 && valid; j--) {
                        unsigned slot = m->words[slots_start + j - 1];
                        if (slot >= m->frames.values[m->frames.count - 1].local_count ||
                            m->fp + slot >= m->data_stack.count) {
                            vm_set_error(m, "rvm: closure capture slot out of range");
                            ok = false;
                            valid = false;
                        } else {
                            lisp_value *cell = m->data_stack.values[m->fp + slot];
                            if (!vm_cell_p(cell)) {
                                vm_set_error(m, "rvm: closure capture slot is not a cell");
                                ok = false;
                                valid = false;
                            } else {
                                lisp_value *node = lisp_cons(cell, captures);
                                lisp_release(&captures);
                                captures = node;
                            }
                        }
                    }
                    if (valid) {
                        lisp_value *marker = lisp_symbol("rvm-closure");
                        lisp_value *target_value = lisp_number((double)target);
                        lisp_value *tail = lisp_cons(target_value, captures);
                        lisp_value *closure = lisp_cons(marker, tail);
                        lisp_release(&marker);
                        lisp_release(&target_value);
                        lisp_release(&tail);
                        vm_set_value(&m->registers[a], closure);
                        lisp_release(&closure);
                    }
                    lisp_release(&captures);
                }
            }
        }
    } else if (op == RVM_OP_GETCAPTURE) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (m->call_stack.count == 0) {
            vm_set_error(m, "rvm: getcapture outside closure call");
            ok = false;
        } else {
            lisp_value *closure = m->call_stack.closures[m->call_stack.count - 1];
            lisp_value *captures = lisp_nil();
            uint32_t target = 0;
            if (!vm_closure_parts(closure, &captures, &target)) {
                vm_set_error(m, "rvm: getcapture outside closure");
                ok = false;
            } else {
                lisp_value *cursor = captures;
                unsigned index = b;
                while (index > 0 && cursor && cursor->type == LISP_CONS) {
                    cursor = cursor->data.cons.cdr;
                    index--;
                }
                if (index > 0 || !cursor || cursor->type != LISP_CONS) {
                    vm_set_error(m, "rvm: capture index out of range");
                    ok = false;
                } else {
                    lisp_value *cell = cursor->data.cons.car;
                    if (!vm_cell_p(cell)) {
                        vm_set_error(m, "rvm: captured value is not a cell");
                        ok = false;
                    } else {
                        vm_set_value(&m->registers[a], cell);
                    }
                }
            }
        }
    } else if (op == RVM_OP_EQ || op == RVM_OP_EQUAL) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
            c >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            bool equal = op == RVM_OP_EQ
                             ? vm_scalar_equal(m->registers[b], m->registers[c])
                             : vm_data_equal(m->registers[b], m->registers[c]);
            lisp_value *result = lisp_bool(equal);
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_STRCAT) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
            c >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_STRING ||
                   !m->registers[c] || m->registers[c]->type != LISP_STRING) {
            vm_set_error(m, "rvm: strcat expects strings");
            ok = false;
        } else {
            const char *left = m->registers[b]->data.string;
            const char *right = m->registers[c]->data.string;
            size_t left_len = strlen(left), right_len = strlen(right);
            char *out = malloc(left_len + right_len + 1);
            if (!out) {
                vm_set_error(m, "rvm: out of memory concatenating strings");
                ok = false;
            } else {
                memcpy(out, left, left_len);
                memcpy(out + left_len, right, right_len + 1);
                lisp_value *result = lisp_string(out);
                free(out);
                vm_set_value(&m->registers[a], result);
                lisp_release(&result);
            }
        }
    } else if (op == RVM_OP_STRLEN) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_STRING) {
            vm_set_error(m, "rvm: strlen expects a string");
            ok = false;
        } else {
            lisp_value *result = lisp_number((double)strlen(m->registers[b]->data.string));
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_STRTAKE || op == RVM_OP_STRDROP) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
            c >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *result = vm_slice_string(m->registers[b], m->registers[c],
                                                 op == RVM_OP_STRTAKE);
            if (!result) {
                vm_set_error(m, "rvm: invalid string slice arguments");
                ok = false;
            } else {
                vm_set_value(&m->registers[a], result);
                lisp_release(&result);
            }
        }
    } else if (op == RVM_OP_CONS) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
            c >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *result = lisp_cons(m->registers[b], m->registers[c]);
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_CAR || op == RVM_OP_CDR) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type == LISP_NIL) {
            vm_set_value(&m->registers[a], lisp_nil());
        } else if (m->registers[b]->type != LISP_CONS) {
            vm_set_error(m, "rvm: car/cdr expects a list");
            ok = false;
        } else {
            lisp_value *value = op == RVM_OP_CAR
                                    ? m->registers[b]->data.cons.car
                                    : m->registers[b]->data.cons.cdr;
            vm_set_value(&m->registers[a], value);
        }
    } else if (op == RVM_OP_NULLP || op == RVM_OP_PAIRP) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *value = m->registers[b];
            bool result_flag = op == RVM_OP_NULLP
                                   ? (!value || value->type == LISP_NIL)
                                   : (value && value->type == LISP_CONS);
            lisp_value *result = lisp_bool(result_flag);
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_LENGTH) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            int length = vm_list_length(m->registers[b]);
            if (length < 0) {
                vm_set_error(m, "rvm: length expects a proper list");
                ok = false;
            } else {
                lisp_value *result = lisp_number((double)length);
                vm_set_value(&m->registers[a], result);
                lisp_release(&result);
            }
        }
    } else if (op == RVM_OP_NTH) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
            c >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_NUMBER ||
                   !isfinite(m->registers[b]->data.number) ||
                   m->registers[b]->data.number < 0 ||
                   floor(m->registers[b]->data.number) != m->registers[b]->data.number ||
                   vm_list_length(m->registers[c]) < 0) {
            vm_set_error(m, "rvm: nth expects a nonnegative integer and list");
            ok = false;
        } else {
            size_t index = (size_t)m->registers[b]->data.number;
            lisp_value *cursor = m->registers[c];
            while (index > 0 && cursor && cursor->type == LISP_CONS) {
                cursor = cursor->data.cons.cdr;
                index--;
            }
            if (cursor && cursor->type == LISP_CONS)
                vm_set_value(&m->registers[a], cursor->data.cons.car);
            else
                vm_set_value(&m->registers[a], lisp_nil());
        }
    } else if (op == RVM_OP_APPEND) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
            c >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!vm_proper_list_p(m->registers[b]) ||
                   !vm_proper_list_p(m->registers[c])) {
            vm_set_error(m, "rvm: append expects proper lists");
            ok = false;
        } else {
            lisp_value *result = vm_append_lists(m->registers[b], m->registers[c]);
            if (!result) {
                vm_set_error(m, "rvm: out of memory appending lists");
                ok = false;
            } else {
                vm_set_value(&m->registers[a], result);
                lisp_release(&result);
            }
        }
    } else if (op == RVM_OP_REVERSE) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!vm_proper_list_p(m->registers[b])) {
            vm_set_error(m, "rvm: reverse expects a proper list");
            ok = false;
        } else {
            lisp_value *result = vm_reverse_list(m->registers[b]);
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_SPLITLINES) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_STRING) {
            vm_set_error(m, "rvm: splitlines expects a string");
            ok = false;
        } else {
            lisp_value *result = vm_split_lines(m->registers[b]);
            if (!result) {
                vm_set_error(m, "rvm: out of memory splitting lines");
                ok = false;
            } else {
                vm_set_value(&m->registers[a], result);
                lisp_release(&result);
            }
        }
    } else if (op == RVM_OP_TOSTRING) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            char *text = lisp_write(m->registers[b]);
            lisp_value *result = lisp_string(text ? text : "nil");
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_GENSYM) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (m->registers[b] && m->registers[b]->type != LISP_STRING &&
                   m->registers[b]->type != LISP_NIL) {
            vm_set_error(m, "rvm: gensym prefix must be a string");
            ok = false;
        } else {
            const char *prefix = (m->registers[b] && m->registers[b]->type == LISP_STRING)
                                     ? m->registers[b]->data.string : "g";
            size_t prefix_len = strlen(prefix);
            char *name = malloc(prefix_len + 32);
            if (!name) {
                vm_set_error(m, "rvm: out of memory creating gensym");
                ok = false;
            } else {
                snprintf(name, prefix_len + 32, "%s%lu", prefix, ++m->gensym_counter);
                lisp_value *result = lisp_symbol(name);
                free(name);
                vm_set_value(&m->registers[a], result);
                lisp_release(&result);
            }
        }
    } else if (op == RVM_OP_RAISE) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            char message[256];
            lisp_value *value = m->registers[a];
            if (value && value->type == LISP_STRING) {
                snprintf(message, sizeof(message), "%s", value->data.string);
            } else {
                char *text = lisp_write(value ? value : lisp_nil());
                snprintf(message, sizeof(message), "%s", text ? text : "error");
            }
            vm_set_error(m, message);
            ok = false;
        }
    } else if (op == RVM_OP_LOCATION) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *value = m->registers[b];
            lisp_value *result = lisp_nil();
            if (value && value->line > 0) {
                lisp_value *column = lisp_number((double)value->column);
                lisp_value *column_tail = lisp_cons(column, lisp_nil());
                lisp_release(&column);
                lisp_value *line = lisp_number((double)value->line);
                result = lisp_cons(line, column_tail);
                lisp_release(&line);
                lisp_release(&column_tail);
            }
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_NUMBERP || op == RVM_OP_STRINGP ||
               op == RVM_OP_SYMBOLP) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *value = m->registers[b];
            bool matched = value && ((op == RVM_OP_NUMBERP && value->type == LISP_NUMBER) ||
                                     (op == RVM_OP_STRINGP && value->type == LISP_STRING) ||
                                     (op == RVM_OP_SYMBOLP && value->type == LISP_SYMBOL));
            lisp_value *result = lisp_bool(matched);
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_READFILE) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_STRING) {
            vm_set_error(m, "rvm: readfile expects a path string");
            ok = false;
        } else {
            char *content = vm_read_entire_file(m->registers[b]->data.string);
            if (!content) {
                vm_set_error(m, "rvm: could not read file");
                ok = false;
            } else {
                lisp_value *result = lisp_string(content);
                free(content);
                vm_set_value(&m->registers[a], result);
                lisp_release(&result);
            }
        }
    } else if (op == RVM_OP_READALL) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_STRING) {
            vm_set_error(m, "rvm: readall expects a source string");
            ok = false;
        } else {
            lisp_gc_pause();
            lisp_value *forms = lisp_read_all(m->registers[b]->data.string);
            lisp_gc_resume();
            vm_set_value(&m->registers[a], forms ? forms : lisp_nil());
            if (forms && forms->type != LISP_NIL) lisp_release(&forms);
        }
    } else if (op == RVM_OP_MKVALUES) {
        unsigned argc = a;
        if (m->data_stack.count < argc) {
            vm_set_error(m, "rvm: mkvalues stack underflow");
            ok = false;
        } else if (argc == 1) {
            lisp_value *value = m->data_stack.values[--m->data_stack.count];
            m->data_stack.values[m->data_stack.count] = lisp_nil();
            vm_set_value(&m->registers[0], value);
            lisp_release(&value);
        } else {
            lisp_value *list = lisp_nil();
            for (unsigned i = 0; i < argc; i++) {
                lisp_value *value = m->data_stack.values[--m->data_stack.count];
                m->data_stack.values[m->data_stack.count] = lisp_nil();
                lisp_value *node = lisp_cons(value, list);
                lisp_release(&value);
                lisp_release(&list);
                list = node;
            }
            lisp_entity *entity = lisp_entity_create("__multiple-values");
            if (!entity) {
                lisp_release(&list);
                vm_set_error(m, "rvm: out of memory creating values");
                ok = false;
            } else {
                lisp_entity_set(entity, "values", list);
                lisp_value *wrapped = lisp_entity_value(entity);
                lisp_entity_release(&entity);
                lisp_release(&list);
                vm_set_value(&m->registers[0], wrapped);
                lisp_release(&wrapped);
            }
        }
    } else if (op == RVM_OP_VALUESLIST) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *value = m->registers[b];
            if (value && value->type == LISP_ENTITY &&
                value->data.entity &&
                strcmp(value->data.entity->name, "__multiple-values") == 0) {
                lisp_value *values = lisp_entity_get(value->data.entity, "values");
                vm_set_value(&m->registers[a], values ? values : lisp_nil());
            } else {
                lisp_value *node = lisp_cons(value ? value : lisp_nil(), lisp_nil());
                vm_set_value(&m->registers[a], node);
                lisp_release(&node);
            }
        }
    } else if (op == RVM_OP_CALLLIST) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *closure = m->registers[a];
            lisp_value *args_list = m->registers[b];
            lisp_value *captures = lisp_nil();
            uint32_t target = 0;
            if (!vm_closure_parts(closure, &captures, &target)) {
                vm_set_error(m, "rvm: call-list expects a closure");
                ok = false;
            } else if (!vm_proper_list_p(args_list)) {
                vm_set_error(m, "rvm: call-list expects a proper argument list");
                ok = false;
            } else {
                int argc = vm_list_length(args_list);
                if (argc < 0 || argc > RVM_REGISTER_COUNT) {
                    vm_set_error(m, "rvm: call-list argument count out of range");
                    ok = false;
                } else if (target >= m->word_count) {
                    vm_set_error(m, "rvm: closure target out of range");
                    ok = false;
                } else {
                    args_list = lisp_retain(args_list);
                    if (!vm_call_push(&m->call_stack, (uint32_t)m->ip, closure)) {
                        lisp_release(&args_list);
                        vm_set_error(m, "rvm: out of memory growing call stack");
                        ok = false;
                    } else {
                        vm_tail_save_registers(m);
                        unsigned index = 0;
                        lisp_value *cursor = args_list;
                        while (cursor && cursor->type == LISP_CONS) {
                            vm_set_value(&m->registers[index], cursor->data.cons.car);
                            index++;
                            cursor = cursor->data.cons.cdr;
                        }
                        m->argc = (unsigned)argc;
                        m->ip = target;
                        lisp_release(&args_list);
                    }
                }
            }
        }
    } else if (op == RVM_OP_CATCH) {
        if (m->ip >= m->word_count) {
            vm_set_error(m, "rvm: catch missing handler target");
            ok = false;
        } else {
            uint32_t handler = m->words[m->ip++];
            if (handler >= m->word_count) {
                vm_set_error(m, "rvm: catch handler out of range");
                ok = false;
            } else if (m->data_stack.count < 2) {
                vm_set_error(m, "rvm: catch requires tag and thunk on stack");
                ok = false;
            } else {
                lisp_value *closure = m->data_stack.values[--m->data_stack.count];
                m->data_stack.values[m->data_stack.count] = lisp_nil();
                lisp_value *tag = m->data_stack.values[--m->data_stack.count];
                m->data_stack.values[m->data_stack.count] = lisp_nil();
                lisp_value *captures = lisp_nil();
                uint32_t target = 0;
                if (!vm_closure_parts(closure, &captures, &target)) {
                    lisp_release(&closure);
                    lisp_release(&tag);
                    vm_set_error(m, "rvm: catch expects a closure thunk");
                    ok = false;
                } else if (target >= m->word_count) {
                    lisp_release(&closure);
                    lisp_release(&tag);
                    vm_set_error(m, "rvm: closure target out of range");
                    ok = false;
                } else {
                    VmCatch record;
                    memset(&record, 0, sizeof(record));
                    record.tag = tag;
                    for (size_t i = 0; i < RVM_REGISTER_COUNT; i++)
                        record.saved_regs[i] = lisp_retain(m->registers[i]);
                    record.handler_ip = handler;
                    record.data_count = m->data_stack.count;
                    record.frames_count = m->frames.count;
                    record.fp = m->fp;
                    record.call_count = m->call_stack.count;
                    record.argc = m->argc;
                    if (!vm_catch_push(&m->catches, &record)) {
                        vm_catch_release(&record);
                        lisp_release(&closure);
                        vm_set_error(m, "rvm: out of memory growing catch stack");
                        ok = false;
                    } else if (!vm_call_push(&m->call_stack, (uint32_t)m->ip, closure)) {
                        VmCatch dropped = m->catches.values[--m->catches.count];
                        vm_catch_release(&dropped);
                        lisp_release(&closure);
                        vm_set_error(m, "rvm: out of memory growing call stack");
                        ok = false;
                    } else {
                        m->argc = 0;
                        m->ip = target;
                        lisp_release(&closure);
                    }
                }
            }
        }
    } else if (op == RVM_OP_CATCHPOP) {
        if (m->catches.count == 0) {
            vm_set_error(m, "rvm: catch-pop without active catch");
            ok = false;
        } else {
            VmCatch record = m->catches.values[--m->catches.count];
            vm_catch_release(&record);
        }
    } else if (op == RVM_OP_THROW) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *tag = m->registers[a];
            size_t match = m->catches.count;
            for (size_t i = m->catches.count; i > 0; i--) {
                if (vm_data_equal(tag, m->catches.values[i - 1].tag)) {
                    match = i - 1;
                    break;
                }
            }
            if (match == m->catches.count) {
                vm_set_error(m, "rvm: uncaught thrown condition");
                ok = false;
            } else {
                lisp_value *thrown = lisp_retain(m->registers[b] ? m->registers[b] : lisp_nil());
                VmCatch record = m->catches.values[match];
                for (size_t i = m->catches.count; i > match + 1; i--)
                    vm_catch_release(&m->catches.values[i - 1]);
                m->catches.count = match;
                while (m->call_stack.count > record.call_count) {
                    uint32_t ignored_ip = 0;
                    vm_call_pop(&m->call_stack, &ignored_ip);
                }
                m->frames.count = record.frames_count;
                m->fp = record.fp;
                while (m->data_stack.count > record.data_count) {
                    lisp_value *value = m->data_stack.values[--m->data_stack.count];
                    m->data_stack.values[m->data_stack.count] = lisp_nil();
                    if (value && value->type != LISP_NIL) lisp_release(&value);
                }
                for (size_t i = 0; i < RVM_REGISTER_COUNT; i++) {
                    vm_set_value(&m->registers[i], record.saved_regs[i]);
                    if (record.saved_regs[i] && record.saved_regs[i]->type != LISP_NIL)
                        lisp_release(&record.saved_regs[i]);
                    record.saved_regs[i] = lisp_nil();
                }
                if (record.tag && record.tag->type != LISP_NIL)
                    lisp_release(&record.tag);
                record.tag = lisp_nil();
                m->argc = record.argc;
                vm_set_value(&m->registers[0], thrown);
                lisp_release(&thrown);
                m->ip = record.handler_ip;
            }
        }
    } else if (op == RVM_OP_SETARGC) {
        if (a > RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: setargc argument count out of range");
            ok = false;
        } else {
            m->argc = a;
        }
    } else if (op == RVM_OP_GETARGC) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *result = lisp_number((double)m->argc);
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_RESTLIST) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *result = lisp_nil();
            for (unsigned i = m->argc; i > b; i--) {
                lisp_value *node = lisp_cons(m->registers[i - 1], result);
                lisp_release(&result);
                result = node;
            }
            vm_set_value(&m->registers[a], result);
            if (result && result->type != LISP_NIL) lisp_release(&result);
        }
    } else if (op == RVM_OP_HOSTCALL) {
        unsigned argc = a;
        unsigned index = (b << 8) | c;
        if (argc > RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: hostcall argument count out of range");
            ok = false;
        } else if (index >= m->const_count) {
            vm_set_error(m, "rvm: hostcall name index out of range");
            ok = false;
        } else {
            lisp_value *value = m->consts;
            for (unsigned i = 0; i < index && value && value->type == LISP_CONS; i++)
                value = value->data.cons.cdr;
            lisp_value *name_value = (value && value->type == LISP_CONS)
                                         ? value->data.cons.car : NULL;
            const char *name = NULL;
            if (name_value && name_value->type == LISP_SYMBOL)
                name = name_value->data.symbol;
            else if (name_value && name_value->type == LISP_STRING)
                name = name_value->data.string;
            if (!name) {
                vm_set_error(m, "rvm: invalid hostcall name constant");
                ok = false;
            } else if (!m->host_env) {
                vm_set_error(m, "rvm: hostcall has no host environment");
                ok = false;
            } else {
                lisp_value *binding = lisp_env_lookup(m->host_env, name);
                if (!binding || binding->type != LISP_BUILTIN ||
                    !binding->data.builtin.fn) {
                    vm_set_error(m, "rvm: unknown host binding");
                    ok = false;
                } else {
                    lisp_value *call_args = lisp_nil();
                    for (unsigned i = argc; i > 0; i--) {
                        lisp_value *node = lisp_cons(m->registers[i - 1], call_args);
                        lisp_release(&call_args);
                        call_args = node;
                    }
                    lisp_value *result = binding->data.builtin.fn(m->host_env, call_args);
                    lisp_release(&call_args);
                    if (lisp_error_occurred()) {
                        if (result && result->type != LISP_NIL) lisp_release(&result);
                        vm_set_error(m, "rvm: host call failed");
                        ok = false;
                    } else {
                        vm_set_value(&m->registers[0], result);
                        if (result && result->type != LISP_NIL) lisp_release(&result);
                    }
                }
            }
        }
    } else if (op == RVM_OP_FLOOR || op == RVM_OP_CEIL ||
               op == RVM_OP_ABS || op == RVM_OP_SQRT) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_NUMBER) {
            vm_set_error(m, "rvm: numeric math op expects a number");
            ok = false;
        } else {
            double input = m->registers[b]->data.number;
            double output = input;
            if (op == RVM_OP_FLOOR) output = floor(input);
            else if (op == RVM_OP_CEIL) output = ceil(input);
            else if (op == RVM_OP_ABS) output = fabs(input);
            else output = sqrt(input);
            lisp_value *result = lisp_number(output);
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_UTF8LEN) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_STRING) {
            vm_set_error(m, "rvm: utf8len expects a string");
            ok = false;
        } else {
            lisp_value *result = lisp_number((double)vm_utf8_count(m->registers[b]->data.string));
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_UTF8TAKE || op == RVM_OP_UTF8DROP) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
            c >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *result = vm_slice_utf8(m->registers[b], m->registers[c],
                                               op == RVM_OP_UTF8TAKE);
            if (!result) {
                vm_set_error(m, "rvm: invalid utf8 string slice arguments");
                ok = false;
            } else {
                vm_set_value(&m->registers[a], result);
                lisp_release(&result);
            }
        }
    } else if (op == RVM_OP_LISTP || op == RVM_OP_BOOLP || op == RVM_OP_INTP) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            lisp_value *value = m->registers[b];
            bool matched = false;
            if (op == RVM_OP_LISTP) matched = vm_proper_list_p(value);
            else if (op == RVM_OP_BOOLP) matched = value && value->type == LISP_BOOL;
            else matched = value && value->type == LISP_NUMBER &&
                           isfinite(value->data.number) &&
                           floor(value->data.number) == value->data.number;
            lisp_value *result = lisp_bool(matched);
            vm_set_value(&m->registers[a], result);
            lisp_release(&result);
        }
    } else if (op == RVM_OP_INC || op == RVM_OP_DEC) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[a] || m->registers[a]->type != LISP_NUMBER) {
            vm_set_error(m, "rvm: inc/dec requires a numeric register");
            ok = false;
        } else {
            double result = m->registers[a]->data.number +
                            (op == RVM_OP_INC ? 1.0 : -1.0);
            lisp_value *created = lisp_number(result);
            vm_set_value(&m->registers[a], created);
            lisp_release(&created);
        }
    } else if (op == RVM_OP_LDA) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid destination register");
            ok = false;
        } else {
            unsigned index = (b << 8) | c;
            lisp_value *value = m->consts;
            if (index >= m->const_count) {
                vm_set_error(m, "rvm: constant index out of range");
                ok = false;
            } else {
                for (unsigned i = 0; i < index && value && value->type == LISP_CONS; i++)
                    value = value->data.cons.cdr;
                if (!value || value->type != LISP_CONS) {
                    vm_set_error(m, "rvm: invalid constant table");
                    ok = false;
                } else {
                    vm_set_value(&m->registers[a], value->data.cons.car);
                }
            }
        }
    } else if (op == RVM_OP_MOV) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else {
            vm_set_value(&m->registers[a], m->registers[b]);
        }
    } else if (op == RVM_OP_ADD || op == RVM_OP_SUB ||
               op == RVM_OP_MUL || op == RVM_OP_DIV) {
        if (a >= RVM_REGISTER_COUNT || b >= RVM_REGISTER_COUNT ||
            c >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!m->registers[b] || m->registers[b]->type != LISP_NUMBER ||
                   !m->registers[c] || m->registers[c]->type != LISP_NUMBER) {
            vm_set_error(m, "rvm: arithmetic requires numeric registers");
            ok = false;
        } else {
            double result = m->registers[b]->data.number;
            double operand = m->registers[c]->data.number;
            if (op == RVM_OP_ADD) result += operand;
            else if (op == RVM_OP_SUB) result -= operand;
            else if (op == RVM_OP_MUL) result *= operand;
            else if (operand == 0.0) {
                vm_set_error(m, "rvm: division by zero");
                ok = false;
            } else {
                result /= operand;
            }
            if (ok) {
                lisp_value *created = lisp_number(result);
                vm_set_value(&m->registers[a], created);
                lisp_release(&created);
            }
        }
    } else if (op == RVM_OP_PRINT) {
        if (a >= RVM_REGISTER_COUNT) {
            vm_set_error(m, "rvm: invalid register");
            ok = false;
        } else if (!vm_output_push(m, m->registers[a])) {
            vm_set_error(m, "rvm: print failed");
            ok = false;
        }
    } else if (op == RVM_OP_STA) {
        unsigned address = b | (c << 8);
        if (a >= RVM_REGISTER_COUNT || address >= RVM_MEMORY_SIZE) {
            vm_set_error(m, "rvm: invalid register or memory address");
            ok = false;
        } else {
            vm_set_value(&m->memory[address], m->registers[a]);
        }
    } else if (op == RVM_OP_LDM) {
        unsigned address = b | (c << 8);
        if (a >= RVM_REGISTER_COUNT || address >= RVM_MEMORY_SIZE) {
            vm_set_error(m, "rvm: invalid register or memory address");
            ok = false;
        } else {
            vm_set_value(&m->registers[a], m->memory[address]);
        }
    } else {
        vm_set_error(m, "rvm: unknown opcode");
        ok = false;
    }
    if (ok) {
        m->steps++;
        if (!m->halted && m->ip >= m->word_count)
            vm_set_error(m, "rvm: program ended without HALT");
    }
    return ok;
}

static void vm_list_prepend(lisp_value **list, lisp_value *item) {
    lisp_value *cell = lisp_cons(item, *list);
    lisp_release(&item);
    lisp_release(list);
    *list = cell;
}

static char *vm_snapshot_text(lisp_value *value) {
    if (vm_cell_p(value)) return lisp_write(value->data.cons.car);
    lisp_value *captures = lisp_nil();
    uint32_t target = 0;
    if (vm_closure_parts(value, &captures, &target)) return "#<closure>";
    return lisp_write(value);
}

static lisp_value *vm_machine_snapshot(VmMachine *m) {
    lisp_gc_pause();
    lisp_value *output = lisp_nil();
    for (size_t i = m->output_count; i > 0; i--) {
        char *text = vm_snapshot_text(m->output_values[i - 1]);
        lisp_value *str = lisp_string(text);
        vm_list_prepend(&output, str);
    }
    lisp_value *memory = lisp_nil();
    for (int addr = RVM_MEMORY_SIZE - 1; addr >= 0; addr--) {
        lisp_value *value = m->memory[addr];
        if (!value || value->type == LISP_NIL) continue;
        char *text = vm_snapshot_text(value);
        lisp_value *str = lisp_string(text);
        lisp_value *tail = lisp_cons(str, lisp_nil());
        lisp_release(&str);
        lisp_value *number = lisp_number(addr);
        lisp_value *pair = lisp_cons(number, tail);
        lisp_release(&number);
        lisp_release(&tail);
        vm_list_prepend(&memory, pair);
    }
    lisp_value *registers = lisp_nil();
    for (int i = RVM_REGISTER_COUNT - 1; i >= 0; i--) {
        char *text = vm_snapshot_text(m->registers[i]);
        lisp_value *str = lisp_string(text);
        vm_list_prepend(&registers, str);
    }
    lisp_value *stack = lisp_nil();
    for (size_t i = 0; i < m->data_stack.count; i++) {
        lisp_value *value = m->data_stack.values[i];
        char *text = vm_snapshot_text(value ? value : lisp_nil());
        lisp_value *str = lisp_string(text);
        vm_list_prepend(&stack, str);
    }
    lisp_value *error = lisp_nil();
    if (m->error) {
        char message[sizeof(m->error_message) + 512];
        vm_format_error(m, message, sizeof(message));
        error = lisp_string(message);
    } else {
        error = lisp_string("");
    }
    lisp_value *source = lisp_nil();
    long source_index = m->last_source_index;
    if (source_index < 0 && m->ip < m->word_count)
        source_index = vm_source_at(m, m->ip);
    if (source_index >= 0 &&
        (size_t)source_index < m->source_count) {
        VmSource *src = &m->sources[source_index];
        lisp_value *file = lisp_string(src->file ? src->file : "");
        lisp_value *line = lisp_number((double)src->line);
        lisp_value *column = lisp_number((double)src->column);
        source = lisp_cons(file, lisp_cons(line, lisp_cons(column, lisp_nil())));
        lisp_release(&file);
        lisp_release(&line);
        lisp_release(&column);
    }
    lisp_value *steps = lisp_number((double)m->steps);
    lisp_value *last_line = lisp_number((double)m->last_line);
    int32_t line = vm_current_line(m);
    lisp_value *line_value = lisp_number((double)line);
    lisp_value *halted = lisp_bool(m->halted);
    lisp_value *ok = lisp_bool(!m->error);
    lisp_value *started = lisp_bool(true);

    lisp_value *result = lisp_nil();
    vm_list_prepend(&result, source);
    vm_list_prepend(&result, stack);
    vm_list_prepend(&result, output);
    vm_list_prepend(&result, memory);
    vm_list_prepend(&result, registers);
    vm_list_prepend(&result, error);
    vm_list_prepend(&result, steps);
    vm_list_prepend(&result, last_line);
    vm_list_prepend(&result, line_value);
    vm_list_prepend(&result, halted);
    vm_list_prepend(&result, ok);
    vm_list_prepend(&result, started);
    lisp_value *tag = lisp_symbol("rvm-snapshot");
    vm_list_prepend(&result, tag);
    lisp_gc_resume();
    return result;
}

static lisp_value *builtin_rvm_run_impl(lisp_env *env, lisp_value *args,
                                        const char *name, bool print_stdout) {
    if (!args || args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        char message[128];
        snprintf(message, sizeof(message), "%s expects one bytecode value", name);
        lisp_transaction_error(message);
        return lisp_nil();
    }
    VmMachine m;
    const char *error = NULL;
    if (!vm_machine_load(&m, args->data.cons.car, &error)) {
        vm_machine_destroy(&m);
        lisp_transaction_error(error);
        return lisp_nil();
    }
    m.print_stdout = print_stdout;
    m.host_env = env;
    lisp_gc_pause();
    while (!m.halted && !m.error) vm_step(&m);
    lisp_value *result = lisp_nil();
    if (!m.error) {
        for (size_t i = m.output_count; i > 0; i--)
            vm_list_prepend(&result, lisp_retain(m.output_values[i - 1]));
    }
    lisp_gc_resume();
    bool failed = m.error;
    if (failed) {
        // Error text must survive vm_machine_destroy clearing state.
        char message[sizeof(m.error_message) + 512];
        vm_format_error(&m, message, sizeof(message));
        vm_machine_destroy(&m);
        lisp_transaction_error(message);
        return lisp_nil();
    }
    vm_machine_destroy(&m);
    return result;
}

static lisp_value *builtin_rvm_run(lisp_env *env, lisp_value *args) {
    return builtin_rvm_run_impl(env, args, "rvm-run", true);
}

static lisp_value *builtin_rvm_run_silent(lisp_env *env, lisp_value *args) {
    return builtin_rvm_run_impl(env, args, "rvm-run-silent", false);
}

static lisp_value *builtin_rvm_version(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("rvm-version expects no arguments");
        return lisp_nil();
    }
    return lisp_number(RVM_VERSION);
}

static lisp_value *builtin_rvm_debug_start(lisp_env *env, lisp_value *args) {
    (void)env;
    if (!args || args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL ||
        args->data.cons.car->type != LISP_CONS) {
        lisp_transaction_error("rvm-debug-start expects bytecode");
        return lisp_nil();
    }
    if (debug_active) {
        vm_machine_destroy(&debug_machine);
        debug_active = false;
    }
    const char *error = NULL;
    if (!vm_machine_load(&debug_machine, args->data.cons.car, &error)) {
        vm_machine_destroy(&debug_machine);
        lisp_transaction_error(error);
        return lisp_nil();
    }
    debug_machine.host_env = env;
    debug_active = true;
    return vm_machine_snapshot(&debug_machine);
}

static lisp_value *builtin_rvm_debug_continue(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("rvm-debug-continue expects no arguments");
        return lisp_nil();
    }
    if (!debug_active) {
        lisp_transaction_error("rvm-debug-continue: no active debug session");
        return lisp_nil();
    }
    if (!debug_machine.halted && !debug_machine.error) {
        lisp_gc_pause();
        vm_step(&debug_machine);
        lisp_gc_resume();
    }
    return vm_machine_snapshot(&debug_machine);
}

static lisp_value *builtin_rvm_debug_to_line(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("rvm-debug-to-line expects one line number");
        return lisp_nil();
    }
    double raw = args->data.cons.car->data.number;
    if (!isfinite(raw) || raw < 0 || raw > 1000000 || floor(raw) != raw) {
        lisp_transaction_error("rvm-debug-to-line: invalid line number");
        return lisp_nil();
    }
    if (!debug_active) {
        lisp_transaction_error("rvm-debug-to-line: no active debug session");
        return lisp_nil();
    }
    int32_t target = (int32_t)raw;
    bool has_word = false;
    if (debug_machine.line_map) {
        for (size_t i = 0; i < debug_machine.line_count; i++)
            if (debug_machine.line_map[i] == target) {
                has_word = true;
                break;
            }
    }
    vm_machine_reset_state(&debug_machine);
    lisp_gc_pause();
    size_t limit = 1000000;
    while (!debug_machine.halted && !debug_machine.error &&
           debug_machine.steps < limit && debug_machine.ip < debug_machine.word_count) {
        int32_t current = debug_machine.line_map
                              ? debug_machine.line_map[debug_machine.ip]
                              : -1;
        if (has_word ? current == target : current > target)
            break;
        vm_step(&debug_machine);
    }
    lisp_gc_resume();
    return vm_machine_snapshot(&debug_machine);
}

static lisp_value *builtin_rvm_debug_reset(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("rvm-debug-reset expects no arguments");
        return lisp_nil();
    }
    if (!debug_active) {
        lisp_transaction_error("rvm-debug-reset: no active debug session");
        return lisp_nil();
    }
    vm_machine_reset_state(&debug_machine);
    return vm_machine_snapshot(&debug_machine);
}

static lisp_value *builtin_rvm_debug_stop(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("rvm-debug-stop expects no arguments");
        return lisp_nil();
    }
    if (debug_active) {
        vm_machine_destroy(&debug_machine);
        debug_active = false;
    }
    return lisp_bool(true);
}

static lisp_value *builtin_rvm_world_start(lisp_env *env, lisp_value *args) {
    if (!args || args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("rvm-world-start expects one bytecode value");
        return lisp_nil();
    }
    if (world_active) {
        vm_machine_destroy(&world_machine);
        world_active = false;
    }
    const char *error = NULL;
    if (!vm_machine_load(&world_machine, args->data.cons.car, &error)) {
        vm_machine_destroy(&world_machine);
        lisp_transaction_error(error);
        return lisp_nil();
    }
    world_machine.host_env = env;
    world_machine.print_stdout = true;
    lisp_gc_pause();
    while (!world_machine.halted && !world_machine.error)
        vm_step(&world_machine);
    lisp_gc_resume();
    if (world_machine.error) {
        char message[sizeof(world_machine.error_message) + 512];
        vm_format_error(&world_machine, message, sizeof(message));
        vm_machine_destroy(&world_machine);
        lisp_transaction_error(message);
        return lisp_nil();
    }
    world_active = true;
    return lisp_bool(true);
}

static lisp_value *builtin_rvm_world_call(lisp_env *env, lisp_value *args) {
    if (!world_active) {
        lisp_transaction_error("rvm-world-call: no active world");
        return lisp_nil();
    }
    if (!args || args->type != LISP_CONS) {
        lisp_transaction_error("rvm-world-call expects a label name");
        return lisp_nil();
    }
    lisp_value *name_value = args->data.cons.car;
    const char *name = NULL;
    if (name_value && name_value->type == LISP_SYMBOL)
        name = name_value->data.symbol;
    else if (name_value && name_value->type == LISP_STRING)
        name = name_value->data.string;
    if (!name) {
        lisp_transaction_error("rvm-world-call label must be a symbol or string");
        return lisp_nil();
    }
    lisp_value *call_args = args->data.cons.cdr;
    int argc = vm_list_length(call_args);
    if (argc < 0 || argc > RVM_REGISTER_COUNT) {
        lisp_transaction_error("rvm-world-call invalid argument list");
        return lisp_nil();
    }
    uint32_t target = 0;
    if (!vm_machine_find_label(&world_machine, name, &target)) {
        char message[256];
        snprintf(message, sizeof(message), "rvm-world-call: unknown label: %s", name);
        lisp_transaction_error(message);
        return lisp_nil();
    }
    if (target >= world_machine.word_count) {
        lisp_transaction_error("rvm-world-call: label target out of range");
        return lisp_nil();
    }
    if (world_machine.call_stack.count != 0 || world_machine.frames.count != 0 ||
        world_machine.data_stack.count != 0 || world_machine.catches.count != 0) {
        lisp_transaction_error("rvm-world-call: VM state is not idle");
        return lisp_nil();
    }
    world_machine.host_env = env;
    world_machine.halted = false;
    world_machine.error = false;
    world_machine.error_message[0] = '\0';
    for (size_t i = 0; i < RVM_REGISTER_COUNT; i++)
        vm_set_value(&world_machine.registers[i], lisp_nil());
    int index = 0;
    for (lisp_value *cur = call_args; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        vm_set_value(&world_machine.registers[index], cur->data.cons.car);
        index++;
    }
    world_machine.argc = (unsigned)argc;
    if (!vm_call_push(&world_machine.call_stack, RVM_SENTINEL_RETURN, NULL)) {
        lisp_transaction_error("rvm-world-call: out of memory growing call stack");
        return lisp_nil();
    }
    world_machine.ip = target;
    lisp_gc_pause();
    while (!world_machine.halted && !world_machine.error)
        vm_step(&world_machine);
    lisp_gc_resume();
    if (world_machine.error) {
        char message[sizeof(world_machine.error_message) + 512];
        vm_format_error(&world_machine, message, sizeof(message));
        lisp_transaction_error(message);
        return lisp_nil();
    }
    return lisp_retain(world_machine.registers[0]);
}

static lisp_value *builtin_rvm_world_active(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("rvm-world-active? expects no arguments");
        return lisp_nil();
    }
    return lisp_bool(world_active);
}

static lisp_value *builtin_rvm_world_has_label(lisp_env *env, lisp_value *args) {
    (void)env;
    if (!args || args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("rvm-world-has-label? expects one label name");
        return lisp_nil();
    }
    if (!world_active) return lisp_bool(false);
    lisp_value *name_value = args->data.cons.car;
    const char *name = NULL;
    if (name_value && name_value->type == LISP_SYMBOL)
        name = name_value->data.symbol;
    else if (name_value && name_value->type == LISP_STRING)
        name = name_value->data.string;
    if (!name) {
        lisp_transaction_error("rvm-world-has-label? label must be a symbol or string");
        return lisp_nil();
    }
    uint32_t target = 0;
    return lisp_bool(vm_machine_find_label(&world_machine, name, &target));
}

static lisp_value *builtin_rvm_world_stop(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("rvm-world-stop expects no arguments");
        return lisp_nil();
    }
    if (world_active) {
        vm_machine_destroy(&world_machine);
        world_active = false;
    }
    return lisp_bool(true);
}

bool real_vm_world_active(void) {
    return world_active;
}

bool real_vm_world_has_label(const char *name) {
    if (!world_active || !name) return false;
    uint32_t target = 0;
    return vm_machine_find_label(&world_machine, name, &target);
}

void real_vm_world_stop(void) {
    if (world_active) {
        vm_machine_destroy(&world_machine);
        world_active = false;
    }
}

bool real_vm_world_call_hook(lisp_env *env, const char *name, lisp_value **result) {
    if (!world_active || !name) {
        lisp_transaction_error("rvm-world-call: no active world");
        return false;
    }
    lisp_value *name_value = lisp_symbol(name);
    lisp_value *args = lisp_cons(name_value, lisp_nil());
    lisp_release(&name_value);
    lisp_value *res = builtin_rvm_world_call(env, args);
    lisp_release(&args);
    if (lisp_error_occurred()) {
        if (res) lisp_release(&res);
        return false;
    }
    if (result) *result = res;
    else lisp_release(&res);
    return true;
}

void real_vm_bindings_register(lisp_env *env) {
    if (!env) return;
    lisp_env_define(env, "rvm-run", lisp_builtin(builtin_rvm_run, "rvm-run"));
    lisp_env_define(env, "rvm-run-silent",
                    lisp_builtin(builtin_rvm_run_silent, "rvm-run-silent"));
    lisp_env_define(env, "rvm-version", lisp_builtin(builtin_rvm_version, "rvm-version"));
    lisp_env_define(env, "rvm-debug-start",
                    lisp_builtin(builtin_rvm_debug_start, "rvm-debug-start"));
    lisp_env_define(env, "rvm-debug-continue",
                    lisp_builtin(builtin_rvm_debug_continue, "rvm-debug-continue"));
    lisp_env_define(env, "rvm-debug-to-line",
                    lisp_builtin(builtin_rvm_debug_to_line, "rvm-debug-to-line"));
    lisp_env_define(env, "rvm-debug-reset",
                    lisp_builtin(builtin_rvm_debug_reset, "rvm-debug-reset"));
    lisp_env_define(env, "rvm-debug-stop",
                    lisp_builtin(builtin_rvm_debug_stop, "rvm-debug-stop"));
    lisp_env_define(env, "rvm-world-start",
                    lisp_builtin(builtin_rvm_world_start, "rvm-world-start"));
    lisp_env_define(env, "rvm-world-call",
                    lisp_builtin(builtin_rvm_world_call, "rvm-world-call"));
    lisp_env_define(env, "rvm-world-active?",
                    lisp_builtin(builtin_rvm_world_active, "rvm-world-active?"));
    lisp_env_define(env, "rvm-world-has-label?",
                    lisp_builtin(builtin_rvm_world_has_label, "rvm-world-has-label?"));
    lisp_env_define(env, "rvm-world-stop",
                    lisp_builtin(builtin_rvm_world_stop, "rvm-world-stop"));
}
