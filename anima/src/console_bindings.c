#include "console_bindings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * CONSOLE_BINDINGS.C
 *
 * Minimal terminal primitives for the Arbiter Reden Command.
 * C exposes line-oriented stdin/stdout only; all interaction policy is REAL.
 */

static bool console_write_bytes(const char *text, size_t length) {
    if (!text) return false;
    if (length > 0 && fwrite(text, 1, length, stdout) != length) return false;
    return fflush(stdout) == 0;
}

/* (console-write text) -> bool */
static lisp_value *builtin_console_write(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("console-write expects exactly one string");
        return lisp_nil();
    }
    const char *text = args->data.cons.car->data.string;
    return lisp_bool(console_write_bytes(text, strlen(text)));
}

/* (console-read-line) / (console-read-line prompt) -> string | nil on EOF */
static lisp_value *builtin_console_read_line(lisp_env *env, lisp_value *args) {
    (void)env;
    const char *prompt = NULL;
    if (args->type == LISP_CONS) {
        if (args->data.cons.car->type != LISP_STRING ||
            args->data.cons.cdr->type != LISP_NIL) {
            lisp_transaction_error(
                "console-read-line expects zero arguments or one string prompt");
            return lisp_nil();
        }
        prompt = args->data.cons.car->data.string;
    } else if (args->type != LISP_NIL) {
        lisp_transaction_error(
            "console-read-line expects zero arguments or one string prompt");
        return lisp_nil();
    }

    if (prompt && !console_write_bytes(prompt, strlen(prompt))) {
        lisp_transaction_error("console-read-line: could not write prompt");
        return lisp_nil();
    }
    if (fflush(stdout) != 0) {
        lisp_transaction_error("console-read-line: could not flush output");
        return lisp_nil();
    }

    char *line = NULL;
    size_t length = 0;
    size_t capacity = 0;
    bool saw_input = false;
    bool failed = false;
    int byte;
    while ((byte = fgetc(stdin)) != EOF) {
        saw_input = true;
        if (byte == '\n') break;
        if (byte == '\0') {
            failed = true;
            break;
        }
        if (length + 1 >= capacity) {
            size_t next_capacity = capacity ? capacity * 2 : 128;
            char *next = realloc(line, next_capacity);
            if (!next) {
                failed = true;
                break;
            }
            line = next;
            capacity = next_capacity;
        }
        line[length++] = (char)byte;
    }
    if (ferror(stdin)) failed = true;
    if (failed) {
        free(line);
        if (ferror(stdin)) {
            lisp_transaction_error("console-read-line: input failed");
        } else {
            lisp_transaction_error("console-read-line: input contains NUL or is too large");
        }
        return lisp_nil();
    }
    if (!saw_input) {
        free(line);
        return lisp_nil();
    }
    if (length > 0 && line[length - 1] == '\r') length--;
    if (!line) {
        line = malloc(1);
        if (!line) {
            lisp_transaction_error("console-read-line: out of memory");
            return lisp_nil();
        }
    }
    line[length] = '\0';
    lisp_value *result = lisp_string(line);
    free(line);
    return result;
}

void console_bindings_register(lisp_env *env) {
    if (!env) return;
    lisp_env_define(env, "console-write",
                    lisp_builtin(builtin_console_write, "console-write"));
    lisp_env_define(env, "console-read-line",
                    lisp_builtin(builtin_console_read_line, "console-read-line"));
}
