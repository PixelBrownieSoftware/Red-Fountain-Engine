#include "renderer_2d.h"
#include "render_driver.h"
#include "game_context.h"
#include "platform_module.h"
#include "lisp.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/*
 * RENDERER_BINDINGS.C
 *
 * Minimal REAL builtins for the 2D renderer. Looks up the renderer backend by
 * name through the platform module registry.
 *
 * Camera transforms (translation, rotation, zoom) are pure math and belong in
 * REAL — they are NOT in C. C only draws at screen-space coordinates.
 *
 * Text rendering uses an embedded 8x8 bitmap font (no SDL3_ttf dependency).
 * The font is uploaded to a texture at first use; draw-text draws each
 * character as a textured quad. All SDL types stay inside renderer_2d.c.
 */

static RenderDevice *renderer_from_env(lisp_env *env) {
    if (!env) return NULL;
    GameContext *ctx = lisp_env_host_data(env);
    return platform_module_backend_by_name(ctx, "renderer");
}

static uint8_t number_to_u8_val(double d) {
    if (d < 0) return 0;
    if (d > 255) return 255;
    return (uint8_t)d;
}

static lisp_value *number_list(const double *numbers, size_t count) {
    lisp_value *list = lisp_nil(), *tail = NULL;
    lisp_gc_pause();
    for (size_t i = 0; i < count; i++) {
        lisp_value *number = lisp_number(numbers[i]);
        lisp_value *cell = lisp_cons(number, lisp_nil());
        lisp_release(&number);
        if (tail) tail->data.cons.cdr = cell;
        else list = cell;
        tail = cell;
    }
    lisp_gc_resume();
    return list;
}

/* ============================ TEXT RENDERING ============================ */

static lisp_value *builtin_renderer_draw_text(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-draw-text: no renderer"); return lisp_nil(); }

    /* (draw-text text x y [r g b a scale]) */
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING) {
        lisp_transaction_error("renderer-draw-text expects (text x y [r g b a scale])");
        return lisp_nil();
    }

    const char *text = args->data.cons.car->data.string;
    lisp_value *cur = args->data.cons.cdr;

    double x = 0, y = 0;
    if (cur && cur->type == LISP_CONS) {
        x = cur->data.cons.car->data.number;
        cur = cur->data.cons.cdr;
    }
    if (cur && cur->type == LISP_CONS) {
        y = cur->data.cons.car->data.number;
        cur = cur->data.cons.cdr;
    }

    uint8_t red = 255, green = 255, blue = 255, alpha = 255;
    if (cur && cur->type == LISP_CONS) {
        red = number_to_u8_val(cur->data.cons.car->data.number);
        cur = cur->data.cons.cdr;
    }
    if (cur && cur->type == LISP_CONS) {
        green = number_to_u8_val(cur->data.cons.car->data.number);
        cur = cur->data.cons.cdr;
    }
    if (cur && cur->type == LISP_CONS) {
        blue = number_to_u8_val(cur->data.cons.car->data.number);
        cur = cur->data.cons.cdr;
    }
    if (cur && cur->type == LISP_CONS) {
        alpha = number_to_u8_val(cur->data.cons.car->data.number);
        cur = cur->data.cons.cdr;
    }

    double scale = 1.0;
    if (cur && cur->type == LISP_CONS) {
        scale = cur->data.cons.car->data.number;
    }

    return lisp_bool(render_device_draw_text(r, text,
                                             (float)x, (float)y,
                                             red, green, blue, alpha,
                                             (float)scale));
}

/* ============================ TEXT MEASUREMENT ============================ */

/* (measure-text text [scale]) -> (width height) in pixels */
static lisp_value *builtin_measure_text(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("measure-text: no renderer"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING) {
        lisp_transaction_error("measure-text expects (text [scale])");
        return lisp_nil();
    }
    const char *text = args->data.cons.car->data.string;
    double scale = 1.0;
    if (args->data.cons.cdr->type == LISP_CONS)
        scale = args->data.cons.cdr->data.cons.car->data.number;
    float w = 0, h = 0;
    if (!render_device_measure_text(r, text, (float)scale, &w, &h)) return lisp_nil();
    double dimensions[] = {w, h};
    return number_list(dimensions, 2);
}

/* ============================ MOUSE POSITION ============================ */

static lisp_value *builtin_renderer_mouse_pos(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-mouse-pos: no renderer"); return lisp_nil(); }
    int mx = 0, my = 0;
    if (!render_device_mouse_pos(r, &mx, &my)) return lisp_nil();
    double position[] = {mx, my};
    return number_list(position, 2);
}

/* ============================ CURSOR ============================ */

static lisp_value *builtin_renderer_set_cursor(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) {
        lisp_transaction_error("renderer-set-cursor: no renderer");
        return lisp_bool(false);
    }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("renderer-set-cursor expects one cursor name string");
        return lisp_bool(false);
    }
    const char *name = args->data.cons.car->data.string;
    Renderer2DCursor cursor;
    if (strcmp(name, "default") == 0) cursor = RENDERER2D_CURSOR_DEFAULT;
    else if (strcmp(name, "ew-resize") == 0 || strcmp(name, "resize-ew") == 0)
        cursor = RENDERER2D_CURSOR_EW_RESIZE;
    else if (strcmp(name, "ns-resize") == 0 || strcmp(name, "resize-ns") == 0)
        cursor = RENDERER2D_CURSOR_NS_RESIZE;
    else if (strcmp(name, "nwse-resize") == 0 || strcmp(name, "resize-nwse") == 0)
        cursor = RENDERER2D_CURSOR_NWSE_RESIZE;
    else if (strcmp(name, "nesw-resize") == 0 || strcmp(name, "resize-nesw") == 0)
        cursor = RENDERER2D_CURSOR_NESW_RESIZE;
    else if (strcmp(name, "move") == 0) cursor = RENDERER2D_CURSOR_MOVE;
    else {
        lisp_transaction_error("renderer-set-cursor: unknown cursor name");
        return lisp_bool(false);
    }
    return lisp_bool(render_device_set_cursor(r, (int)cursor));
}

/* ============================ EXISTING BUILTINS ============================ */

static lisp_value *builtin_renderer_available(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *device = renderer_from_env(env);
    if (device) return lisp_bool(render_device_available(device));
    return lisp_bool(false);
}

static lisp_value *builtin_renderer_init(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) {
        lisp_transaction_error("renderer-init: no renderer backend available");
        return lisp_nil();
    }
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("renderer-init expects (width height title)");
        return lisp_nil();
    }
    int width = (int)args->data.cons.car->data.number;
    lisp_value *rest = args->data.cons.cdr;
    int height = (int)rest->data.cons.car->data.number;
    lisp_value *title_val = rest->data.cons.cdr->data.cons.car;
    if (title_val->type != LISP_STRING) {
        lisp_transaction_error("renderer-init: title must be a string");
        return lisp_nil();
    }
    if (!render_device_init(r, width, height, title_val->data.string)) {
        lisp_transaction_error("renderer-init: backend initialization failed");
        return lisp_nil();
    }
    return lisp_bool(true);
}

static lisp_value *builtin_renderer_shutdown(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) return lisp_nil();
    render_device_shutdown(r);
    return lisp_nil();
}

static lisp_value *builtin_renderer_begin_frame(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-begin-frame: no renderer"); return lisp_nil(); }
    return lisp_bool(render_device_begin_frame(r));
}

static lisp_value *builtin_renderer_end_frame(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-end-frame: no renderer"); return lisp_nil(); }
    return lisp_bool(render_device_end_frame(r));
}

static lisp_value *builtin_renderer_present(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-present: no renderer"); return lisp_nil(); }
    return lisp_bool(render_device_present(r));
}

static lisp_value *builtin_display_submit(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("display-submit: no renderer"); return lisp_nil(); }
    return lisp_bool(render_device_submit(r));
}

static lisp_value *builtin_renderer_clear(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-clear: no renderer"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("renderer-clear expects (r g b a)");
        return lisp_nil();
    }
    lisp_value *r_val = args->data.cons.car;
    lisp_value *g_val = args->data.cons.cdr->data.cons.car;
    lisp_value *b_val = args->data.cons.cdr->data.cons.cdr->data.cons.car;
    lisp_value *a_val = args->data.cons.cdr->data.cons.cdr->data.cons.cdr->data.cons.car;
    if (r_val->type != LISP_NUMBER || g_val->type != LISP_NUMBER ||
        b_val->type != LISP_NUMBER || a_val->type != LISP_NUMBER) {
        lisp_transaction_error("renderer-clear: all arguments must be numbers");
        return lisp_nil();
    }
    return lisp_bool(render_device_clear(r,
        number_to_u8_val(r_val->data.number), number_to_u8_val(g_val->data.number),
        number_to_u8_val(b_val->data.number), number_to_u8_val(a_val->data.number)));
}

static lisp_value *builtin_renderer_load_texture(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-load-texture: no renderer"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("renderer-load-texture expects exactly one string path");
        return lisp_nil();
    }
    uint32_t handle = render_device_load_texture(r, args->data.cons.car->data.string);
    if (handle == RENDERER2D_TEXTURE_INVALID) return lisp_nil();
    return lisp_number((double)handle);
}

static lisp_value *builtin_renderer_gradient_atlas(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-gradient-atlas: no renderer"); return lisp_nil(); }
    uint32_t handle = render_device_gradient_atlas(r);
    if (handle == RENDERER2D_TEXTURE_INVALID) return lisp_nil();
    return lisp_number((double)handle);
}

static lisp_value *builtin_renderer_load_palette_texture(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-load-palette-texture: no renderer"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("renderer-load-palette-texture expects (path swaps)");
        return lisp_nil();
    }
    RenderColorSwap swaps[64];
    unsigned int count = 0;
    lisp_value *entries = args->data.cons.cdr->data.cons.car;
    while (entries->type == LISP_CONS) {
        if (count == 64) {
            lisp_transaction_error("renderer-load-palette-texture: maximum 64 swaps");
            return lisp_nil();
        }
        lisp_value *entry = entries->data.cons.car;
        uint8_t values[6];
        for (int i = 0; i < 6; i++) {
            if (entry->type != LISP_CONS || entry->data.cons.car->type != LISP_NUMBER) {
                lisp_transaction_error("palette swap must contain six integers from 0 to 255");
                return lisp_nil();
            }
            double value = entry->data.cons.car->data.number;
            if (!isfinite(value) || value < 0 || value > 255 || floor(value) != value) {
                lisp_transaction_error("palette swap must contain six integers from 0 to 255");
                return lisp_nil();
            }
            values[i] = (uint8_t)value;
            entry = entry->data.cons.cdr;
        }
        if (entry->type != LISP_NIL) {
            lisp_transaction_error("palette swap must contain exactly six integers");
            return lisp_nil();
        }
        memcpy(swaps[count].from, values, 3);
        memcpy(swaps[count].to, values + 3, 3);
        count++;
        entries = entries->data.cons.cdr;
    }
    if (entries->type != LISP_NIL) {
        lisp_transaction_error("renderer-load-palette-texture: swaps must be a list");
        return lisp_nil();
    }
    uint32_t handle = render_device_load_palette_texture(
        r, args->data.cons.car->data.string, swaps, count);
    return handle == RENDERER2D_TEXTURE_INVALID ? lisp_nil() : lisp_number((double)handle);
}

static lisp_value *builtin_renderer_draw_texture_region(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-draw-texture-region: no renderer"); return lisp_nil(); }
    double values[9];
    lisp_value *cur = args;
    for (int i = 0; i < 9; i++) {
        if (cur->type != LISP_CONS || cur->data.cons.car->type != LISP_NUMBER ||
            !isfinite(cur->data.cons.car->data.number)) {
            lisp_transaction_error("renderer-draw-texture-region expects nine finite numbers");
            return lisp_nil();
        }
        values[i] = cur->data.cons.car->data.number;
        cur = cur->data.cons.cdr;
    }
    bool flip_x = false, flip_y = false;
    double rotation = 0;
    if (cur->type == LISP_CONS && cur->data.cons.car->type == LISP_BOOL) {
        if (cur->data.cons.cdr->type != LISP_CONS ||
            cur->data.cons.cdr->data.cons.car->type != LISP_BOOL) {
            lisp_transaction_error("renderer-draw-texture-region expects two optional flip booleans");
            return lisp_nil();
        }
        flip_x = cur->data.cons.car->data.boolean;
        flip_y = cur->data.cons.cdr->data.cons.car->data.boolean;
        cur = cur->data.cons.cdr->data.cons.cdr;
    }
    if (cur->type == LISP_CONS) {
        if (cur->data.cons.car->type != LISP_NUMBER ||
            !isfinite(cur->data.cons.car->data.number) ||
            fabs(cur->data.cons.car->data.number) > FLT_MAX) {
            lisp_transaction_error("renderer-draw-texture-region rotation must be a finite number");
            return lisp_nil();
        }
        rotation = cur->data.cons.car->data.number;
        cur = cur->data.cons.cdr;
    }
    if (cur->type != LISP_NIL || values[0] < 1 || values[0] > UINT32_MAX ||
        floor(values[0]) != values[0]) {
        lisp_transaction_error("renderer-draw-texture-region: invalid arguments");
        return lisp_nil();
    }
    uint32_t texture = (uint32_t)values[0];
    int texture_width = 0, texture_height = 0;
    if (values[1] < 0 || values[2] < 0 || values[3] <= 0 || values[4] <= 0 ||
        values[7] <= 0 || values[8] <= 0 ||
        !render_device_texture_valid(r, texture) ||
        !render_device_texture_size(r, texture, &texture_width, &texture_height) ||
        values[1] + values[3] > (double)texture_width ||
        values[2] + values[4] > (double)texture_height)
        return lisp_bool(false);
    return lisp_bool(render_device_draw_texture_region(r, texture,
        (float)values[1], (float)values[2], (float)values[3], (float)values[4],
        (float)values[5], (float)values[6], (float)values[7], (float)values[8],
        flip_x, flip_y, (float)rotation));
}

static lisp_value *builtin_renderer_image_size(lisp_env *env, lisp_value *args) {
    if (!renderer_from_env(env)) {
        lisp_transaction_error("renderer-image-size: no renderer");
        return lisp_nil();
    }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("renderer-image-size expects one path");
        return lisp_nil();
    }
    int width, height;
    if (!renderer_2d_image_size(args->data.cons.car->data.string, &width, &height)) {
        lisp_transaction_error("renderer-image-size could not read image");
        return lisp_nil();
    }
    double dimensions[] = {width, height};
    return number_list(dimensions, 2);
}

static lisp_value *builtin_renderer_image_pixel(lisp_env *env, lisp_value *args) {
    if (!renderer_from_env(env)) {
        lisp_transaction_error("renderer-image-pixel: no renderer");
        return lisp_nil();
    }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.cdr->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("renderer-image-pixel expects (path x y)");
        return lisp_nil();
    }
    double x = args->data.cons.cdr->data.cons.car->data.number;
    double y = args->data.cons.cdr->data.cons.cdr->data.cons.car->data.number;
    if (!isfinite(x) || !isfinite(y) || x < 0 || y < 0 ||
        x > INT32_MAX || y > INT32_MAX || floor(x) != x || floor(y) != y) {
        lisp_transaction_error("renderer-image-pixel coordinates must be nonnegative integers");
        return lisp_nil();
    }
    uint8_t rgba[4];
    if (!renderer_2d_image_pixel(args->data.cons.car->data.string, (int)x, (int)y, rgba)) {
        lisp_transaction_error("renderer-image-pixel could not read image pixel");
        return lisp_nil();
    }
    double channels[] = {rgba[0], rgba[1], rgba[2], rgba[3]};
    return number_list(channels, 4);
}

static lisp_value *builtin_renderer_free_texture(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-free-texture: no renderer"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("renderer-free-texture expects exactly one number handle");
        return lisp_nil();
    }
    render_device_free_texture(r, (uint32_t)args->data.cons.car->data.number);
    return lisp_nil();
}

static lisp_value *builtin_renderer_draw_texture(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-draw-texture: no renderer"); return lisp_nil(); }

    if (args->type != LISP_CONS) {
        lisp_transaction_error("renderer-draw-texture expects (texture x y w h [rotation scale-x scale-y])");
        return lisp_nil();
    }

    for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr) {
        if (p->data.cons.car->type != LISP_NUMBER) {
            lisp_transaction_error("renderer-draw-texture: all arguments must be numbers");
            return lisp_nil();
        }
    }

    lisp_value *cur = args;
    double texture = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double x = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double y = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double w = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double h = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;

    double rotation = 0.0, scale_x = 1.0, scale_y = 1.0;
    if (cur->type == LISP_CONS) {
        rotation = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    }
    if (cur->type == LISP_CONS) {
        scale_x = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    }
    if (cur->type == LISP_CONS) {
        scale_y = cur->data.cons.car->data.number;
    }

    if (!render_device_texture_valid(r, (uint32_t)texture))
        return lisp_bool(false);
    return lisp_bool(render_device_draw_texture(r,
        (uint32_t)texture, (float)x, (float)y, (float)w, (float)h,
        (float)rotation, (float)scale_x, (float)scale_y));
}

static lisp_value *builtin_renderer_draw_rect(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-draw-rect: no renderer"); return lisp_nil(); }

    /* (rect x y w h r g b a [filled]) */
    if (args->type != LISP_CONS) {
        lisp_transaction_error("renderer-draw-rect expects (x y w h r g b a [filled])");
        return lisp_nil();
    }

    for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr) {
        if (p->data.cons.car->type != LISP_NUMBER) {
            lisp_transaction_error("renderer-draw-rect: all arguments must be numbers");
            return lisp_nil();
        }
    }

    lisp_value *cur = args;
    double x = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double y = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double w = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double h = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double red = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double green = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double blue = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double alpha = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    bool filled = true;
    if (cur->type == LISP_CONS) filled = (cur->data.cons.car->data.number != 0);

    return lisp_bool(render_device_draw_rect(r,
        (float)x, (float)y, (float)w, (float)h,
        number_to_u8_val(red), number_to_u8_val(green),
        number_to_u8_val(blue), number_to_u8_val(alpha), filled));
}

static lisp_value *builtin_renderer_draw_line(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-draw-line: no renderer"); return lisp_nil(); }

    /* (renderer-draw-line x1 y1 x2 y2 r g b a [thickness]) */
    int count = 0;
    for (lisp_value *p = args; p->type == LISP_CONS; p = p->data.cons.cdr) {
        count++;
        if (p->data.cons.car->type != LISP_NUMBER) {
            lisp_transaction_error("renderer-draw-line: all arguments must be numbers");
            return lisp_nil();
        }
    }
    if (count != 8 && count != 9) {
        lisp_transaction_error(
            "renderer-draw-line expects (x1 y1 x2 y2 r g b a [thickness])");
        return lisp_nil();
    }

    lisp_value *cur = args;
    double x1 = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double y1 = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double x2 = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double y2 = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double red = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double green = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double blue = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double alpha = cur->data.cons.car->data.number; cur = cur->data.cons.cdr;
    double thickness = 1.0;
    if (cur->type == LISP_CONS) thickness = cur->data.cons.car->data.number;

    if (!isfinite(thickness) || thickness <= 0.0 || thickness > 256.0) {
        lisp_transaction_error("renderer-draw-line: thickness must be 0..256");
        return lisp_nil();
    }

    return lisp_bool(render_device_draw_line(r,
        (float)x1, (float)y1, (float)x2, (float)y2, (float)thickness,
        number_to_u8_val(red), number_to_u8_val(green),
        number_to_u8_val(blue), number_to_u8_val(alpha)));
}

static lisp_value *builtin_draw_push_clip(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("draw-push-clip: no renderer"); return lisp_nil(); }
    lisp_value *cur = args;
    double v[4] = {0};
    for (int i = 0; i < 4; i++) {
        if (cur->type != LISP_CONS || cur->data.cons.car->type != LISP_NUMBER) {
            lisp_transaction_error("draw-push-clip expects (x y width height)");
            return lisp_nil();
        }
        v[i] = cur->data.cons.car->data.number;
        cur = cur->data.cons.cdr;
    }
    if (cur->type != LISP_NIL) {
        lisp_transaction_error("draw-push-clip expects (x y width height)");
        return lisp_nil();
    }
    if (v[2] <= 0 || v[3] <= 0) {
        lisp_transaction_error("draw-push-clip width and height must be positive");
        return lisp_nil();
    }
    return lisp_bool(render_device_push_clip(r, (float)v[0], (float)v[1],
                                               (float)v[2], (float)v[3]));
}

static lisp_value *builtin_draw_pop_clip(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("draw-pop-clip: no renderer"); return lisp_nil(); }
    return lisp_bool(render_device_pop_clip(r));
}

static lisp_value *builtin_draw_push_transform(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("draw-push-transform: no renderer"); return lisp_nil(); }
    double v[5] = {0, 0, 0, 1, 1};
    lisp_value *cur = args;
    int count = 0;
    while (cur->type == LISP_CONS && count < 5) {
        if (cur->data.cons.car->type != LISP_NUMBER) {
            lisp_transaction_error("draw-push-transform expects numbers");
            return lisp_nil();
        }
        v[count++] = cur->data.cons.car->data.number;
        cur = cur->data.cons.cdr;
    }
    if (count < 2 || cur->type != LISP_NIL) {
        lisp_transaction_error("draw-push-transform expects (tx ty [rotation [scale-x [scale-y]]])");
        return lisp_nil();
    }
    return lisp_bool(render_device_push_transform(r, (float)v[0], (float)v[1],
                                                   (float)v[2], (float)v[3],
                                                   (float)v[4]));
}

static lisp_value *builtin_draw_pop_transform(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("draw-pop-transform: no renderer"); return lisp_nil(); }
    return lisp_bool(render_device_pop_transform(r));
}

static lisp_value *builtin_renderer_size(lisp_env *env, lisp_value *args) {
    (void)args;
    RenderDevice *r = renderer_from_env(env);
    if (!r) { lisp_transaction_error("renderer-size: no renderer"); return lisp_nil(); }
    int w = 0, h = 0;
    render_device_get_size(r, &w, &h);
    double dimensions[] = {w, h};
    return number_list(dimensions, 2);
}

static lisp_value *builtin_renderer_set_size(lisp_env *env, lisp_value *args) {
    RenderDevice *r = renderer_from_env(env);
    if (!r) {
        lisp_transaction_error("renderer-set-size: no renderer");
        return lisp_bool(false);
    }
    if (args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("renderer-set-size expects integer width and height");
        return lisp_bool(false);
    }

    double width = args->data.cons.car->data.number;
    double height = args->data.cons.cdr->data.cons.car->data.number;
    if (width < 320 || width > 7680 || height < 240 || height > 4320 ||
        width != (int)width || height != (int)height) {
        lisp_transaction_error("renderer-set-size dimensions must be bounded integers");
        return lisp_bool(false);
    }
    return lisp_bool(render_device_set_size(r, (int)width, (int)height));
}

void renderer_bindings_register(lisp_env *env) {
    if (!env) return;
    lisp_env_define(env, "renderer-available?", lisp_builtin(builtin_renderer_available, "renderer-available?"));
    lisp_env_define(env, "renderer-init", lisp_builtin(builtin_renderer_init, "renderer-init"));
    lisp_env_define(env, "renderer-shutdown", lisp_builtin(builtin_renderer_shutdown, "renderer-shutdown"));
    lisp_env_define(env, "renderer-begin-frame", lisp_builtin(builtin_renderer_begin_frame, "renderer-begin-frame"));
    lisp_env_define(env, "renderer-end-frame", lisp_builtin(builtin_renderer_end_frame, "renderer-end-frame"));
    lisp_env_define(env, "renderer-present", lisp_builtin(builtin_renderer_present, "renderer-present"));
    lisp_env_define(env, "renderer-clear", lisp_builtin(builtin_renderer_clear, "renderer-clear"));
    lisp_env_define(env, "renderer-load-texture", lisp_builtin(builtin_renderer_load_texture, "renderer-load-texture"));
    lisp_env_define(env, "renderer-gradient-atlas", lisp_builtin(builtin_renderer_gradient_atlas, "renderer-gradient-atlas"));
    lisp_env_define(env, "renderer-load-palette-texture", lisp_builtin(builtin_renderer_load_palette_texture, "renderer-load-palette-texture"));
    lisp_env_define(env, "renderer-draw-texture-region", lisp_builtin(builtin_renderer_draw_texture_region, "renderer-draw-texture-region"));
    lisp_env_define(env, "renderer-image-pixel", lisp_builtin(builtin_renderer_image_pixel, "renderer-image-pixel"));
    lisp_env_define(env, "renderer-image-size", lisp_builtin(builtin_renderer_image_size, "renderer-image-size"));
    lisp_env_define(env, "renderer-free-texture", lisp_builtin(builtin_renderer_free_texture, "renderer-free-texture"));
    lisp_env_define(env, "renderer-draw-texture", lisp_builtin(builtin_renderer_draw_texture, "renderer-draw-texture"));
    lisp_env_define(env, "renderer-draw-rect", lisp_builtin(builtin_renderer_draw_rect, "renderer-draw-rect"));
    lisp_env_define(env, "renderer-draw-line", lisp_builtin(builtin_renderer_draw_line, "renderer-draw-line"));
    lisp_env_define(env, "renderer-draw-text", lisp_builtin(builtin_renderer_draw_text, "renderer-draw-text"));
    lisp_env_define(env, "renderer-mouse-pos", lisp_builtin(builtin_renderer_mouse_pos, "renderer-mouse-pos"));
    lisp_env_define(env, "renderer-set-cursor", lisp_builtin(builtin_renderer_set_cursor, "renderer-set-cursor"));
    lisp_env_define(env, "renderer-size", lisp_builtin(builtin_renderer_size, "renderer-size"));
    lisp_env_define(env, "renderer-set-size",
                    lisp_builtin(builtin_renderer_set_size, "renderer-set-size"));
    lisp_env_define(env, "measure-text", lisp_builtin(builtin_measure_text, "measure-text"));

    /* Renderer-agnostic generic aliases for the Arbiter draw/driver protocol. */
    lisp_env_define(env, "display-available?",
                    lisp_builtin(builtin_renderer_available, "display-available?"));
    lisp_env_define(env, "display-init",
                    lisp_builtin(builtin_renderer_init, "display-init"));
    lisp_env_define(env, "display-shutdown",
                    lisp_builtin(builtin_renderer_shutdown, "display-shutdown"));
    lisp_env_define(env, "display-begin-frame",
                    lisp_builtin(builtin_renderer_begin_frame, "display-begin-frame"));
    lisp_env_define(env, "display-end-frame",
                    lisp_builtin(builtin_renderer_end_frame, "display-end-frame"));
    lisp_env_define(env, "display-present",
                    lisp_builtin(builtin_renderer_present, "display-present"));
    lisp_env_define(env, "draw-clear",
                    lisp_builtin(builtin_renderer_clear, "draw-clear"));
    lisp_env_define(env, "draw-rect",
                    lisp_builtin(builtin_renderer_draw_rect, "draw-rect"));
    lisp_env_define(env, "draw-line",
                    lisp_builtin(builtin_renderer_draw_line, "draw-line"));
    lisp_env_define(env, "draw-text",
                    lisp_builtin(builtin_renderer_draw_text, "draw-text"));
    lisp_env_define(env, "display-submit",
                    lisp_builtin(builtin_display_submit, "display-submit"));
    lisp_env_define(env, "draw-texture",
                    lisp_builtin(builtin_renderer_draw_texture, "draw-texture"));
    lisp_env_define(env, "draw-texture-region",
                    lisp_builtin(builtin_renderer_draw_texture_region,
                                 "draw-texture-region"));
    lisp_env_define(env, "draw-push-clip",
                    lisp_builtin(builtin_draw_push_clip, "draw-push-clip"));
    lisp_env_define(env, "draw-pop-clip",
                    lisp_builtin(builtin_draw_pop_clip, "draw-pop-clip"));
    lisp_env_define(env, "draw-push-transform",
                    lisp_builtin(builtin_draw_push_transform, "draw-push-transform"));
    lisp_env_define(env, "draw-pop-transform",
                    lisp_builtin(builtin_draw_pop_transform, "draw-pop-transform"));
    lisp_env_define(env, "draw-image",
                    lisp_builtin(builtin_renderer_draw_texture, "draw-image"));
    lisp_env_define(env, "draw-image-region",
                    lisp_builtin(builtin_renderer_draw_texture_region,
                                 "draw-image-region"));
    lisp_env_define(env, "display-mouse-pos",
                    lisp_builtin(builtin_renderer_mouse_pos, "display-mouse-pos"));
    lisp_env_define(env, "display-set-cursor",
                    lisp_builtin(builtin_renderer_set_cursor, "display-set-cursor"));
    lisp_env_define(env, "display-size",
                    lisp_builtin(builtin_renderer_size, "display-size"));
    lisp_env_define(env, "display-set-size",
                    lisp_builtin(builtin_renderer_set_size, "display-set-size"));
    lisp_env_define(env, "display-load-texture",
                    lisp_builtin(builtin_renderer_load_texture, "display-load-texture"));
    lisp_env_define(env, "display-load-palette-texture",
                    lisp_builtin(builtin_renderer_load_palette_texture,
                                 "display-load-palette-texture"));
    lisp_env_define(env, "display-gradient-atlas",
                    lisp_builtin(builtin_renderer_gradient_atlas,
                                 "display-gradient-atlas"));
    lisp_env_define(env, "display-free-texture",
                    lisp_builtin(builtin_renderer_free_texture,
                                 "display-free-texture"));
    lisp_env_define(env, "display-image-size",
                    lisp_builtin(builtin_renderer_image_size, "display-image-size"));
    lisp_env_define(env, "display-image-pixel",
                    lisp_builtin(builtin_renderer_image_pixel, "display-image-pixel"));
}
