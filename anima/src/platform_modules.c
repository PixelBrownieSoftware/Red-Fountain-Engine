#include "platform_module.h"
#include "game_context.h"
#include "file_bindings.h"
#include "lisp.h"
#include <stdlib.h>
#include <string.h>

/*
 * PLATFORM_MODULES.C
 *
 * Module registry: lists every pluggable platform module. main.c iterates
 * this registry and calls vtable functions; it never references renderer,
 * file-io or any other module by name.
 *
 * Also implements the file-io module (no backend state, just builtins).
 */

/* ============================ FILE-IO MODULE ============================ */

typedef struct {
    int dummy; /* no backend state needed */
} FileIOBackend;

static void *fileio_create(void) {
    FileIOBackend *b = calloc(1, sizeof(*b));
    return b; /* may be NULL on allocation failure */
}

static void fileio_destroy(void **backend) {
    if (backend && *backend) {
        free(*backend);
        *backend = NULL;
    }
}

static bool fileio_init(void *backend, struct GameContext *ctx) {
    (void)backend; (void)ctx;
    return true;
}

static void fileio_shutdown(void *backend, struct GameContext *ctx) {
    (void)backend; (void)ctx;
}

static void fileio_register_bindings(void *backend, struct lisp_env *env) {
    (void)backend;
    if (!env) return;
    lisp_env_define(env, "file-read", lisp_builtin(file_bind_file_read, "file-read"));
    lisp_env_define(env, "file-read-lines",
                    lisp_builtin(file_bind_file_read_lines, "file-read-lines"));
    lisp_env_define(env, "file-write", lisp_builtin(file_bind_file_write, "file-write"));
    lisp_env_define(env, "file-write-bytes",
                    lisp_builtin(file_bind_file_write_bytes, "file-write-bytes"));
    lisp_env_define(env, "file-exists?", lisp_builtin(file_bind_file_exists, "file-exists?"));
    lisp_env_define(env, "file-directory?",
                    lisp_builtin(file_bind_file_is_directory, "file-directory?"));
    lisp_env_define(env, "file-delete", lisp_builtin(file_bind_file_delete, "file-delete"));
    lisp_env_define(env, "dir-list", lisp_builtin(file_bind_dir_list, "dir-list"));
    lisp_env_define(env, "getenv", lisp_builtin(file_bind_getenv, "getenv"));
}

static const PlatformModule fileio_module = {
    .name = "file-io",
    .create = fileio_create,
    .destroy = fileio_destroy,
    .init = fileio_init,
    .shutdown = fileio_shutdown,
    .register_bindings = fileio_register_bindings,
};

/* ============================ REGISTRY ============================ */

/* Forward declarations for module interfaces defined in other files. */
extern const PlatformModule *renderer_module_interface(void);

/* Built at runtime because module_interface() are functions, not constants. */
static const PlatformModule *all_modules[16];
static int all_modules_count = 0;
static int registry_initialized = 0;

static void registry_init(void) {
    if (registry_initialized) return;
    all_modules[0] = &fileio_module;
    all_modules[1] = renderer_module_interface();
    all_modules_count = 2;
    registry_initialized = 1;
}

size_t platform_module_count(void) {
    registry_init();
    return (size_t)all_modules_count;
}

const PlatformModule *platform_module_at(size_t index) {
    registry_init();
    if (index >= (size_t)all_modules_count) return NULL;
    return all_modules[index];
}

void *platform_module_backend_by_name(const struct GameContext *ctx, const char *name) {
    if (!ctx || !name) return NULL;
    for (int i = 0; i < ctx->module_count; i++) {
        if (ctx->modules[i].module && ctx->modules[i].module->name &&
            strcmp(ctx->modules[i].module->name, name) == 0) {
            return ctx->modules[i].backend;
        }
    }
    return NULL;
}
