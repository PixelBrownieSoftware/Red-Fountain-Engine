#ifndef LISP_H
#define LISP_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct lisp_value lisp_value;
typedef struct lisp_env lisp_env;
typedef struct lisp_entity lisp_entity;
typedef struct lisp_scope lisp_scope;

typedef enum {
    LISP_NIL,
    LISP_BOOL,
    LISP_NUMBER,
    LISP_STRING,
    LISP_SYMBOL,
    LISP_CONS,
    LISP_FUNCTION,
    LISP_BUILTIN,
    LISP_ENTITY,
} lisp_type;

struct lisp_value {
    lisp_type type;
    int ref_count;
    int line;
    int column;
    size_t string_length;
    
    union {
        bool boolean;
        double number;
        char *string;
        char *symbol;
        
        struct {
            lisp_value *car;
            lisp_value *cdr;
        } cons;
        
        struct {
            lisp_value *params;
            lisp_value *body;
            lisp_scope *closure;
            bool is_macro;
        } function;
        
        struct {
            lisp_value *(*fn)(lisp_env *env, lisp_value *args);
            const char *name;
        } builtin;
        
        lisp_entity *entity;
    } data;
};

struct lisp_entity {
    char *name;
    lisp_env *bindings;
    int ref_count;
};

typedef struct {
    char *text;
    size_t pos;
    size_t len;
    bool error;
} lisp_lexer;

typedef struct {
    lisp_value **tokens;
    size_t pos;
    size_t count;
} lisp_parser;

lisp_value *lisp_nil(void);
lisp_value *lisp_bool(bool value);
lisp_value *lisp_number(double value);
lisp_value *lisp_string(const char *value);
lisp_value *lisp_symbol(const char *value);
lisp_value *lisp_cons(lisp_value *car, lisp_value *cdr);
lisp_value *lisp_function(lisp_value *params, lisp_value *body, lisp_env *closure);
lisp_value *lisp_macro(lisp_value *params, lisp_value *body, lisp_env *closure);
bool lisp_is_macro(const lisp_value *value);
lisp_value *lisp_builtin(lisp_value *(*fn)(lisp_env *env, lisp_value *args), const char *name);
lisp_env *lisp_function_closure(lisp_value *function);
lisp_value *lisp_entity_value(lisp_entity *entity);

lisp_entity *lisp_entity_create(const char *name);
lisp_entity *lisp_entity_from_env(lisp_env *env);
lisp_entity *lisp_entity_retain(lisp_entity *entity);
void lisp_entity_release(lisp_entity **entity);
void lisp_entity_set(lisp_entity *entity, const char *key, lisp_value *value);
lisp_value *lisp_entity_get(lisp_entity *entity, const char *key);

lisp_value *lisp_retain(lisp_value *value);
void lisp_release(lisp_value **value);
void lisp_set_location(lisp_value *value, int line, int column);
bool lisp_is_callable(const lisp_value *value);

lisp_env *lisp_env_create(lisp_env *parent);
void lisp_env_release(lisp_env **env);
/* Non-owning host data, inherited by child environments. The host owns its lifetime. */
void lisp_env_set_host_data(lisp_env *env, void *data);
void *lisp_env_host_data(lisp_env *env);
void lisp_env_define(lisp_env *env, const char *symbol, lisp_value *value);
bool lisp_env_set(lisp_env *env, const char *symbol, lisp_value *value);
lisp_value *lisp_env_lookup(lisp_env *env, const char *symbol);
lisp_value *lisp_env_names(lisp_env *env, bool local_only);
bool lisp_env_contains(lisp_env *env, const char *symbol, bool local_only);
lisp_env *lisp_global_env(void);

typedef struct {
    char message[512];
    char kind[32];
    char file[256];
    int line;
    int column;
} lisp_error_info;

lisp_value *lisp_eval(lisp_env *env, lisp_value *expr);
bool lisp_eval_safe(lisp_env *env, lisp_value *expr, lisp_value **result,
                    lisp_error_info *info);
lisp_value *lisp_apply(lisp_env *env, lisp_value *fn, lisp_value *args);
/* The last top-level evaluation may return nil either normally or on error. */
bool lisp_error_occurred(void);
void lisp_clear_error(void);
void lisp_transaction_error_at(const char *kind, const char *message,
                               const char *file, int line, int column);
void lisp_error_set_context(const char *kind, const char *file, int line, int column);
void lisp_error_set_position(int line, int column);
void lisp_error_clear_context(void);
void lisp_error_get_info(lisp_error_info *info);
bool lisp_condition_active(void);
void lisp_condition_raise(lisp_value *tag, lisp_value *value);
lisp_value *lisp_condition_tag(void);
lisp_value *lisp_condition_value(void);
void lisp_condition_clear(void);
void lisp_lexer_location(lisp_lexer *lexer, int *line, int *column);
void lisp_source_line_column(const char *text, size_t offset, int *line, int *column);

/* Internal safe points used by the evaluator while C holds borrowed references. */
void lisp_gc_pause(void);
void lisp_gc_resume(void);
/* Number of tracked non-nil objects, for diagnostics and lifetime tests. */
size_t lisp_gc_live_objects(void);

typedef struct {
    uint64_t collections;
    uint64_t failed;
    uint64_t empty;
    uint64_t scanned;
    uint64_t reclaimed;
    uint64_t allocated;
    uint64_t freed;
    uint64_t elapsed_ns;
    uint64_t max_ns;
    uint64_t under_1ms, under_5ms, under_20ms, at_least_20ms;
} lisp_gc_profile;

typedef struct {
    size_t total;
    size_t values[LISP_ENTITY + 1];
    size_t environments;
    size_t entities;
    size_t other_values;
} lisp_gc_census;

/* Optional diagnostic counters. A NULL clock disables profiling. */
void lisp_gc_profile_enable(uint64_t (*clock_ns)(void));
lisp_gc_profile lisp_gc_profile_take(void);
lisp_gc_profile lisp_gc_profile_current(void);
uint64_t lisp_gc_profile_elapsed_ns(void);
lisp_gc_census lisp_gc_census_snapshot(void);

/* Reads exactly one expression; returns NULL and reports malformed input. */
lisp_value *lisp_read(const char *text);
lisp_value *lisp_read_all(const char *text);
lisp_value *lisp_read_next(lisp_lexer *lexer);

/* Runtime parser bridge: use the REAL v2 reader when loaded in env, otherwise
 * fall back to the bootstrap C lexer. Returned data carries source locations. */
bool lisp_real_reader_available(lisp_env *env);
lisp_value *lisp_parse_one_source(lisp_env *env, const char *text,
                                  const char *file);
lisp_value *lisp_parse_all_source(lisp_env *env, const char *text,
                                  const char *file, lisp_value **spans_out);
char *lisp_write(lisp_value *value);

/* Deterministic, round-trippable data serializer. Returns a heap string (free
 * with free()). Only data types (nil, bool, number, string, symbol, cons) are
 * serializable; other types report an error and return NULL. Strings are
 * escaped so lisp_read(lisp_write_data(v)) reproduces v. */
char *lisp_write_data(lisp_value *value);

/* Return a list of (start end) byte spans, one per top-level form, skipping
 * whitespace and comments. Returns NULL and reports an error on malformed
 * source. Byte offsets index the original text. */
lisp_value *lisp_source_forms(const char *text);

/* Return a list of (start end depth) spans for every form (lists and atoms,
 * including strings and quote markers), sorted by start. Depth counts
 * enclosing parentheses (top-level = 0). Returns NULL and reports an error on
 * malformed source. Byte offsets index the original text. */
lisp_value *lisp_source_spans(const char *text);

lisp_lexer *lisp_lexer_create(const char *text);
void lisp_lexer_release(lisp_lexer **lexer);
lisp_value *lisp_lexer_next_token(lisp_lexer *lexer);

/* Reload transactions journal environment and entity bindings. */
bool lisp_transaction_begin(void);
bool lisp_transaction_failed(void);
void lisp_transaction_error(const char *message);
void lisp_transaction_finish(bool commit);

#endif
