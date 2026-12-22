#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include "project.h"
#include "game_context.h"
#include "reload.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static bool path_is_directory(const char *path) {
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static bool path_exists(const char *path) {
#ifdef _WIN32
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    return stat(path, &st) == 0;
#endif
}

static void path_basename(const char *path, const char **start, size_t *length) {
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    const char *sep = slash > backslash ? slash : backslash;
    const char *name = sep ? sep + 1 : path;
    *start = name;
    *length = strlen(name);
}

static bool ends_with(const char *text, const char *suffix) {
    size_t text_len = strlen(text);
    size_t suffix_len = strlen(suffix);
    return text_len >= suffix_len &&
           memcmp(text + text_len - suffix_len, suffix, suffix_len) == 0;
}

bool project_relative_path_ok(const char *path) {
    if (!path || !*path) return false;
    if (path[0] == '/' || path[0] == '\\') return false;
    if (strchr(path, ':')) return false;
    const char *p = path;
    while (*p) {
        const char *sep = p;
        while (*sep && *sep != '/' && *sep != '\\') sep++;
        size_t len = (size_t)(sep - p);
        if (len == 0) return false;
        if (len == 1 && p[0] == '.') return false;
        if (len == 2 && p[0] == '.' && p[1] == '.') return false;
        if (!*sep) break;
        p = sep + 1;
        if (!*p) return false;
    }
    return true;
}

bool project_spec_to_manifest(const char *spec, char *out, size_t out_size) {
    if (!spec || !*spec || !out || out_size == 0) return false;
    if (path_is_directory(spec)) {
        size_t len = strlen(spec);
        while (len > 1 && (spec[len - 1] == '/' || spec[len - 1] == '\\')) len--;
        int written = snprintf(out, out_size, "%.*s/manifest.real", (int)len, spec);
        return written > 0 && (size_t)written < out_size;
    }
    const char *name = NULL;
    size_t name_len = 0;
    path_basename(spec, &name, &name_len);
    if (name_len == strlen("manifest.real") &&
        strncmp(name, "manifest.real", name_len) == 0) {
        int written = snprintf(out, out_size, "%s", spec);
        return written > 0 && (size_t)written < out_size;
    }
    if (ends_with(spec, "/manifest.real") || ends_with(spec, "\\manifest.real")) {
        int written = snprintf(out, out_size, "%s", spec);
        return written > 0 && (size_t)written < out_size;
    }
    return false;
}

static lisp_value *manifest_field(lisp_value *fields, const char *key) {
    for (lisp_value *cur = fields; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *entry = cur->data.cons.car;
        if (entry && entry->type == LISP_CONS &&
            entry->data.cons.car->type == LISP_SYMBOL &&
            strcmp(entry->data.cons.car->data.symbol, key) == 0)
            return entry;
    }
    return NULL;
}

static bool field_string(lisp_value *field, char *out, size_t out_size) {
    if (!field || !out || out_size == 0) return false;
    lisp_value *value = field->type == LISP_CONS ? field->data.cons.cdr : NULL;
    if (!value || value->type != LISP_CONS || value->data.cons.car->type != LISP_STRING)
        return false;
    const char *text = value->data.cons.car->data.string;
    if (strlen(text) >= out_size) return false;
    snprintf(out, out_size, "%s", text);
    return true;
}

static int field_integer(lisp_value *field, int fallback) {
    if (!field || field->type != LISP_CONS) return fallback;
    lisp_value *value = field->data.cons.cdr;
    if (!value || value->type != LISP_CONS) return fallback;
    if (value->data.cons.car->type == LISP_NUMBER) {
        double n = value->data.cons.car->data.number;
        if (n >= 0 && n <= 1000000 && n == (int)n) return (int)n;
    }
    if (value->data.cons.car->type == LISP_CONS) {
        lisp_value *nested = value->data.cons.car;
        return field_integer(nested, fallback);
    }
    return fallback;
}

static bool manifest_valid_id(const char *id) {
    if (!id || !*id) return false;
    for (const char *p = id; *p; p++) {
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9') || *p == '-' || *p == '_'))
            return false;
    }
    return strlen(id) < 128;
}

bool project_read_manifest(const char *manifest_path, ProjectManifest *out) {
    if (!manifest_path || !out) return false;
    memset(out, 0, sizeof(*out));
    if (!path_exists(manifest_path)) {
        fprintf(stderr, "[PROJECT] Manifest not found: %s\n", manifest_path);
        return false;
    }
    lisp_value *value = lisp_read_data_file(manifest_path);
    if (!value) {
        fprintf(stderr, "[PROJECT] Could not read manifest: %s\n", manifest_path);
        return false;
    }
    lisp_value *project = value;
    if (project->type != LISP_CONS || project->data.cons.car->type != LISP_SYMBOL ||
        strcmp(project->data.cons.car->data.symbol, "project") != 0) {
        fprintf(stderr, "[PROJECT] Manifest must be (project ...): %s\n", manifest_path);
        lisp_release(&value);
        return false;
    }
    lisp_value *fields = project->data.cons.cdr;
    lisp_value *id_field = manifest_field(fields, "id");
    if (!field_string(id_field, out->id, sizeof(out->id)) ||
        !manifest_valid_id(out->id)) {
        fprintf(stderr, "[PROJECT] Manifest has a missing or invalid id: %s\n", manifest_path);
        lisp_release(&value);
        return false;
    }
    if (!field_string(manifest_field(fields, "title"), out->title, sizeof(out->title)) ||
        !*out->title)
        snprintf(out->title, sizeof(out->title), "%s", out->id);
    if (!field_string(manifest_field(fields, "entry"), out->entry, sizeof(out->entry)))
        out->entry[0] = '\0';
    out->save_schema = field_integer(manifest_field(fields, "save"), 1);

    lisp_value *files_field = manifest_field(fields, "files");
    if (files_field && files_field->type == LISP_CONS) {
        lisp_value *list = files_field->data.cons.cdr;
        if (list && list->type == LISP_CONS &&
            list->data.cons.car->type == LISP_CONS)
            list = list->data.cons.car;
        for (lisp_value *cur = list; cur && cur->type == LISP_CONS;
             cur = cur->data.cons.cdr) {
            lisp_value *item = cur->data.cons.car;
            if (!item || item->type != LISP_STRING ||
                !project_relative_path_ok(item->data.string)) {
                fprintf(stderr, "[PROJECT] Invalid project file path in manifest: %s\n",
                        manifest_path);
                lisp_release(&value);
                return false;
            }
            if (out->file_count >= PROJECT_FILES_MAX ||
                strlen(item->data.string) >= sizeof(out->files[0])) {
                fprintf(stderr, "[PROJECT] Too many or oversized project files: %s\n",
                        manifest_path);
                lisp_release(&value);
                return false;
            }
            snprintf(out->files[out->file_count++], sizeof(out->files[0]), "%s",
                     item->data.string);
        }
    }
    if (out->file_count == 0) {
        if (!project_relative_path_ok(out->entry)) {
            fprintf(stderr, "[PROJECT] Manifest has no files or valid entry: %s\n",
                    manifest_path);
            lisp_release(&value);
            return false;
        }
        snprintf(out->files[out->file_count++], sizeof(out->files[0]), "%s", out->entry);
    }
    lisp_release(&value);
    return true;
}

bool project_manifest_root(const char *manifest_path, char *out, size_t out_size) {
    if (!manifest_path || !out || out_size == 0) return false;
    char canonical[PATH_MAX];
#ifdef _WIN32
    if (!_fullpath(canonical, manifest_path, sizeof(canonical)))
        snprintf(canonical, sizeof(canonical), "%s", manifest_path);
#else
    if (!realpath(manifest_path, canonical))
        snprintf(canonical, sizeof(canonical), "%s", manifest_path);
#endif
    char *slash = strrchr(canonical, '/');
    char *backslash = strrchr(canonical, '\\');
    char *sep = slash > backslash ? slash : backslash;
    if (!sep) {
        if (snprintf(out, out_size, ".") >= (int)out_size) return false;
        return true;
    }
    if (sep == canonical) {
        if (snprintf(out, out_size, "/") >= (int)out_size) return false;
        return true;
    }
    *sep = '\0';
    int written = snprintf(out, out_size, "%s", canonical);
    return written > 0 && (size_t)written < out_size;
}

bool project_join_path(const char *root, const char *path, char *out, size_t out_size) {
    if (!path || !out || out_size == 0) return false;
    if (!root || !*root || path[0] == '/' || path[0] == '\\' ||
        (strlen(path) > 1 && path[1] == ':')) {
        int written = snprintf(out, out_size, "%s", path);
        return written > 0 && (size_t)written < out_size;
    }
    int written = snprintf(out, out_size, "%s/%s", root, path);
    return written > 0 && (size_t)written < out_size;
}

/* ---------------------------- world discovery ---------------------------- */

typedef struct WorldEntry {
    char id[128];
    char title[256];
    char manifest[PROJECT_PATH_MAX];
} WorldEntry;

static void add_world_entry(WorldEntry **entries, size_t *count, size_t *capacity,
                            const WorldEntry *entry) {
    if (*count >= *capacity) {
        size_t next = *capacity ? *capacity * 2 : 8;
        WorldEntry *grown = realloc(*entries, next * sizeof(WorldEntry));
        if (!grown) return;
        *entries = grown;
        *capacity = next;
    }
    (*entries)[(*count)++] = *entry;
}

static void scan_world_root(const char *root, WorldEntry **entries,
                            size_t *count, size_t *capacity) {
    if (!root || !*root || !path_is_directory(root)) return;
#ifdef _WIN32
    char pattern[PROJECT_PATH_MAX];
    snprintf(pattern, sizeof(pattern), "%s\\*", root);
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(pattern, &data);
    if (handle == INVALID_HANDLE_VALUE) return;
    do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (data.cFileName[0] == '.') continue;
        char manifest[PROJECT_PATH_MAX];
        if (snprintf(manifest, sizeof(manifest), "%s\\%s\\manifest.real",
                     root, data.cFileName) >= (int)sizeof(manifest)) continue;
        if (!path_exists(manifest)) continue;
        ProjectManifest parsed;
        if (!project_read_manifest(manifest, &parsed)) continue;
        WorldEntry entry;
        snprintf(entry.id, sizeof(entry.id), "%s", parsed.id);
        snprintf(entry.title, sizeof(entry.title), "%s", parsed.title);
        snprintf(entry.manifest, sizeof(entry.manifest), "%s", manifest);
        add_world_entry(entries, count, capacity, &entry);
    } while (FindNextFileA(handle, &data));
    FindClose(handle);
#else
    DIR *dir = opendir(root);
    if (!dir) return;
    struct dirent *item;
    while ((item = readdir(dir)) != NULL) {
        if (item->d_name[0] == '.') continue;
        char child[PROJECT_PATH_MAX];
        char manifest[PROJECT_PATH_MAX];
        if (snprintf(child, sizeof(child), "%s/%s", root, item->d_name) >= (int)sizeof(child))
            continue;
        if (!path_is_directory(child)) continue;
        if (snprintf(manifest, sizeof(manifest), "%s/manifest.real", child) >=
            (int)sizeof(manifest))
            continue;
        if (!path_exists(manifest)) continue;
        ProjectManifest parsed;
        if (!project_read_manifest(manifest, &parsed)) continue;
        WorldEntry entry;
        snprintf(entry.id, sizeof(entry.id), "%s", parsed.id);
        snprintf(entry.title, sizeof(entry.title), "%s", parsed.title);
        snprintf(entry.manifest, sizeof(entry.manifest), "%s", manifest);
        add_world_entry(entries, count, capacity, &entry);
    }
    closedir(dir);
#endif
}

static int world_entry_compare(const void *left, const void *right) {
    const WorldEntry *a = left;
    const WorldEntry *b = right;
    int by_title = strcmp(a->title, b->title);
    return by_title ? by_title : strcmp(a->id, b->id);
}

static lisp_value *world_entries_result(WorldEntry *entries, size_t count) {
    if (count > 1) qsort(entries, count, sizeof(WorldEntry), world_entry_compare);
    lisp_gc_pause();
    lisp_value *result = lisp_nil();
    lisp_value *tail = NULL;
    for (size_t i = 0; i < count; i++) {
        lisp_value *id = lisp_string(entries[i].id);
        lisp_value *title = lisp_string(entries[i].title);
        lisp_value *manifest = lisp_string(entries[i].manifest);
        lisp_value *item = lisp_cons(id, lisp_cons(title, lisp_cons(manifest, lisp_nil())));
        lisp_value *cell = lisp_cons(item, lisp_nil());
        lisp_release(&id); lisp_release(&title); lisp_release(&manifest);
        lisp_release(&item);
        if (tail) tail->data.cons.cdr = cell;
        else result = cell;
        tail = cell;
    }
    lisp_gc_resume();
    free(entries);
    return result;
}

static lisp_value *builtin_world_project_entries(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("engine-world-project-entries expects no arguments");
        return lisp_nil();
    }
    const char *roots = getenv("REDEN_WORLDS_DIR");
    if (!roots || !*roots) return lisp_nil();
#ifdef _WIN32
    const char separator = ';';
#else
    const char separator = ':';
#endif
    WorldEntry *entries = NULL;
    size_t count = 0, capacity = 0;
    const char *start = roots;
    while (*start) {
        const char *end = strchr(start, separator);
        if (!end) end = start + strlen(start);
        size_t length = (size_t)(end - start);
        if (length > 0 && length < PROJECT_PATH_MAX) {
            char root[PROJECT_PATH_MAX];
            memcpy(root, start, length);
            root[length] = '\0';
            scan_world_root(root, &entries, &count, &capacity);
        }
        if (!*end) break;
        start = end + 1;
    }
    return world_entries_result(entries, count);
}

static lisp_value *builtin_world_project_entries_in(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("engine-world-project-entries-in expects one directory list");
        return lisp_nil();
    }
    lisp_value *roots = args->data.cons.car;
    WorldEntry *entries = NULL;
    size_t count = 0, capacity = 0;
    if (roots->type == LISP_STRING) {
        scan_world_root(roots->data.string, &entries, &count, &capacity);
        return world_entries_result(entries, count);
    }
    lisp_value *cursor = roots;
    while (cursor->type == LISP_CONS) {
        lisp_value *item = cursor->data.cons.car;
        if (item->type != LISP_STRING) {
            free(entries);
            lisp_transaction_error(
                "engine-world-project-entries-in expects directory strings");
            return lisp_nil();
        }
        scan_world_root(item->data.string, &entries, &count, &capacity);
        cursor = cursor->data.cons.cdr;
    }
    if (cursor->type != LISP_NIL) {
        free(entries);
        lisp_transaction_error(
            "engine-world-project-entries-in expects a proper directory list");
        return lisp_nil();
    }
    return world_entries_result(entries, count);
}

static lisp_value *builtin_project_file(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("project-file expects exactly one string path");
        return lisp_nil();
    }
    char resolved[PROJECT_PATH_MAX];
    if (!project_join_path(ctx->project_root, args->data.cons.car->data.string,
                           resolved, sizeof(resolved))) {
        lisp_transaction_error("project-file: path is too long");
        return lisp_nil();
    }
    return lisp_string(resolved);
}

static lisp_value *project_test_result(bool ok, const char *kind,
                                       const char *message, const char *file,
                                       int line, int column) {
    lisp_value *flag = lisp_bool(ok);
    lisp_value *payload = lisp_string(message && *message ? message :
                                      (ok ? "passed" : "REAL error"));
    lisp_value *kind_value = lisp_string(kind && *kind ? kind :
                                         (ok ? "test" : "runtime"));
    lisp_value *file_value = lisp_string(file ? file : "");
    lisp_value *line_value = lisp_number((double)line);
    lisp_value *column_value = lisp_number((double)column);
    lisp_value *tail = lisp_cons(column_value, lisp_nil());
    lisp_value *line_tail = lisp_cons(line_value, tail);
    lisp_value *file_tail = lisp_cons(file_value, line_tail);
    lisp_value *kind_tail = lisp_cons(kind_value, file_tail);
    lisp_value *payload_tail = lisp_cons(payload, kind_tail);
    lisp_value *result = lisp_cons(flag, payload_tail);
    lisp_release(&payload_tail);
    lisp_release(&kind_tail);
    lisp_release(&file_tail);
    lisp_release(&line_tail);
    lisp_release(&tail);
    lisp_release(&flag);
    lisp_release(&payload);
    lisp_release(&kind_value);
    lisp_release(&file_value);
    lisp_release(&line_value);
    lisp_release(&column_value);
    return result;
}

/* Run a project test file in a child environment with the world's project
 * context active. The test file is loaded without evaluation-time file access
 * restrictions, then its local (update) hook is invoked once if present.
 * Returns (ok payload kind file line column), matching try-eval's shape. */
static lisp_value *builtin_run_project_test(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("engine-run-project-test expects manifest and test path");
        return lisp_nil();
    }
    const char *spec = args->data.cons.car->data.string;
    const char *test_arg = args->data.cons.cdr->data.cons.car->data.string;
    char manifest_path[PROJECT_PATH_MAX];
    if (!project_spec_to_manifest(spec, manifest_path, sizeof(manifest_path))) {
        return project_test_result(false, "project", "Invalid project manifest path",
                                   spec, 0, 0);
    }
    ProjectManifest manifest;
    char root[PROJECT_PATH_MAX];
    if (!project_read_manifest(manifest_path, &manifest)) {
        lisp_value *result = project_test_result(
            false, "project", "Could not read project manifest",
            manifest_path, 0, 0);
        lisp_clear_error();
        lisp_error_clear_context();
        return result;
    }
    if (!project_manifest_root(manifest_path, root, sizeof(root))) {
        return project_test_result(false, "project", "Could not resolve project root",
                                   manifest_path, 0, 0);
    }
    char test_path[PROJECT_PATH_MAX];
    if (!project_join_path(root, test_arg, test_path, sizeof(test_path))) {
        return project_test_result(false, "io", "Test path is too long",
                                   test_arg, 0, 0);
    }
    char *source = lisp_read_file(test_path);
    if (!source) {
        return project_test_result(false, "io", "Could not read test file",
                                   test_path, 0, 0);
    }
    lisp_value *forms = lisp_read_all(source);
    if (!forms) {
        lisp_error_info parse_info;
        memset(&parse_info, 0, sizeof(parse_info));
        lisp_error_get_info(&parse_info);
        lisp_value *result = project_test_result(
            false, parse_info.kind[0] ? parse_info.kind : "syntax",
            parse_info.message[0] ? parse_info.message : "Invalid REAL syntax",
            test_path, parse_info.line, parse_info.column);
        lisp_clear_error();
        lisp_error_clear_context();
        free(source);
        return result;
    }

    char previous_root[sizeof(ctx->project_root)];
    char previous_id[sizeof(ctx->project_id)];
    char previous_title[sizeof(ctx->project_title)];
    char previous_manifest[sizeof(ctx->project_manifest)];
    int previous_schema = ctx->project_save_schema;
    memcpy(previous_root, ctx->project_root, sizeof(previous_root));
    memcpy(previous_id, ctx->project_id, sizeof(previous_id));
    memcpy(previous_title, ctx->project_title, sizeof(previous_title));
    memcpy(previous_manifest, ctx->project_manifest, sizeof(previous_manifest));
    snprintf(ctx->project_root, sizeof(ctx->project_root), "%s", root);
    snprintf(ctx->project_id, sizeof(ctx->project_id), "%s", manifest.id);
    snprintf(ctx->project_title, sizeof(ctx->project_title), "%s", manifest.title);
    snprintf(ctx->project_manifest, sizeof(ctx->project_manifest), "%s", manifest_path);
    ctx->project_save_schema = manifest.save_schema;

    lisp_env *test_env = lisp_env_create(ctx->game_env);
    bool ok = test_env != NULL;
    lisp_error_info info;
    memset(&info, 0, sizeof(info));
    if (!test_env) {
        snprintf(info.kind, sizeof(info.kind), "runtime");
        snprintf(info.message, sizeof(info.message), "Could not create test environment");
    }
    if (ok) {
        for (lisp_value *cur = forms; cur->type == LISP_CONS;
             cur = cur->data.cons.cdr) {
            lisp_value *form = cur->data.cons.car;
            int line = form && form->line > 0 ? form->line : 1;
            int column = form && form->column > 0 ? form->column : 1;
            lisp_error_set_context("eval", test_path, line, column);
            lisp_value *next = NULL;
            if (!lisp_eval_safe(test_env, form, &next, &info)) {
                if (next) lisp_release(&next);
                ok = false;
                break;
            }
            if (next) lisp_release(&next);
        }
    }
    if (ok && lisp_env_contains(test_env, "update", true)) {
        lisp_value *update = lisp_env_lookup(test_env, "update");
        if (update && lisp_is_callable(update)) {
            lisp_value *symbol = lisp_symbol("update");
            lisp_value *call = lisp_cons(symbol, lisp_nil());
            lisp_release(&symbol);
            lisp_error_set_context("test", test_path, 0, 0);
            lisp_value *next = NULL;
            if (!lisp_eval_safe(test_env, call, &next, &info)) {
                if (next) lisp_release(&next);
                ok = false;
            } else if (next) {
                lisp_release(&next);
            }
            lisp_release(&call);
        }
    }
    if (test_env) lisp_env_release(&test_env);
    snprintf(ctx->project_root, sizeof(ctx->project_root), "%s", previous_root);
    snprintf(ctx->project_id, sizeof(ctx->project_id), "%s", previous_id);
    snprintf(ctx->project_title, sizeof(ctx->project_title), "%s", previous_title);
    snprintf(ctx->project_manifest, sizeof(ctx->project_manifest), "%s", previous_manifest);
    ctx->project_save_schema = previous_schema;
    lisp_error_clear_context();
    lisp_release(&forms);
    free(source);

    if (ok) {
        return project_test_result(true, "test", "passed", test_path, 0, 0);
    }
    return project_test_result(false,
        info.kind[0] ? info.kind : "runtime",
        info.message[0] ? info.message : "REAL error",
        info.file[0] ? info.file : test_path,
        info.line, info.column);
}

static lisp_value *builtin_project_id(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_NIL) {
        lisp_transaction_error("project-id expects no arguments and a game context");
        return lisp_nil();
    }
    return ctx->project_id[0] ? lisp_string(ctx->project_id) : lisp_nil();
}

void project_bindings_register(lisp_env *env) {
    if (!env) return;
    lisp_env_define(env, "project-file", lisp_builtin(builtin_project_file, "project-file"));
    lisp_env_define(env, "project-id", lisp_builtin(builtin_project_id, "project-id"));
    lisp_env_define(env, "engine-world-project-entries",
                    lisp_builtin(builtin_world_project_entries,
                                 "engine-world-project-entries"));
    lisp_env_define(env, "engine-world-project-entries-in",
                    lisp_builtin(builtin_world_project_entries_in,
                                 "engine-world-project-entries-in"));
    lisp_env_define(env, "engine-run-project-test",
                    lisp_builtin(builtin_run_project_test,
                                 "engine-run-project-test"));
}
