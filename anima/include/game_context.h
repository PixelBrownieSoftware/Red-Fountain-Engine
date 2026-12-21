#ifndef GAME_CONTEXT_H
#define GAME_CONTEXT_H

#include "platform_module.h"
#include "platform_driver.h"
#include "input_manager.h"
#include "io_system.h"
#include "lisp.h"
#include "project.h"

/*
 * GAME_CONTEXT.H
 *
 * Shared game state. Owned by anima/src/main.c. Platform modules (renderer,
 * renderer, file-io, etc.) are stored as opaque backend pointers behind their
 * PlatformModule vtable. main.c knows nothing about individual modules.
 */

typedef struct {
    void *backend;                 /* module-specific backend state (or NULL) */
    const PlatformModule *module;  /* vtable for this backend */
} LoadedModule;

typedef struct GameContext {
    IOSystem *io;
    Platform *platform;
    InputState input;
    lisp_env *game_env;
    
    LoadedModule modules[16];
    int module_count;
    
    char game_file[PROJECT_PATH_MAX];
    char project_root[PROJECT_PATH_MAX];
    char project_id[128];
    char project_title[256];
    char project_manifest[PROJECT_PATH_MAX];
    int project_save_schema;
    bool project_pinned;
    char project_watched[PROJECT_FILES_MAX][PROJECT_PATH_MAX];
    int project_watched_count;
    bool running;
    uint32_t rng_state;
    uint32_t step_us;
    uint64_t simulation_time_us;
} GameContext;

void game_destroy(GameContext *ctx);

#endif // GAME_CONTEXT_H
