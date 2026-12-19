#define _POSIX_C_SOURCE 200809L
#include "reload.h"
#include "file_times.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#define fileno _fileno
#define fstat _fstat64
#define stat _stat64
#endif

static bool same_file_version(const struct stat *a, const struct stat *b) {
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino &&
           a->st_size == b->st_size &&
           REAL_STAT_MTIME(a).tv_sec == REAL_STAT_MTIME(b).tv_sec &&
           REAL_STAT_MTIME(a).tv_nsec == REAL_STAT_MTIME(b).tv_nsec &&
           REAL_STAT_CTIME(a).tv_sec == REAL_STAT_CTIME(b).tv_sec &&
           REAL_STAT_CTIME(a).tv_nsec == REAL_STAT_CTIME(b).tv_nsec;
}

char *lisp_read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        fprintf(stderr, "[RELOAD] Failed to open: %s\n", path);
        return NULL;
    }
    struct stat before, after, current;
    if (fstat(fileno(file), &before) != 0 || before.st_size < 0 ||
        (uintmax_t)before.st_size >= SIZE_MAX) {
        fprintf(stderr, "[RELOAD] Cannot determine file size: %s\n", path);
        fclose(file);
        return NULL;
    }
    size_t size = (size_t)before.st_size;
    char *content = malloc(size + 1);
    if (!content) {
        fprintf(stderr, "[RELOAD] Out of memory reading: %s\n", path);
        fclose(file);
        return NULL;
    }
    size_t read = fread(content, 1, size, file);
    bool stable = !ferror(file) && read == size &&
                  fstat(fileno(file), &after) == 0 &&
                  stat(path, &current) == 0 &&
                  same_file_version(&before, &after) &&
                  same_file_version(&after, &current);
    fclose(file);
    if (!stable || memchr(content, '\0', size)) {
        fprintf(stderr, "[RELOAD] File changed during reading or contains NUL bytes: %s\n", path);
        free(content);
        return NULL;
    }
    content[size] = '\0';
    return content;
}

lisp_value *lisp_read_data_file(const char *path) {
    if (!path || !*path) {
        fprintf(stderr, "[DATA] A file path is required\n");
        return NULL;
    }
    char *source = lisp_read_file(path);
    if (!source) return NULL;
    lisp_value *value = lisp_read(source);
    free(source);
    return value;
}

static bool reload_one_file(lisp_env *env, const char *path, lisp_value **out) {
    char *content = lisp_read_file(path);
    if (!content) return false;
    lisp_value *expressions = NULL;
    lisp_value *spans = NULL;
    if (lisp_real_reader_available(env)) {
        expressions = lisp_parse_all_source(env, content, path, &spans);
        if (!expressions) {
            free(content);
            return false;
        }
        if (!spans) spans = lisp_nil();
    } else {
        lisp_lexer *lexer = lisp_lexer_create(content);
        if (!lexer) {
            free(content);
            fprintf(stderr, "[RELOAD] Could not create parser\n");
            return false;
        }
        expressions = lisp_nil();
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
            fprintf(stderr, "[RELOAD] Invalid REAL syntax in %s at line %d, column %d (byte %zu)\n",
                    path, line, column, lexer->pos);
            free(content);
            lisp_lexer_release(&lexer);
            lisp_release(&expressions);
            return false;
        }
        lisp_lexer_release(&lexer);
        spans = lisp_source_forms(content);
        if (!spans) {
            free(content);
            lisp_release(&expressions);
            return false;
        }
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
        if (lisp_transaction_failed()) break;
    }
    lisp_error_clear_context();
    free(content);
    lisp_release(&spans);
    lisp_release(&expressions);
    if (lisp_transaction_failed()) {
        lisp_release(&result);
        return false;
    }
    if (out) *out = result;
    else lisp_release(&result);
    return true;
}

lisp_value *lisp_reload_files(lisp_env *env, const char *const *paths, size_t count,
                              bool (*validate)(lisp_env *, void *), void *context) {
    if (!env || (!paths && count) || count == 0) {
        fprintf(stderr, "[RELOAD] Environment and at least one path are required\n");
        return NULL;
    }
    if (!lisp_transaction_begin()) return NULL;
    lisp_value *result = NULL;
    bool success = true;
    for (size_t i = 0; i < count; i++) {
        lisp_value *next = NULL;
        if (!paths[i] || !*paths[i] || !reload_one_file(env, paths[i], &next)) {
            success = false;
            break;
        }
        if (result) lisp_release(&result);
        result = next;
    }
    if (success && validate) {
        success = validate(env, context) && !lisp_transaction_failed();
        if (!success && count > 0)
            fprintf(stderr, "[RELOAD] Reload validation failed: %s\n", paths[count - 1]);
    }
    lisp_transaction_finish(success);
    if (!success) {
        if (result) lisp_release(&result);
        fprintf(stderr, "[RELOAD] Reload failed; binding changes were reverted\n");
        return NULL;
    }
    for (size_t i = 0; i < count; i++)
        printf("[RELOAD] Reloaded: %s\n", paths[i]);
    return result ? result : lisp_nil();
}

lisp_value *lisp_reload_file_validated(lisp_env *env, const char *path,
                                       bool (*validate)(lisp_env *, void *),
                                       void *context) {
    const char *paths[1] = {path};
    return lisp_reload_files(env, paths, 1, validate, context);
}

lisp_value *lisp_reload_file(lisp_env *env, const char *path) {
    return lisp_reload_file_validated(env, path, NULL, NULL);
}
