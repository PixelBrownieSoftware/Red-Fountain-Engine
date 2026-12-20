#include "lisp.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <stdarg.h>
#include <math.h>

static lisp_value *nil_singleton = NULL;

typedef struct lisp_binding {
    char *symbol;
    lisp_value *value;
    struct lisp_binding *next;
    struct lisp_binding *hash_next;
} lisp_binding;

struct lisp_scope {
    lisp_env *env;
    int ref_count;
};

struct lisp_env {
    lisp_binding *bindings;
    lisp_scope *parent;
    lisp_scope *scope;
    void *host_data;
    lisp_binding **index;
    size_t binding_count;
};

/* Small call environments stay as lists; larger scopes get a lookup index. */
#define ENV_INDEX_BUCKETS 64
#define ENV_INDEX_THRESHOLD 16

static size_t binding_hash(const char *symbol) {
    uint32_t hash = 2166136261u;
    while (*symbol) {
        hash ^= (unsigned char)*symbol++;
        hash *= 16777619u;
    }
    return hash % ENV_INDEX_BUCKETS;
}

static lisp_binding *env_find_local(lisp_env *env, const char *symbol) {
    lisp_binding *binding = env->index ? env->index[binding_hash(symbol)] : env->bindings;
    while (binding) {
        if (strcmp(binding->symbol, symbol) == 0) return binding;
        binding = env->index ? binding->hash_next : binding->next;
    }
    return NULL;
}

static bool env_build_index(lisp_env *env) {
    env->index = calloc(ENV_INDEX_BUCKETS, sizeof(*env->index));
    if (!env->index) {
        lisp_transaction_error("Out of memory indexing environment");
        return false;
    }
    for (lisp_binding *binding = env->bindings; binding; binding = binding->next) {
        size_t bucket = binding_hash(binding->symbol);
        binding->hash_next = env->index[bucket];
        env->index[bucket] = binding;
    }
    return true;
}

typedef enum { GC_VALUE, GC_ENV, GC_ENTITY } gc_kind;
typedef union gc_node gc_node;
union gc_node {
    struct {
        gc_node *previous, *next, *work;
        gc_kind kind;
        int trial;
        bool marked;
    } info;
    max_align_t alignment;
};

static gc_node *gc_objects;
static unsigned gc_paused;
static bool gc_pending;
static bool gc_collecting;
static bool transaction_active;
static uint64_t (*gc_profile_clock)(void);
static lisp_gc_profile gc_profile;
static size_t gc_live_count;
static size_t gc_cycle_baseline;
#define GC_MIN_LIVE_GROWTH 4096

static void gc_collect(void);
static void env_destroy(lisp_env *env);

static void *gc_allocate(size_t size, gc_kind kind) {
    gc_node *node = malloc(sizeof(*node) + size);
    if (!node) {
        lisp_transaction_error("Out of memory allocating REAL object");
        return NULL;
    }
    node->info.previous = NULL;
    node->info.next = gc_objects;
    node->info.kind = kind;
    if (gc_objects) gc_objects->info.previous = node;
    gc_objects = node;
    gc_live_count++;
    if (gc_profile_clock) gc_profile.allocated++;
    return node + 1;
}

static void gc_free(void *object) {
    gc_node *node = (gc_node *)object - 1;
    if (node->info.previous) node->info.previous->info.next = node->info.next;
    else gc_objects = node->info.next;
    if (node->info.next) node->info.next->info.previous = node->info.previous;
    gc_live_count--;
    if (gc_profile_clock) gc_profile.freed++;
    free(node);
}

void lisp_gc_pause(void) {
    gc_paused++;
}

void lisp_gc_resume(void) {
    if (--gc_paused != 0 || !gc_pending || transaction_active || gc_collecting)
        return;
    /* Cycle collection is expensive; only scan after live objects grow enough
     * that unreachable cycles could account for meaningful heap growth. */
    if (gc_cycle_baseline > 0 &&
        gc_cycle_baseline - gc_cycle_baseline / 4 > gc_live_count)
        gc_cycle_baseline = gc_live_count;
    size_t growth = gc_cycle_baseline / 8;
    if (growth < GC_MIN_LIVE_GROWTH) growth = GC_MIN_LIVE_GROWTH;
    if (gc_live_count >= gc_cycle_baseline + growth)
        gc_collect();
}

static lisp_scope *scope_from_env(lisp_env *env);

static void scope_release(lisp_scope *scope) {
    if (!scope) return;
    if (--scope->ref_count == 0) env_destroy(scope->env);
    else gc_pending = true;
}

lisp_env *lisp_function_closure(lisp_value *function) {
    return function && function->type == LISP_FUNCTION && function->data.function.closure
               ? function->data.function.closure->env : NULL;
}

lisp_value *lisp_nil(void) {
    if (!nil_singleton) {
        nil_singleton = malloc(sizeof(lisp_value));
        nil_singleton->type = LISP_NIL;
        nil_singleton->ref_count = 1;
        nil_singleton->line = 0;
        nil_singleton->column = 0;
    }
    return nil_singleton;
}

lisp_value *lisp_bool(bool value) {
    lisp_value *v = gc_allocate(sizeof(lisp_value), GC_VALUE);
    v->type = LISP_BOOL;
    v->ref_count = 1;
    v->line = 0;
    v->column = 0;
    v->data.boolean = value;
    return v;
}

lisp_value *lisp_number(double value) {
    lisp_value *v = gc_allocate(sizeof(lisp_value), GC_VALUE);
    v->type = LISP_NUMBER;
    v->ref_count = 1;
    v->line = 0;
    v->column = 0;
    v->data.number = value;
    return v;
}

lisp_value *lisp_string(const char *value) {
    lisp_value *v = gc_allocate(sizeof(lisp_value), GC_VALUE);
    v->type = LISP_STRING;
    v->ref_count = 1;
    v->line = 0;
    v->column = 0;
    v->data.string = malloc(strlen(value) + 1);
    strcpy(v->data.string, value);
    return v;
}

lisp_value *lisp_symbol(const char *value) {
    lisp_value *v = gc_allocate(sizeof(lisp_value), GC_VALUE);
    v->type = LISP_SYMBOL;
    v->ref_count = 1;
    v->line = 0;
    v->column = 0;
    v->data.symbol = malloc(strlen(value) + 1);
    strcpy(v->data.symbol, value);
    return v;
}

lisp_value *lisp_cons(lisp_value *car, lisp_value *cdr) {
    lisp_value *v = gc_allocate(sizeof(lisp_value), GC_VALUE);
    v->type = LISP_CONS;
    v->ref_count = 1;
    v->line = 0;
    v->column = 0;
    v->data.cons.car = lisp_retain(car);
    v->data.cons.cdr = lisp_retain(cdr);
    return v;
}

lisp_value *lisp_function(lisp_value *params, lisp_value *body, lisp_env *closure) {
    lisp_value *v = gc_allocate(sizeof(lisp_value), GC_VALUE);
    v->type = LISP_FUNCTION;
    v->ref_count = 1;
    v->line = 0;
    v->column = 0;
    v->data.function.params = lisp_retain(params);
    v->data.function.body = lisp_retain(body);
    v->data.function.closure = scope_from_env(closure);
    v->data.function.is_macro = false;
    return v;
}

lisp_value *lisp_macro(lisp_value *params, lisp_value *body, lisp_env *closure) {
    lisp_value *v = lisp_function(params, body, closure);
    v->data.function.is_macro = true;
    return v;
}

bool lisp_is_macro(const lisp_value *value) {
    return value && value->type == LISP_FUNCTION && value->data.function.is_macro;
}

lisp_value *lisp_builtin(lisp_value *(*fn)(lisp_env *env, lisp_value *args), const char *name) {
    lisp_value *v = gc_allocate(sizeof(lisp_value), GC_VALUE);
    if (!v) return NULL;
    v->type = LISP_BUILTIN;
    v->ref_count = 1;
    v->line = 0;
    v->column = 0;
    v->data.builtin.fn = fn;
    v->data.builtin.name = name;
    return v;
}

void lisp_set_location(lisp_value *value, int line, int column) {
    if (value && value->type != LISP_NIL) {
        value->line = line;
        value->column = column;
    }
}

lisp_value *lisp_retain(lisp_value *value) {
    if (value && value->type != LISP_NIL) {
        value->ref_count++;
    }
    return value;
}

static bool rvm_closure_value_p(const lisp_value *value) {
    if (!value || value->type != LISP_CONS) return false;
    const lisp_value *marker = value->data.cons.car;
    if (!marker || marker->type != LISP_SYMBOL ||
        strcmp(marker->data.symbol, "rvm-closure") != 0)
        return false;
    const lisp_value *rest = value->data.cons.cdr;
    return rest && rest->type == LISP_CONS && rest->data.cons.car &&
           rest->data.cons.car->type == LISP_NUMBER;
}

bool lisp_is_callable(const lisp_value *value) {
    return value && (value->type == LISP_FUNCTION || value->type == LISP_BUILTIN ||
                     rvm_closure_value_p(value));
}

void lisp_release(lisp_value **value) {
    if (!value || !*value) return;
    
    lisp_value *v = *value;
    if (v->type == LISP_NIL) return;
    lisp_gc_pause();
    *value = NULL;
    
    v->ref_count--;
    if (v->ref_count > 0) {
        if (v->type == LISP_CONS || v->type == LISP_FUNCTION || v->type == LISP_ENTITY)
            gc_pending = true;
        lisp_gc_resume();
        return;
    }
    
    switch (v->type) {
        case LISP_STRING:
            free(v->data.string);
            break;
        case LISP_SYMBOL:
            free(v->data.symbol);
            break;
        case LISP_CONS:
            lisp_release(&v->data.cons.car);
            lisp_release(&v->data.cons.cdr);
            break;
        case LISP_FUNCTION:
            lisp_release(&v->data.function.params);
            lisp_release(&v->data.function.body);
            scope_release(v->data.function.closure);
            break;
        case LISP_ENTITY:
            lisp_entity_release(&v->data.entity);
            break;
        default:
            break;
    }
    gc_free(v);
    lisp_gc_resume();
}

lisp_entity *lisp_entity_create(const char *name) {
    lisp_entity *e = gc_allocate(sizeof(lisp_entity), GC_ENTITY);
    e->name = malloc(strlen(name) + 1);
    strcpy(e->name, name);
    e->bindings = lisp_env_create(NULL);
    e->ref_count = 1;
    return e;
}

lisp_entity *lisp_entity_from_env(lisp_env *env) {
    lisp_entity *e = gc_allocate(sizeof(lisp_entity), GC_ENTITY);
    e->name = malloc(strlen("__environment") + 1);
    strcpy(e->name, "__environment");
    e->bindings = lisp_env_create(env);
    e->ref_count = 1;
    return e;
}

lisp_entity *lisp_entity_retain(lisp_entity *entity) {
    if (entity) entity->ref_count++;
    return entity;
}

void lisp_entity_release(lisp_entity **entity) {
    if (!entity || !*entity) return;
    lisp_gc_pause();
    
    (*entity)->ref_count--;
    if ((*entity)->ref_count > 0) {
        gc_pending = true;
        *entity = NULL;
        lisp_gc_resume();
        return;
    }
    
    free((*entity)->name);
    lisp_env_release(&(*entity)->bindings);
    gc_free(*entity);
    *entity = NULL;
    lisp_gc_resume();
}

void lisp_entity_set(lisp_entity *entity, const char *key, lisp_value *value) {
    if (entity && entity->bindings) {
        lisp_env_define(entity->bindings, key, value);
    }
}

lisp_value *lisp_entity_get(lisp_entity *entity, const char *key) {
    if (entity && entity->bindings) {
        return lisp_env_lookup(entity->bindings, key);
    }
    return lisp_nil();
}

lisp_value *lisp_entity_value(lisp_entity *entity) {
    lisp_value *v = gc_allocate(sizeof(lisp_value), GC_VALUE);
    v->type = LISP_ENTITY;
    v->ref_count = 1;
    v->line = 0;
    v->column = 0;
    v->data.entity = lisp_entity_retain(entity);
    return v;
}

static lisp_scope *scope_from_env(lisp_env *env) {
    if (!env) return NULL;
    env->scope->ref_count++;
    return env->scope;
}

typedef struct transaction_entry {
    lisp_env *env;
    char *symbol;
    lisp_value *old_value;
    bool existed;
    struct transaction_entry *next;
} transaction_entry;

static bool transaction_error;
static bool evaluation_error;
static bool error_suppressed;
static lisp_error_info last_error;
static bool condition_pending;
static lisp_value *condition_tag_value;
static lisp_value *condition_thrown_value;
static char context_kind[32] = "runtime";
static char context_file[256] = "";
static int context_line = 0;
static int context_column = 0;
static transaction_entry *transaction_entries;

bool lisp_transaction_begin(void) {
    if (transaction_active) {
        fprintf(stderr, "[RELOAD] Nested reload transactions are not supported\n");
        return false;
    }
    transaction_active = true;
    transaction_error = false;
    evaluation_error = false;
    transaction_entries = NULL;
    return true;
}

bool lisp_transaction_failed(void) {
    return transaction_active && transaction_error;
}

static void record_error(const char *kind, const char *message,
                         const char *file, int line, int column) {
    snprintf(last_error.message, sizeof(last_error.message), "%s",
             message ? message : "REAL error");
    snprintf(last_error.kind, sizeof(last_error.kind), "%s",
             kind && *kind ? kind : "runtime");
    snprintf(last_error.file, sizeof(last_error.file), "%s",
             file ? file : "");
    last_error.line = line;
    last_error.column = column;
}

static void report_error(const char *kind, const char *message,
                         const char *file, int line, int column) {
    record_error(kind, message, file, line, column);
    evaluation_error = true;
    if (transaction_active && !error_suppressed) transaction_error = true;
    if (!error_suppressed) {
        const char *tag = transaction_active ? "RELOAD" : "LISP";
        if (file && *file && line > 0)
            fprintf(stderr, "[%s] %s:%d:%d: %s\n", tag, file, line, column,
                    last_error.message);
        else if (line > 0)
            fprintf(stderr, "[%s] line %d, column %d: %s\n", tag, line, column,
                    last_error.message);
        else
            fprintf(stderr, "[%s] %s\n", tag, last_error.message);
    }
}

void lisp_transaction_error(const char *message) {
    report_error(context_kind, message, context_file, context_line, context_column);
}

void lisp_transaction_error_at(const char *kind, const char *message,
                                const char *file, int line, int column) {
    report_error(kind, message, file, line, column);
}

void lisp_error_set_context(const char *kind, const char *file, int line, int column) {
    snprintf(context_kind, sizeof(context_kind), "%s",
             kind && *kind ? kind : "runtime");
    snprintf(context_file, sizeof(context_file), "%s", file ? file : "");
    context_line = line;
    context_column = column;
}

void lisp_source_line_column(const char *text, size_t offset, int *line, int *column) {
    int l = 1, c = 1;
    if (text) {
        size_t length = strlen(text);
        size_t limit = offset < length ? offset : length;
        for (size_t i = 0; i < limit; i++) {
            if (text[i] == '\n') {
                l++;
                c = 1;
            } else {
                c++;
            }
        }
    }
    if (line) *line = l;
    if (column) *column = c;
}

void lisp_error_set_position(int line, int column) {
    if (line > 0) {
        context_line = line;
        context_column = column;
    }
}

void lisp_error_clear_context(void) {
    snprintf(context_kind, sizeof(context_kind), "runtime");
    context_file[0] = '\0';
    context_line = 0;
    context_column = 0;
}

void lisp_error_get_info(lisp_error_info *info) {
    if (info) *info = last_error;
}

bool lisp_condition_active(void) {
    return condition_pending;
}

void lisp_condition_raise(lisp_value *tag, lisp_value *value) {
    if (condition_tag_value) lisp_release(&condition_tag_value);
    if (condition_thrown_value) lisp_release(&condition_thrown_value);
    condition_tag_value = lisp_retain(tag);
    condition_thrown_value = lisp_retain(value);
    condition_pending = true;
    evaluation_error = true;
    record_error("condition", "Uncaught thrown condition",
                 context_file, context_line, context_column);
}

lisp_value *lisp_condition_tag(void) {
    return condition_tag_value ? condition_tag_value : lisp_nil();
}

lisp_value *lisp_condition_value(void) {
    return condition_thrown_value ? condition_thrown_value : lisp_nil();
}

void lisp_condition_clear(void) {
    condition_pending = false;
    if (condition_tag_value) lisp_release(&condition_tag_value);
    if (condition_thrown_value) lisp_release(&condition_thrown_value);
    condition_tag_value = NULL;
    condition_thrown_value = NULL;
    evaluation_error = false;
    memset(&last_error, 0, sizeof(last_error));
    snprintf(last_error.kind, sizeof(last_error.kind), "runtime");
}

bool lisp_error_occurred(void) {
    return evaluation_error;
}

void lisp_clear_error(void) {
    if (condition_pending) lisp_condition_clear();
    evaluation_error = false;
    memset(&last_error, 0, sizeof(last_error));
    snprintf(last_error.kind, sizeof(last_error.kind), "runtime");
}

bool lisp_eval_safe(lisp_env *env, lisp_value *expr, lisp_value **result,
                    lisp_error_info *info) {
    bool saved_evaluation = evaluation_error;
    bool saved_transaction = transaction_error;
    bool saved_suppressed = error_suppressed;
    lisp_error_info saved_error = last_error;
    bool blocked = lisp_transaction_failed();
    evaluation_error = false;
    error_suppressed = true;
    memset(&last_error, 0, sizeof(last_error));
    snprintf(last_error.kind, sizeof(last_error.kind), "runtime");
    lisp_value *value = blocked ? lisp_nil() : lisp_eval(env, expr);
    bool ok = !blocked && !evaluation_error;
    if (ok) {
        if (result) *result = value;
        else lisp_release(&value);
    } else {
        if (last_error.message[0] == '\0')
            snprintf(last_error.message, sizeof(last_error.message), "%s",
                     blocked ? "Evaluation blocked by failed reload transaction"
                             : "REAL error");
        if (info) *info = last_error;
        lisp_release(&value);
        if (result) *result = lisp_nil();
    }
    if (condition_pending) lisp_condition_clear();
    evaluation_error = saved_evaluation;
    transaction_error = saved_transaction;
    error_suppressed = saved_suppressed;
    last_error = saved_error;
    return ok;
}

static void transaction_forget_env(lisp_env *env) {
    transaction_entry **entry = &transaction_entries;
    while (*entry) {
        if ((*entry)->env == env) {
            transaction_entry *removed = *entry;
            *entry = removed->next;
            lisp_release(&removed->old_value);
            free(removed->symbol);
            free(removed);
        } else {
            entry = &(*entry)->next;
        }
    }
}

static bool transaction_record(lisp_env *env, const char *symbol, lisp_binding *binding) {
    if (!transaction_active) return true;
    if (transaction_error) return false;
    transaction_entry *entry = malloc(sizeof(*entry));
    if (!entry) {
        lisp_transaction_error("Out of memory recording a binding");
        return false;
    }
    entry->symbol = malloc(strlen(symbol) + 1);
    if (!entry->symbol) {
        free(entry);
        lisp_transaction_error("Out of memory recording a binding");
        return false;
    }
    strcpy(entry->symbol, symbol);
    entry->env = env;
    entry->existed = binding != NULL;
    entry->old_value = binding ? lisp_retain(binding->value) : NULL;
    entry->next = transaction_entries;
    transaction_entries = entry;
    return true;
}

void lisp_transaction_finish(bool commit) {
    if (!transaction_active) return;
    lisp_gc_pause();
    commit = commit && !transaction_error;
    transaction_active = false;
    while (transaction_entries) {
        transaction_entry *entry = transaction_entries;
        transaction_entries = entry->next;
        if (!commit) {
            if (entry->existed) {
                lisp_env_define(entry->env, entry->symbol, entry->old_value);
            } else {
                lisp_binding **binding = &entry->env->bindings;
                while (*binding && strcmp((*binding)->symbol, entry->symbol) != 0)
                    binding = &(*binding)->next;
                if (*binding) {
                    lisp_binding *removed = *binding;
                    *binding = removed->next;
                    if (entry->env->index) {
                        lisp_binding **indexed = &entry->env->index[binding_hash(removed->symbol)];
                        while (*indexed != removed) indexed = &(*indexed)->hash_next;
                        *indexed = removed->hash_next;
                    }
                    entry->env->binding_count--;
                    free(removed->symbol);
                    lisp_release(&removed->value);
                    free(removed);
                }
            }
        }
        lisp_release(&entry->old_value);
        free(entry->symbol);
        free(entry);
    }
    lisp_gc_resume();
}

lisp_env *lisp_env_create(lisp_env *parent) {
    lisp_env *env = gc_allocate(sizeof(lisp_env), GC_ENV);
    if (!env) {
        lisp_transaction_error("Could not allocate environment");
        return NULL;
    }
    env->bindings = NULL;
    env->index = NULL;
    env->binding_count = 0;
    env->host_data = parent ? parent->host_data : NULL;
    env->parent = scope_from_env(parent);
    env->scope = malloc(sizeof(*env->scope));
    if (!env->scope) {
        scope_release(env->parent);
        gc_free(env);
        lisp_transaction_error("Could not allocate environment lifetime");
        return NULL;
    }
    env->scope->env = env;
    env->scope->ref_count = 1;
    return env;
}

void lisp_env_set_host_data(lisp_env *env, void *data) {
    if (env) env->host_data = data;
}

void *lisp_env_host_data(lisp_env *env) {
    return env ? env->host_data : NULL;
}

void lisp_env_release(lisp_env **env) {
    if (!env || !*env) return;
    lisp_gc_pause();
    lisp_scope *scope = (*env)->scope;
    *env = NULL;
    scope_release(scope);
    lisp_gc_resume();
}

static void env_destroy(lisp_env *env) {
    transaction_forget_env(env);
    lisp_binding *b = env->bindings;
    while (b) {
        lisp_binding *next = b->next;
        free(b->symbol);
        lisp_release(&b->value);
        free(b);
        b = next;
    }
    free(env->index);
    scope_release(env->parent);
    free(env->scope);
    gc_free(env);
}

bool lisp_env_set(lisp_env *env, const char *symbol, lisp_value *value) {
    lisp_env *target = env;
    lisp_binding *binding = NULL;
    while (target) {
        binding = env_find_local(target, symbol);
        if (binding) break;
        if (!target->parent) {
            target = NULL;
            break;
        }
        if (!target->parent->env) {
            lisp_transaction_error("Parent environment has expired");
            return false;
        }
        target = target->parent->env;
    }
    if (!binding || !target) {
        lisp_transaction_error("set! cannot assign to an unbound symbol");
        return false;
    }
    bool ok = false;
    lisp_gc_pause();
    if (transaction_record(target, symbol, binding)) {
        lisp_retain(value);
        lisp_release(&binding->value);
        binding->value = value;
        ok = true;
    }
    lisp_gc_resume();
    return ok;
}

static bool env_name_present(const char *symbol, lisp_value *names) {
    for (lisp_value *curr = names; curr->type == LISP_CONS; curr = curr->data.cons.cdr) {
        lisp_value *name = curr->data.cons.car;
        if (name->type == LISP_SYMBOL && strcmp(name->data.symbol, symbol) == 0)
            return true;
    }
    return false;
}

lisp_value *lisp_env_names(lisp_env *env, bool local_only) {
    lisp_value *names = lisp_nil();
    lisp_env *current = env;
    while (current) {
        for (lisp_binding *b = current->bindings; b; b = b->next) {
            if (b->symbol[0] == '_' && b->symbol[1] == '_') continue;
            if (!env_name_present(b->symbol, names)) {
                lisp_value *symbol = lisp_symbol(b->symbol);
                lisp_value *cell = lisp_cons(symbol, names);
                lisp_release(&symbol);
                lisp_release(&names);
                names = cell;
            }
        }
        if (local_only || !current->parent) break;
        if (!current->parent->env) {
            lisp_transaction_error("Parent environment has expired");
            break;
        }
        current = current->parent->env;
    }
    return names;
}

void lisp_env_define(lisp_env *env, const char *symbol, lisp_value *value) {
    if (!env) return;
    lisp_gc_pause();
    
    lisp_binding *b = env_find_local(env, symbol);
    if (b) {
        if (!transaction_record(env, symbol, b)) goto done;
        lisp_retain(value);
        lisp_release(&b->value);
        b->value = value;
        goto done;
    }
    
    if (!transaction_record(env, symbol, NULL)) goto done;
    b = malloc(sizeof(lisp_binding));
    if (!b) {
        fprintf(stderr, "[LISP] Could not allocate binding\n");
        lisp_transaction_error("Could not allocate binding");
        goto done;
    }
    b->symbol = malloc(strlen(symbol) + 1);
    if (!b->symbol) {
        free(b);
        fprintf(stderr, "[LISP] Could not allocate binding name\n");
        lisp_transaction_error("Could not allocate binding name");
        goto done;
    }
    strcpy(b->symbol, symbol);
    b->value = lisp_retain(value);
    b->next = env->bindings;
    b->hash_next = NULL;
    env->bindings = b;
    env->binding_count++;
    if (env->index) {
        size_t bucket = binding_hash(symbol);
        b->hash_next = env->index[bucket];
        env->index[bucket] = b;
    } else if (env->binding_count >= ENV_INDEX_THRESHOLD) {
        env_build_index(env);
    }
done:
    lisp_gc_resume();
}

typedef enum { GC_COUNT, GC_MARK, GC_DISCONNECT } gc_pass;

static void gc_edge(void *object, gc_pass pass, gc_node **work) {
    if (!object || object == nil_singleton) return;
    gc_node *node = (gc_node *)object - 1;
    if (pass == GC_COUNT) node->info.trial--;
    else if (pass == GC_MARK && !node->info.marked) {
        node->info.marked = true;
        node->info.work = *work;
        *work = node;
    } else if (pass == GC_DISCONNECT && node->info.marked) {
        if (node->info.kind == GC_VALUE) ((lisp_value *)object)->ref_count--;
        else if (node->info.kind == GC_ENV) ((lisp_env *)object)->scope->ref_count--;
        else ((lisp_entity *)object)->ref_count--;
    }
}

static void gc_edges(gc_node *node, gc_pass pass, gc_node **work) {
    if (node->info.kind == GC_VALUE) {
        lisp_value *value = (lisp_value *)(node + 1);
        if (value->type == LISP_CONS) {
            gc_edge(value->data.cons.car, pass, work);
            gc_edge(value->data.cons.cdr, pass, work);
        } else if (value->type == LISP_FUNCTION) {
            gc_edge(value->data.function.params, pass, work);
            gc_edge(value->data.function.body, pass, work);
            if (value->data.function.closure)
                gc_edge(value->data.function.closure->env, pass, work);
        } else if (value->type == LISP_ENTITY) {
            gc_edge(value->data.entity, pass, work);
        }
    } else if (node->info.kind == GC_ENV) {
        lisp_env *env = (lisp_env *)(node + 1);
        if (env->parent) gc_edge(env->parent->env, pass, work);
        for (lisp_binding *b = env->bindings; b; b = b->next)
            gc_edge(b->value, pass, work);
    } else {
        lisp_entity *entity = (lisp_entity *)(node + 1);
        gc_edge(entity->bindings, pass, work);
    }
}

static void gc_collect(void) {
    /* Trial counts remove graph-internal edges; remaining references are host roots. */
    uint64_t started = gc_profile_clock ? gc_profile_clock() : 0;
    uint64_t scanned = gc_live_count, reclaimed = 0;
    bool failed = false;
    gc_collecting = true;
    gc_pending = false;
    gc_node *work = NULL;
    for (gc_node *node = gc_objects; node; node = node->info.next) {
        node->info.marked = false;
        if (node->info.kind == GC_VALUE)
            node->info.trial = ((lisp_value *)(node + 1))->ref_count;
        else if (node->info.kind == GC_ENV)
            node->info.trial = ((lisp_env *)(node + 1))->scope->ref_count;
        else node->info.trial = ((lisp_entity *)(node + 1))->ref_count;
    }
    for (gc_node *node = gc_objects; node; node = node->info.next)
        gc_edges(node, GC_COUNT, &work);
    for (gc_node *node = gc_objects; node; node = node->info.next) {
        if (node->info.trial < 0) {
            lisp_transaction_error("Invalid REAL object ownership during cycle collection");
            gc_collecting = false;
            failed = true;
            goto profile_done;
        }
        if (node->info.trial > 0) gc_edge(node + 1, GC_MARK, &work);
    }
    while (work) {
        gc_node *node = work;
        work = node->info.work;
        gc_edges(node, GC_MARK, &work);
    }
    /* Dead cycles are freed together; only edges to surviving objects need decrementing. */
    for (gc_node *node = gc_objects; node; node = node->info.next)
        if (!node->info.marked) gc_edges(node, GC_DISCONNECT, &work);
    gc_node *node = gc_objects;
    while (node) {
        gc_node *next = node->info.next;
        if (!node->info.marked) {
            if (gc_profile_clock) reclaimed++;
            if (node->info.kind == GC_VALUE) {
                lisp_value *value = (lisp_value *)(node + 1);
                if (value->type == LISP_STRING) free(value->data.string);
                else if (value->type == LISP_SYMBOL) free(value->data.symbol);
            } else if (node->info.kind == GC_ENV) {
                lisp_env *env = (lisp_env *)(node + 1);
                lisp_binding *binding = env->bindings;
                while (binding) {
                    lisp_binding *next_binding = binding->next;
                    free(binding->symbol);
                    free(binding);
                    binding = next_binding;
                }
                free(env->index);
                free(env->scope);
            } else {
                lisp_entity *entity = (lisp_entity *)(node + 1);
                free(entity->name);
            }
            gc_free(node + 1);
        }
        node = next;
    }
    gc_collecting = false;
    gc_cycle_baseline = gc_live_count;
profile_done:
    if (gc_profile_clock) {
        uint64_t ended = gc_profile_clock();
        uint64_t elapsed = started && ended >= started ? ended - started : 0;
        gc_profile.collections++;
        if (failed) gc_profile.failed++;
        else if (!reclaimed) gc_profile.empty++;
        gc_profile.scanned += scanned;
        gc_profile.reclaimed += reclaimed;
        gc_profile.elapsed_ns += elapsed;
        if (elapsed > gc_profile.max_ns) gc_profile.max_ns = elapsed;
        if (elapsed < UINT64_C(1000000)) gc_profile.under_1ms++;
        else if (elapsed < UINT64_C(5000000)) gc_profile.under_5ms++;
        else if (elapsed < UINT64_C(20000000)) gc_profile.under_20ms++;
        else gc_profile.at_least_20ms++;
    }
}

void lisp_gc_profile_enable(uint64_t (*clock_ns)(void)) {
    gc_profile_clock = clock_ns;
    memset(&gc_profile, 0, sizeof(gc_profile));
}

lisp_gc_profile lisp_gc_profile_take(void) {
    lisp_gc_profile result = gc_profile;
    memset(&gc_profile, 0, sizeof(gc_profile));
    return result;
}

lisp_gc_profile lisp_gc_profile_current(void) {
    return gc_profile;
}

uint64_t lisp_gc_profile_elapsed_ns(void) {
    return gc_profile.elapsed_ns;
}

lisp_gc_census lisp_gc_census_snapshot(void) {
    lisp_gc_census result = {0};
    for (gc_node *node = gc_objects; node; node = node->info.next) {
        result.total++;
        if (node->info.kind == GC_VALUE) {
            lisp_value *value = (lisp_value *)(node + 1);
            if ((unsigned)value->type <= LISP_ENTITY)
                result.values[value->type]++;
            else result.other_values++;
        } else if (node->info.kind == GC_ENV) result.environments++;
        else result.entities++;
    }
    return result;
}

void lisp_gc_collect_now(void) {
    if (gc_collecting || gc_paused || transaction_active) return;
    gc_pending = true;
    gc_collect();
}

size_t lisp_gc_live_objects(void) {
    return gc_live_count;
}

bool lisp_env_contains(lisp_env *env, const char *symbol, bool local_only) {
    for (lisp_env *scope = env; scope;) {
        if (env_find_local(scope, symbol)) return true;
        if (local_only || !scope->parent) break;
        if (!scope->parent->env) {
            lisp_transaction_error("Parent environment has expired");
            return false;
        }
        scope = scope->parent->env;
    }
    return false;
}

lisp_value *lisp_env_lookup(lisp_env *env, const char *symbol) {
    if (!env) return lisp_nil();
    
    lisp_binding *b = env_find_local(env, symbol);
    if (b) return b->value;
    
    if (env->parent) {
        if (!env->parent->env) {
            lisp_transaction_error("Parent environment has expired");
            return lisp_nil();
        }
        return lisp_env_lookup(env->parent->env, symbol);
    }
    
    return lisp_nil();
}

static bool write_part(char *buffer, size_t *pos, size_t size, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int written = vsnprintf(buffer + *pos, size - *pos, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= size - *pos) return false;
    *pos += (size_t)written;
    return true;
}

static bool lisp_write_impl(lisp_value *value, char *buffer, size_t *pos, size_t size) {
    if (!value || value->type == LISP_NIL) {
        return write_part(buffer, pos, size, "nil");
    }
    switch (value->type) {
        case LISP_BOOL:
            return write_part(buffer, pos, size, "%s", value->data.boolean ? "#t" : "#f");
        case LISP_NUMBER:
            return write_part(buffer, pos, size, "%.17g", value->data.number);
        case LISP_STRING:
            return write_part(buffer, pos, size, "\"%s\"", value->data.string);
        case LISP_SYMBOL:
            return write_part(buffer, pos, size, "%s", value->data.symbol);
        case LISP_CONS: {
            if (!write_part(buffer, pos, size, "(")) return false;
            lisp_value *curr = value;
            while (curr->type == LISP_CONS) {
                if (!lisp_write_impl(curr->data.cons.car, buffer, pos, size)) return false;
                curr = curr->data.cons.cdr;
                if (curr->type == LISP_CONS &&
                    !write_part(buffer, pos, size, " ")) return false;
            }
            if (curr->type != LISP_NIL) {
                if (!write_part(buffer, pos, size, " . ") ||
                    !lisp_write_impl(curr, buffer, pos, size)) return false;
            }
            return write_part(buffer, pos, size, ")");
        }
        case LISP_FUNCTION:
            return write_part(buffer, pos, size,
                              value->data.function.is_macro ? "#<macro>" : "#<function>");
        case LISP_BUILTIN:
            return write_part(buffer, pos, size, "#<builtin:%s>", value->data.builtin.name);
        case LISP_ENTITY:
            return write_part(buffer, pos, size, "#<entity:%s>", value->data.entity->name);
        default:
            return write_part(buffer, pos, size, "?");
    }
}

char *lisp_write(lisp_value *value) {
    static char buffer[16384];
    size_t pos = 0;
    if (!lisp_write_impl(value, buffer, &pos, sizeof(buffer))) {
        lisp_transaction_error("REAL output exceeds the display buffer");
        strcpy(buffer, "#<output-error>");
    }
    return buffer;
}

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} write_buffer;

static bool wb_reserve(write_buffer *w, size_t extra) {
    if (w->len + extra + 1 <= w->cap) return true;
    size_t cap = w->cap ? w->cap * 2 : 64;
    while (cap < w->len + extra + 1) cap *= 2;
    char *next = realloc(w->buf, cap);
    if (!next) return false;
    w->buf = next;
    w->cap = cap;
    return true;
}

static bool wb_append(write_buffer *w, const char *text, size_t len) {
    if (!wb_reserve(w, len)) return false;
    memcpy(w->buf + w->len, text, len);
    w->len += len;
    w->buf[w->len] = '\0';
    return true;
}

static bool wb_append_str(write_buffer *w, const char *text) {
    return wb_append(w, text, strlen(text));
}

static bool write_data_string(write_buffer *w, const char *text) {
    if (!wb_append_str(w, "\"")) return false;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == '"') {
            if (!wb_append_str(w, "\\\"")) return false;
        } else if (*p == '\\') {
            if (!wb_append_str(w, "\\\\")) return false;
        } else if (*p == '\n') {
            if (!wb_append_str(w, "\\n")) return false;
        } else if (*p == '\t') {
            if (!wb_append_str(w, "\\t")) return false;
        } else if (*p == '\r') {
            if (!wb_append_str(w, "\\r")) return false;
        } else {
            if (!wb_append(w, (const char *)p, 1)) return false;
        }
    }
    return wb_append_str(w, "\"");
}

static bool write_data_impl(write_buffer *w, lisp_value *value) {
    if (!value || value->type == LISP_NIL) return wb_append_str(w, "nil");
    switch (value->type) {
        case LISP_BOOL:
            return wb_append_str(w, value->data.boolean ? "#t" : "#f");
        case LISP_NUMBER: {
            if (!isfinite(value->data.number)) {
                lisp_transaction_error("Cannot serialize a non-finite number");
                return false;
            }
            char num[64];
            snprintf(num, sizeof(num), "%.17g", value->data.number);
            return wb_append_str(w, num);
        }
        case LISP_STRING:
            return write_data_string(w, value->data.string);
        case LISP_SYMBOL:
            return wb_append_str(w, value->data.symbol);
        case LISP_CONS: {
            if (!wb_append_str(w, "(")) return false;
            lisp_value *curr = value;
            while (curr->type == LISP_CONS) {
                if (!write_data_impl(w, curr->data.cons.car)) return false;
                curr = curr->data.cons.cdr;
                if (curr->type == LISP_CONS && !wb_append_str(w, " ")) return false;
            }
            if (curr->type != LISP_NIL) {
                if (!wb_append_str(w, " . ") || !write_data_impl(w, curr)) return false;
            }
            return wb_append_str(w, ")");
        }
        default:
            lisp_transaction_error("Cannot serialize a non-data value");
            return false;
    }
}

char *lisp_write_data(lisp_value *value) {
    write_buffer w = {0};
    if (!write_data_impl(&w, value)) {
        free(w.buf);
        if (!lisp_error_occurred())
            lisp_transaction_error("Could not serialize REAL data");
        return NULL;
    }
    return w.buf;
}
