#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include "math_bindings.h"
#include "reload.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
#ifdef _WIN32
#include <direct.h>
#include <string.h>
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#define realpath(path, out) _fullpath((out), (path), PATH_MAX)
#define strdup _strdup
#endif

/*
 * MATH_BINDINGS.C
 *
 * Math builtins exposed to REAL. Pure C functions calling libm —
 * fast, correct, and trivial to implement.
 *
 * All functions take numbers and return numbers.
 */

static lisp_value *builtin_math_sin(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("sin expects exactly one number");
        return lisp_nil();
    }
    return lisp_number(sin(args->data.cons.car->data.number));
}

static lisp_value *builtin_math_cos(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("cos expects exactly one number");
        return lisp_nil();
    }
    return lisp_number(cos(args->data.cons.car->data.number));
}

static lisp_value *builtin_math_floor(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL ||
        !isfinite(args->data.cons.car->data.number)) {
        lisp_transaction_error("floor expects exactly one finite number");
        return lisp_nil();
    }
    return lisp_number(floor(args->data.cons.car->data.number));
}

static lisp_value *math_bit_binary(lisp_env *env, lisp_value *args,
                                     const char *name, int operation) {
    (void)env;
    (void)name;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL ||
        args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->data.cons.car->type != LISP_NUMBER) {
        lisp_transaction_error("bitwise operation expects two integer arguments");
        return lisp_nil();
    }
    double da = args->data.cons.car->data.number;
    double db = args->data.cons.cdr->data.cons.car->data.number;
    if (!isfinite(da) || !isfinite(db) ||
        floor(da) != da || floor(db) != db ||
        da < -9007199254740992.0 || da > 9007199254740992.0 ||
        db < -9007199254740992.0 || db > 9007199254740992.0) {
        lisp_transaction_error("bitwise operation expects integer arguments");
        return lisp_nil();
    }
    int64_t a = (int64_t)da;
    int64_t b = (int64_t)db;
    int64_t result = 0;
    if (operation == 0) result = a & b;
    else if (operation == 1) result = a | b;
    else if (operation == 2) result = a ^ b;
    else if (operation == 3) {
        if (b < 0 || b > 62) {
            lisp_transaction_error("bit-shl shift count must be 0..62");
            return lisp_nil();
        }
        result = (int64_t)((uint64_t)a << (unsigned)b);
    } else {
        if (b < 0 || b > 62) {
            lisp_transaction_error("bit-shr shift count must be 0..62");
            return lisp_nil();
        }
        uint64_t ua = (uint64_t)a;
        uint64_t shifted = a >= 0
            ? (ua >> (unsigned)b)
            : ~((uint64_t)(~ua) >> (unsigned)b);
        result = (int64_t)shifted;
    }
    return lisp_number((double)result);
}

static lisp_value *builtin_bit_and(lisp_env *env, lisp_value *args) {
    return math_bit_binary(env, args, "bit-and", 0);
}

static lisp_value *builtin_bit_or(lisp_env *env, lisp_value *args) {
    return math_bit_binary(env, args, "bit-or", 1);
}

static lisp_value *builtin_bit_xor(lisp_env *env, lisp_value *args) {
    return math_bit_binary(env, args, "bit-xor", 2);
}

static lisp_value *builtin_bit_shl(lisp_env *env, lisp_value *args) {
    return math_bit_binary(env, args, "bit-shl", 3);
}

static lisp_value *builtin_bit_shr(lisp_env *env, lisp_value *args) {
    return math_bit_binary(env, args, "bit-shr", 4);
}

static lisp_value *builtin_bit_not(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL ||
        args->data.cons.car->type != LISP_NUMBER) {
        lisp_transaction_error("bit-not expects one integer argument");
        return lisp_nil();
    }
    double value = args->data.cons.car->data.number;
    if (!isfinite(value) || floor(value) != value ||
        value < -9007199254740992.0 || value > 9007199254740992.0) {
        lisp_transaction_error("bit-not expects an integer argument");
        return lisp_nil();
    }
    return lisp_number((double)(~(int64_t)value));
}

static lisp_value *builtin_math_tan(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("tan expects exactly one number");
        return lisp_nil();
    }
    return lisp_number(tan(args->data.cons.car->data.number));
}

static lisp_value *builtin_math_atan2(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("atan2 expects (y x)");
        return lisp_nil();
    }
    lisp_value *y_val = args->data.cons.car;
    lisp_value *x_val = args->data.cons.cdr->data.cons.car;
    if (y_val->type != LISP_NUMBER || x_val->type != LISP_NUMBER) {
        lisp_transaction_error("atan2: both arguments must be numbers");
        return lisp_nil();
    }
    return lisp_number(atan2(y_val->data.number, x_val->data.number));
}

static lisp_value *builtin_math_sqrt(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("sqrt expects exactly one number");
        return lisp_nil();
    }
    double v = args->data.cons.car->data.number;
    if (v < 0) {
        lisp_transaction_error("sqrt: negative argument");
        return lisp_nil();
    }
    return lisp_number(sqrt(v));
}

static lisp_value *builtin_math_pow(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("pow expects (base exp)");
        return lisp_nil();
    }
    lisp_value *base_val = args->data.cons.car;
    lisp_value *exp_val = args->data.cons.cdr->data.cons.car;
    if (base_val->type != LISP_NUMBER || exp_val->type != LISP_NUMBER) {
        lisp_transaction_error("pow: both arguments must be numbers");
        return lisp_nil();
    }
    return lisp_number(pow(base_val->data.number, exp_val->data.number));
}

static lisp_value *builtin_write_to_string(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("write-to-string expects exactly one value");
        return lisp_nil();
    }
    char *text = lisp_write(args->data.cons.car);
    if (lisp_error_occurred()) return lisp_nil();
    return lisp_string(text);
}

static lisp_value *builtin_read_data_file(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("read-data-file expects exactly one string path");
        return lisp_nil();
    }
    lisp_value *value = lisp_read_data_file(args->data.cons.car->data.string);
    if (!value) return lisp_nil();
    return value;
}

lisp_value *lisp_load_file_into_env(lisp_env *env, const char *path) {
    if (!env) { lisp_transaction_error("load-file: no environment"); return lisp_nil(); }
    char *content = lisp_read_file(path);
    if (!content) return lisp_nil();
    lisp_lexer *lexer = lisp_lexer_create(content);
    if (!lexer) {
        free(content);
        return lisp_nil();
    }

    lisp_value *expressions = lisp_nil();
    lisp_value *tail = NULL;
    lisp_value *expression;
    while ((expression = lisp_read_next(lexer)) != NULL) {
        lisp_value *cell = lisp_cons(expression, lisp_nil());
        lisp_release(&expression);
        if (!tail) expressions = cell;
        else tail->data.cons.cdr = cell;
        tail = cell;
    }
    if (lexer->error) {
        int line = 1, column = 1;
        lisp_lexer_location(lexer, &line, &column);
        lisp_transaction_error_at("syntax", "Invalid REAL syntax", path, line, column);
        free(content);
        lisp_lexer_release(&lexer);
        lisp_release(&expressions);
        return lisp_nil();
    }
    lisp_lexer_release(&lexer);
    lisp_value *spans = lisp_source_forms(content);
    if (!spans) {
        free(content);
        lisp_release(&expressions);
        return lisp_nil();
    }

    lisp_value *result = lisp_nil();
    lisp_value *span_cursor = spans;
    for (lisp_value *current_expr = expressions; current_expr->type == LISP_CONS;
         current_expr = current_expr->data.cons.cdr) {
        lisp_release(&result);
        int line = 1, column = 1;
        if (span_cursor->type == LISP_CONS &&
            span_cursor->data.cons.car->type == LISP_CONS &&
            span_cursor->data.cons.car->data.cons.car->type == LISP_NUMBER) {
            size_t offset = (size_t)span_cursor->data.cons.car->data.cons.car->data.number;
            lisp_source_line_column(content, offset, &line, &column);
        }
        lisp_error_set_context("eval", path, line, column);
        result = lisp_eval(env, current_expr->data.cons.car);
        if (span_cursor->type == LISP_CONS)
            span_cursor = span_cursor->data.cons.cdr;
        if (lisp_error_occurred()) break;
    }
    lisp_error_clear_context();
    free(content);
    lisp_release(&spans);
    lisp_release(&expressions);
    if (lisp_error_occurred()) {
        lisp_release(&result);
        return lisp_nil();
    }
    return lisp_bool(true);
}

static lisp_value *builtin_load_file(lisp_env *env, lisp_value *args) {
    if (!env) { lisp_transaction_error("load-file: no environment"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("load-file expects exactly one string path");
        return lisp_nil();
    }
    return lisp_load_file_into_env(env, args->data.cons.car->data.string);
}

/* Load-once module import: `require` evaluates a file the first time its
 * canonical path is requested and returns #t, then returns #f for later
 * requests. The cache is process-wide, so use `load-file` for live reload.
 * There is no namespace/export system yet. */
static char *required_paths[64];
static size_t required_count = 0;

static bool path_required(const char *path) {
    for (size_t i = 0; i < required_count; i++)
        if (strcmp(required_paths[i], path) == 0) return true;
    return false;
}

static lisp_value *builtin_require(lisp_env *env, lisp_value *args) {
    if (!env) { lisp_transaction_error("require: no environment"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("require expects exactly one string path");
        return lisp_nil();
    }
    char resolved[PATH_MAX];
    if (!realpath(args->data.cons.car->data.string, resolved)) {
        lisp_transaction_error("require: cannot resolve path");
        return lisp_nil();
    }
    if (path_required(resolved)) return lisp_bool(false);

    lisp_value *loaded = builtin_load_file(env, args);
    if (lisp_error_occurred() || !loaded) return lisp_nil();
    lisp_release(&loaded);

    if (required_count < sizeof(required_paths) / sizeof(required_paths[0])) {
        required_paths[required_count++] = strdup(resolved);
    }
    return lisp_bool(true);
}

void math_bindings_register(lisp_env *env) {
    if (!env) return;
    lisp_env_define(env, "sin", lisp_builtin(builtin_math_sin, "sin"));
    lisp_env_define(env, "cos", lisp_builtin(builtin_math_cos, "cos"));
    lisp_env_define(env, "floor", lisp_builtin(builtin_math_floor, "floor"));
    lisp_env_define(env, "bit-and", lisp_builtin(builtin_bit_and, "bit-and"));
    lisp_env_define(env, "bit-or", lisp_builtin(builtin_bit_or, "bit-or"));
    lisp_env_define(env, "bit-xor", lisp_builtin(builtin_bit_xor, "bit-xor"));
    lisp_env_define(env, "bit-not", lisp_builtin(builtin_bit_not, "bit-not"));
    lisp_env_define(env, "bit-shl", lisp_builtin(builtin_bit_shl, "bit-shl"));
    lisp_env_define(env, "bit-shr", lisp_builtin(builtin_bit_shr, "bit-shr"));
    lisp_env_define(env, "tan", lisp_builtin(builtin_math_tan, "tan"));
    lisp_env_define(env, "atan2", lisp_builtin(builtin_math_atan2, "atan2"));
    lisp_env_define(env, "sqrt", lisp_builtin(builtin_math_sqrt, "sqrt"));
    lisp_env_define(env, "pow", lisp_builtin(builtin_math_pow, "pow"));
    lisp_env_define(env, "write-to-string", lisp_builtin(builtin_write_to_string, "write-to-string"));
    lisp_env_define(env, "read-data-file", lisp_builtin(builtin_read_data_file, "read-data-file"));
    lisp_env_define(env, "load-file", lisp_builtin(builtin_load_file, "load-file"));
    lisp_env_define(env, "require", lisp_builtin(builtin_require, "require"));
}
