#ifndef PLATFORM_MODULE_H
#define PLATFORM_MODULE_H

#include <stdbool.h>
#include <stddef.h>

struct lisp_env;
struct GameContext;

typedef struct PlatformModule PlatformModule;

/*
 * PLATFORM_MODULE.H
 *
 * Vtable interface for pluggable platform modules (renderer, file-io,
 * physics, networking, etc.). main.c knows nothing about individual modules;
 * it only iterates the registry and calls vtable functions.
 *
 * Each module (renderer, file-io, etc.) implements this vtable and is listed in
 * platform_modules.c. Config (engine.real) selects which modules are active.
 */

struct PlatformModule {
    const char *name;          /* e.g. "renderer", "file-io" */

    /* Allocate backend state. Returns NULL if the module cannot be created
     * (e.g. SDL3 not compiled in). */
    void *(*create)(void);

    /* Free backend state. */
    void (*destroy)(void **backend);

    /* Initialize the backend (open SDL device, etc.). Return false on
     * failure; main.c will destroy and skip the module. */
    bool (*init)(void *backend, struct GameContext *ctx);

    /* Shut down the backend. */
    void (*shutdown)(void *backend, struct GameContext *ctx);

    /* Register this module's REAL builtins into the Lisp environment. */
    void (*register_bindings)(void *backend, struct lisp_env *env);

    /* Prepare a frame before REAL render runs (begin frame, clear). Optional. */
    void (*frame_begin)(void *backend);

    /* Draw module-owned content between frame_begin and frame_end. Optional. */
    void (*render)(void *backend);

    /* Finish a frame after REAL render runs (end frame, present). Optional. */
    void (*frame_end)(void *backend);
};

/* Registry: returns the module at index, and total count. */
const PlatformModule *platform_module_at(size_t index);
size_t platform_module_count(void);

/* Look up a loaded backend by module name. Returns NULL if not loaded. */
void *platform_module_backend_by_name(const struct GameContext *ctx, const char *name);

#endif // PLATFORM_MODULE_H
