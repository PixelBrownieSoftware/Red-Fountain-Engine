#include "platform_module.h"
#include "render_driver.h"
#include "platform_driver.h"
#include "game_context.h"
#include "lisp.h"
#include "reload.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

extern void renderer_bindings_register(lisp_env *env);

static int display_config_number(lisp_value *config, const char *key,
                                 int fallback, int minimum, int maximum) {
    if (!config || config->type != LISP_CONS) return fallback;
    for (lisp_value *cur = config; cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *entry = cur->data.cons.car;
        if (entry->type != LISP_CONS || entry->data.cons.car->type != LISP_SYMBOL ||
            strcmp(entry->data.cons.car->data.symbol, key) != 0)
            continue;
        lisp_value *values = entry->data.cons.cdr;
        if (values->type != LISP_CONS ||
            values->data.cons.car->type != LISP_NUMBER ||
            values->data.cons.cdr->type != LISP_NIL)
            return fallback;
        double value = values->data.cons.car->data.number;
        if (value < minimum || value > maximum || value != (int)value)
            return fallback;
        return (int)value;
    }
    return fallback;
}

/*
 * PLATFORM_MODULE_RENDERER.C
 *
 * Wraps the 2D renderer as a pluggable PlatformModule. main.c never calls
 * renderer_2d_* directly; it goes through this vtable.
 */

static void renderer_destroy(void **backend) {
    if (backend && *backend) {
        RenderDevice *device = *backend;
        render_device_destroy(&device);
        *backend = NULL;
    }
}

static bool renderer_init(void **backend, struct GameContext *ctx) {
    if (!backend || !ctx || !ctx->platform) return false;

    /* Read window config from engine-config (passive S-expression data). */
    lisp_env *env = ctx->game_env;
    lisp_value *config = lisp_env_lookup(env, "engine-config");
    int width = 1280, height = 720;
    const char *title = "RedenFountain";

    if (config && config->type == LISP_CONS) {
        for (lisp_value *cur = config; cur->type == LISP_CONS;
             cur = cur->data.cons.cdr) {
            lisp_value *entry = cur->data.cons.car;
            if (entry->type == LISP_CONS &&
                entry->data.cons.car->type == LISP_SYMBOL &&
                strcmp(entry->data.cons.car->data.symbol, "window") == 0) {
                lisp_value *vals = entry->data.cons.cdr;
                for (lisp_value *v2 = vals; v2->type == LISP_CONS;
                     v2 = v2->data.cons.cdr) {
                    lisp_value *e2 = v2->data.cons.car;
                    if (e2->type == LISP_CONS &&
                        e2->data.cons.car->type == LISP_SYMBOL) {
                        if (strcmp(e2->data.cons.car->data.symbol, "title") == 0) {
                            lisp_value *t = e2->data.cons.cdr->data.cons.car;
                            if (t->type == LISP_STRING) title = t->data.string;
                        } else if (strcmp(e2->data.cons.car->data.symbol, "width") == 0) {
                            lisp_value *w = e2->data.cons.cdr->data.cons.car;
                            if (w->type == LISP_NUMBER) width = (int)w->data.number;
                        } else if (strcmp(e2->data.cons.car->data.symbol, "height") == 0) {
                            lisp_value *h = e2->data.cons.cdr->data.cons.car;
                            if (h->type == LISP_NUMBER) height = (int)h->data.number;
                        }
                    }
                }
            }
        }
    }

    struct stat saved_display_stat;
    if (stat("examples/config/display.real", &saved_display_stat) == 0) {
        lisp_value *saved_display =
            lisp_read_data_file("examples/config/display.real");
        if (saved_display) {
            width = display_config_number(saved_display, "width", width, 320, 7680);
            height = display_config_number(saved_display, "height", height, 240, 4320);
            lisp_release(&saved_display);
        }
    }

    if (!platform_init(ctx->platform, width, height, title)) return false;
    RenderDevice *device = platform_create_render_device(ctx->platform);
    if (!device) {
        platform_shutdown(ctx->platform);
        return false;
    }
    *backend = device;
    return true;
}

static void renderer_shutdown(void *backend, struct GameContext *ctx) {
    (void)ctx;
    RenderDevice *device = backend;
    if (device) render_device_shutdown(device);
}

static void renderer_register_bindings(void *backend, struct lisp_env *env) {
    (void)backend;
    renderer_bindings_register(env);
}

static void renderer_frame_begin(void *backend) {
    RenderDevice *device = backend;
    if (!device) return;
    render_device_begin_frame(device);
    render_device_clear(device, 20, 24, 32, 255);
}

static void renderer_frame_end(void *backend) {
    RenderDevice *device = backend;
    if (!device) return;
    render_device_end_frame(device);
    render_device_present(device);
}

static const PlatformModule renderer_module = {
    .name = "renderer",
    .init = renderer_init,
    .destroy = renderer_destroy,
    .shutdown = renderer_shutdown,
    .register_bindings = renderer_register_bindings,
    .frame_begin = renderer_frame_begin,
    .frame_end = renderer_frame_end,
};

const PlatformModule *renderer_module_interface(void) {
    return &renderer_module;
}
