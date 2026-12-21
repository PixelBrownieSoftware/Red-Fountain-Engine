#include "host_bindings.h"
#include "game_context.h"
#include "input_manager.h"
#include "io_system.h"
#include "platform_driver.h"
#include "project.h"
#include <stdint.h>
#include <string.h>

/* ============================ HOST BRIDGE ============================ */

static GameContext *host_context(lisp_env *env) {
    GameContext *ctx = env ? lisp_env_host_data(env) : NULL;
    if (!ctx) lisp_transaction_error("host bridge: no game context");
    return ctx;
}

static lisp_value *builtin_host_platform_name(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_NIL) {
        lisp_transaction_error("host-platform-name expects no arguments");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    const char *name = platform_driver_name(ctx->platform);
    return lisp_string(name ? name : "");
}

static lisp_value *builtin_host_running_p(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_NIL) {
        lisp_transaction_error("host-running? expects no arguments");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    return lisp_bool(ctx->running);
}

static lisp_value *builtin_host_poll_events(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_NIL) {
        lisp_transaction_error("host-poll-events expects no arguments");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    return lisp_bool(platform_poll_events(ctx->platform, &ctx->input));
}

static lisp_value *builtin_host_wait_events(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_NIL ||
        args->data.cons.car->type != LISP_NUMBER) {
        lisp_transaction_error("host-wait-events expects one timeout number");
        return lisp_nil();
    }
    double value = args->data.cons.car->data.number;
    if (!(value >= 0) || value > 600000 || value != (int)value) {
        lisp_transaction_error("host-wait-events timeout out of range");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    return lisp_bool(platform_wait_events(ctx->platform, &ctx->input,
                                          (uint32_t)value));
}

static bool host_render_hook(GameContext *ctx, int stage) {
    if (!ctx) return false;
    for (int i = 0; i < ctx->module_count; i++) {
        LoadedModule *lm = &ctx->modules[i];
        if (!lm->module) continue;
        if (stage == 0 && lm->module->frame_begin)
            lm->module->frame_begin(lm->backend);
        else if (stage == 1 && lm->module->render)
            lm->module->render(lm->backend);
        else if (stage == 2 && lm->module->frame_end)
            lm->module->frame_end(lm->backend);
    }
    return true;
}

static lisp_value *builtin_host_render_frame_begin(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_NIL) {
        lisp_transaction_error("host-render-frame-begin expects no arguments");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    return lisp_bool(host_render_hook(ctx, 0));
}

static lisp_value *builtin_host_render_modules(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_NIL) {
        lisp_transaction_error("host-render-modules expects no arguments");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    return lisp_bool(host_render_hook(ctx, 1));
}

static lisp_value *builtin_host_render_frame_end(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_NIL) {
        lisp_transaction_error("host-render-frame-end expects no arguments");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    return lisp_bool(host_render_hook(ctx, 2));
}

static lisp_value *builtin_host_poll_file_changes(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_NIL) {
        lisp_transaction_error("host-poll-file-changes expects no arguments");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    if (!ctx->io) return lisp_nil();
    io_poll_changes(ctx->io);
    lisp_gc_pause();
    lisp_value *result = lisp_nil();
    lisp_value *tail = NULL;
    for (uint32_t i = 0; i < ctx->io->watched_count; i++) {
        WatchedFile *watched = &ctx->io->watched_files[i];
        if (!watched->is_dirty) continue;
        watched->is_dirty = false;
        const char *path = watched->path;
        if (path[0] == '.' && path[1] == '/') path += 2;
        lisp_value *str = lisp_string(path);
        lisp_value *cell = lisp_cons(str, lisp_nil());
        lisp_release(&str);
        if (tail) tail->data.cons.cdr = cell;
        else result = cell;
        tail = cell;
    }
    lisp_gc_resume();
    return result;
}

static lisp_value *builtin_host_process_pending_launch(lisp_env *env, lisp_value *args) {
    if (args->type != LISP_NIL) {
        lisp_transaction_error("host-process-pending-launch expects no arguments");
        return lisp_nil();
    }
    GameContext *ctx = host_context(env);
    if (!ctx) return lisp_nil();
    game_process_pending_launch(ctx);
    return lisp_bool(true);
}

void host_bindings_register(lisp_env *env) {
    if (!env) return;
    lisp_env_define(env, "host-platform-name",
                    lisp_builtin(builtin_host_platform_name, "host-platform-name"));
    lisp_env_define(env, "host-running?",
                    lisp_builtin(builtin_host_running_p, "host-running?"));
    lisp_env_define(env, "host-poll-events",
                    lisp_builtin(builtin_host_poll_events, "host-poll-events"));
    lisp_env_define(env, "host-wait-events",
                    lisp_builtin(builtin_host_wait_events, "host-wait-events"));
    lisp_env_define(env, "host-render-frame-begin",
                    lisp_builtin(builtin_host_render_frame_begin, "host-render-frame-begin"));
    lisp_env_define(env, "host-render-modules",
                    lisp_builtin(builtin_host_render_modules, "host-render-modules"));
    lisp_env_define(env, "host-render-frame-end",
                    lisp_builtin(builtin_host_render_frame_end, "host-render-frame-end"));
    lisp_env_define(env, "host-poll-file-changes",
                    lisp_builtin(builtin_host_poll_file_changes, "host-poll-file-changes"));
    lisp_env_define(env, "host-process-pending-launch",
                    lisp_builtin(builtin_host_process_pending_launch,
                                 "host-process-pending-launch"));
}
