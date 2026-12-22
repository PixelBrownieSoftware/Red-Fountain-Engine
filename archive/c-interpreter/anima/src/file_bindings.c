#include "file_bindings.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

/*
 * FILE_BINDINGS.C
 *
 * Minimal file-I/O primitives for REAL.
 * C owns the OS calls; REAL owns policy.
 */

/* (file-read path) -> string | nil */
static lisp_value *file_bind_file_read_impl(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return lisp_nil();

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) {
        fclose(f);
        return lisp_nil();
    }

    char *data = malloc((size_t)size + 1);
    if (!data) {
        fclose(f);
        return lisp_nil();
    }

    size_t read = fread(data, 1, (size_t)size, f);
    data[read] = '\0';
    fclose(f);

    lisp_value *v = lisp_string(data);
    free(data);
    return v;
}

lisp_value *file_bind_file_read(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("file-read expects exactly one string path");
        return lisp_nil();
    }
    return file_bind_file_read_impl(args->data.cons.car->data.string);
}

/* (file-read-lines path) -> list-of-strings */
lisp_value *file_bind_file_read_lines(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("file-read-lines expects exactly one string path");
        return lisp_nil();
    }

    FILE *file = fopen(args->data.cons.car->data.string, "rb");
    if (!file) return lisp_nil();

    char *line = NULL;
    size_t capacity = 0, length = 0, line_count = 0;
    lisp_value *reversed = lisp_nil();
    bool failed = false;
    int byte;
    while ((byte = fgetc(file)) != EOF) {
        if (byte != '\n') {
            if (length + 1 >= capacity) {
                size_t next_capacity = capacity ? capacity * 2 : 256;
                char *next = realloc(line, next_capacity);
                if (!next) {
                    failed = true;
                    break;
                }
                line = next;
                capacity = next_capacity;
            }
            line[length++] = (char)byte;
            continue;
        }

        if (length > 0 && line[length - 1] == '\r') length--;
        if (length + 1 >= capacity) {
            size_t next_capacity = capacity ? capacity + 1 : 1;
            char *next = realloc(line, next_capacity);
            if (!next) {
                failed = true;
                break;
            }
            line = next;
            capacity = next_capacity;
        }
        line[length] = '\0';
        lisp_value *text = lisp_string(line);
        lisp_value *next = lisp_cons(text, reversed);
        lisp_release(&text);
        lisp_release(&reversed);
        reversed = next;
        line_count++;
        length = 0;
    }
    if (ferror(file)) failed = true;
    if (!failed && (length > 0 || (line_count == 0 && !feof(file)))) {
        if (length + 1 >= capacity) {
            size_t next_capacity = capacity ? capacity + 1 : 1;
            char *next = realloc(line, next_capacity);
            if (!next) {
                failed = true;
            } else {
                line = next;
                capacity = next_capacity;
            }
        }
        if (!failed) {
            line[length] = '\0';
            lisp_value *text = lisp_string(line);
            lisp_value *next = lisp_cons(text, reversed);
            lisp_release(&text);
            lisp_release(&reversed);
            reversed = next;
        }
    }

    free(line);
    fclose(file);
    if (failed) {
        lisp_release(&reversed);
        return lisp_nil();
    }

    lisp_value *ordered = lisp_nil();
    for (lisp_value *node = reversed; node && node->type == LISP_CONS;
         node = node->data.cons.cdr) {
        lisp_value *next = lisp_cons(node->data.cons.car, ordered);
        lisp_release(&ordered);
        ordered = next;
    }
    lisp_release(&reversed);
    return ordered;
}

/* (file-exists? path) -> bool */
lisp_value *file_bind_file_exists(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("file-exists? expects exactly one string path");
        return lisp_bool(false);
    }
#ifdef _WIN32
    return lisp_bool(GetFileAttributesA(args->data.cons.car->data.string) != INVALID_FILE_ATTRIBUTES);
#else
    struct stat st;
    return lisp_bool(stat(args->data.cons.car->data.string, &st) == 0);
#endif
}

/* (file-directory? path) -> bool */
lisp_value *file_bind_file_is_directory(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("file-directory? expects exactly one string path");
        return lisp_bool(false);
    }
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(args->data.cons.car->data.string);
    return lisp_bool(attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY));
#else
    struct stat st;
    return lisp_bool(stat(args->data.cons.car->data.string, &st) == 0 &&
                     S_ISDIR(st.st_mode));
#endif
}

/* (dir-list path) -> list-of-strings | nil */
lisp_value *file_bind_dir_list(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("dir-list expects exactly one string path");
        return lisp_nil();
    }
    const char *path = args->data.cons.car->data.string;
    lisp_value *result = lisp_nil();
#ifdef _WIN32
    size_t length = strlen(path);
    char pattern[1024];
    if (length + 3 >= sizeof(pattern)) return lisp_nil();
    snprintf(pattern, sizeof(pattern), "%s%s*", path,
             (length && (path[length - 1] == '/' || path[length - 1] == '\\')) ? "" : "/");
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(pattern, &data);
    if (handle == INVALID_HANDLE_VALUE) return lisp_nil();
    do {
        if (data.cFileName[0] == '.') continue;
        lisp_value *name = lisp_string(data.cFileName);
        lisp_value *new_head = lisp_cons(name, result);
        lisp_release(&name);
        lisp_release(&result);
        result = new_head;
    } while (FindNextFileA(handle, &data));
    FindClose(handle);
#else
    DIR *dir = opendir(path);
    if (!dir) return lisp_nil();
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') continue;
        lisp_value *name = lisp_string(entry->d_name);
        lisp_value *new_head = lisp_cons(name, result);
        lisp_release(&name);
        lisp_release(&result);
        result = new_head;
    }
    closedir(dir);
#endif
    return result;
}

/* (getenv name) -> string | nil */
lisp_value *file_bind_getenv(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("getenv expects exactly one string name");
        return lisp_nil();
    }
    const char *value = getenv(args->data.cons.car->data.string);
    return value ? lisp_string(value) : lisp_nil();
}

/* (file-write path data) -> bool */
lisp_value *file_bind_file_write(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("file-write expects (path data)");
        return lisp_bool(false);
    }
    lisp_value *path_val = args->data.cons.car;
    lisp_value *data_val = args->data.cons.cdr->data.cons.car;
    if (data_val->type != LISP_STRING) {
        lisp_transaction_error("file-write: data must be a string");
        return lisp_bool(false);
    }
    FILE *f = fopen(path_val->data.string, "wb");
    if (!f) {
        fprintf(stderr, "[FILE] Could not write: %s\n", path_val->data.string);
        return lisp_bool(false);
    }
    size_t written = fwrite(data_val->data.string, 1,
                            strlen(data_val->data.string), f);
    fclose(f);
    return lisp_bool(written == strlen(data_val->data.string));
}

/* (file-write-bytes path bytes-list) -> bool */
lisp_value *file_bind_file_write_bytes(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("file-write-bytes expects (path bytes)");
        return lisp_bool(false);
    }
    lisp_value *path_val = args->data.cons.car;
    lisp_value *bytes = args->data.cons.cdr->data.cons.car;
    lisp_value *cursor = bytes;
    while (cursor->type == LISP_CONS) {
        lisp_value *byte = cursor->data.cons.car;
        if (byte->type != LISP_NUMBER ||
            byte->data.number < 0 || byte->data.number > 255 ||
            (double)(unsigned char)byte->data.number != byte->data.number) {
            lisp_transaction_error("file-write-bytes expects byte values 0..255");
            return lisp_bool(false);
        }
        cursor = cursor->data.cons.cdr;
    }
    if (cursor->type != LISP_NIL) {
        lisp_transaction_error("file-write-bytes expects a proper byte list");
        return lisp_bool(false);
    }
    FILE *f = fopen(path_val->data.string, "wb");
    if (!f) {
        fprintf(stderr, "[FILE] Could not write: %s\n", path_val->data.string);
        return lisp_bool(false);
    }
    bool ok = true;
    cursor = bytes;
    while (cursor->type == LISP_CONS) {
        int byte = (int)cursor->data.cons.car->data.number;
        if (fputc(byte, f) == EOF) {
            ok = false;
            break;
        }
        cursor = cursor->data.cons.cdr;
    }
    if (fclose(f) != 0) ok = false;
    return lisp_bool(ok);
}

/* (file-delete path) -> bool */
lisp_value *file_bind_file_delete(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("file-delete expects exactly one string path");
        return lisp_bool(false);
    }
    if (remove(args->data.cons.car->data.string) != 0) {
        fprintf(stderr, "[FILE] Could not delete: %s\n",
                args->data.cons.car->data.string);
        return lisp_bool(false);
    }
    return lisp_bool(true);
}
