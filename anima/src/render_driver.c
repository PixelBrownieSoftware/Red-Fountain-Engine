#include "render_driver.h"
#include "renderer_2d.h"
#include "bitmap_font.h"
#include "ui_font.h"
#include "stb_image.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * RENDER_DRIVER.C
 *
 * C-side display command buffer and renderer/driver adapters.
 * REAL enqueues neutral commands; the active driver consumes the buffer at
 * frame submit/end. SDL3 lives only in the SDL adapter.
 */

/* ============================ COMMAND BUFFER ============================ */

void render_command_buffer_init(RenderCommandBuffer *buffer) {
    if (!buffer) return;
    memset(buffer, 0, sizeof(*buffer));
}

void render_command_buffer_destroy(RenderCommandBuffer *buffer) {
    if (!buffer) return;
    free(buffer->commands);
    free(buffer->text);
    memset(buffer, 0, sizeof(*buffer));
}

void render_command_buffer_clear(RenderCommandBuffer *buffer) {
    if (!buffer) return;
    buffer->count = 0;
    buffer->text_used = 0;
    if (buffer->text && buffer->text_capacity > 0) buffer->text[0] = '\0';
}

static bool render_command_buffer_reserve(RenderCommandBuffer *buffer,
                                          size_t extra) {
    if (!buffer) return false;
    if (extra > SIZE_MAX - buffer->count) return false;
    size_t needed = buffer->count + extra;
    if (needed <= buffer->capacity) return true;
    size_t capacity = buffer->capacity ? buffer->capacity : 64;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2) {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }
    if (capacity > SIZE_MAX / sizeof(RenderCommand)) return false;
    RenderCommand *commands =
        realloc(buffer->commands, capacity * sizeof(*commands));
    if (!commands) return false;
    buffer->commands = commands;
    buffer->capacity = capacity;
    return true;
}

static RenderCommand *render_command_buffer_append(RenderCommandBuffer *buffer,
                                                   RenderCommandKind kind) {
    if (!render_command_buffer_reserve(buffer, 1)) return NULL;
    RenderCommand *command = &buffer->commands[buffer->count++];
    memset(command, 0, sizeof(*command));
    command->kind = kind;
    return command;
}

static bool render_command_buffer_append_text(RenderCommandBuffer *buffer,
                                              const char *text,
                                              size_t *offset,
                                              size_t *length) {
    if (!buffer || !text || !offset || !length) return false;
    size_t text_length = strlen(text);
    if (text_length > SIZE_MAX - buffer->text_used - 1) return false;
    size_t needed = buffer->text_used + text_length + 1;
    if (needed > buffer->text_capacity) {
        size_t capacity = buffer->text_capacity ? buffer->text_capacity : 256;
        while (capacity < needed) {
            if (capacity > SIZE_MAX / 2) {
                capacity = needed;
                break;
            }
            capacity *= 2;
        }
        char *next = realloc(buffer->text, capacity);
        if (!next) return false;
        buffer->text = next;
        buffer->text_capacity = capacity;
    }
    memcpy(buffer->text + buffer->text_used, text, text_length);
    buffer->text[buffer->text_used + text_length] = '\0';
    *offset = buffer->text_used;
    *length = text_length;
    buffer->text_used = needed;
    return true;
}

const char *render_command_text(const RenderCommandBuffer *buffer,
                                const RenderCommand *command) {
    if (!buffer || !command || command->kind != RENDER_COMMAND_TEXT ||
        !buffer->text)
        return NULL;
    size_t offset = command->data.text.text_offset;
    size_t length = command->data.text.text_length;
    if (offset > buffer->text_used || length >= buffer->text_used - offset)
        return NULL;
    return buffer->text + offset;
}

bool render_command_buffer_push_clear(RenderCommandBuffer *buffer,
                                      uint8_t red, uint8_t green,
                                      uint8_t blue, uint8_t alpha) {
    RenderCommand *command =
        render_command_buffer_append(buffer, RENDER_COMMAND_CLEAR);
    if (!command) return false;
    command->data.clear.red = red;
    command->data.clear.green = green;
    command->data.clear.blue = blue;
    command->data.clear.alpha = alpha;
    return true;
}

bool render_command_buffer_push_rect(RenderCommandBuffer *buffer,
                                     float x, float y, float width, float height,
                                     uint8_t red, uint8_t green,
                                     uint8_t blue, uint8_t alpha,
                                     bool filled) {
    RenderCommand *command =
        render_command_buffer_append(buffer, RENDER_COMMAND_RECT);
    if (!command) return false;
    command->data.rect.x = x;
    command->data.rect.y = y;
    command->data.rect.width = width;
    command->data.rect.height = height;
    command->data.rect.red = red;
    command->data.rect.green = green;
    command->data.rect.blue = blue;
    command->data.rect.alpha = alpha;
    command->data.rect.filled = filled;
    return true;
}

bool render_command_buffer_push_line(RenderCommandBuffer *buffer,
                                     float x1, float y1, float x2, float y2,
                                     float thickness,
                                     uint8_t red, uint8_t green,
                                     uint8_t blue, uint8_t alpha) {
    RenderCommand *command =
        render_command_buffer_append(buffer, RENDER_COMMAND_LINE);
    if (!command) return false;
    command->data.line.x1 = x1;
    command->data.line.y1 = y1;
    command->data.line.x2 = x2;
    command->data.line.y2 = y2;
    command->data.line.thickness = thickness;
    command->data.line.red = red;
    command->data.line.green = green;
    command->data.line.blue = blue;
    command->data.line.alpha = alpha;
    return true;
}

bool render_command_buffer_push_text(RenderCommandBuffer *buffer,
                                     const char *text,
                                     float x, float y, float scale,
                                     uint8_t red, uint8_t green,
                                     uint8_t blue, uint8_t alpha) {
    if (!render_command_buffer_reserve(buffer, 1)) return false;
    size_t offset = 0, length = 0;
    if (!render_command_buffer_append_text(buffer, text, &offset, &length))
        return false;
    RenderCommand *command =
        &buffer->commands[buffer->count++];
    memset(command, 0, sizeof(*command));
    command->kind = RENDER_COMMAND_TEXT;
    command->data.text.x = x;
    command->data.text.y = y;
    command->data.text.scale = scale;
    command->data.text.red = red;
    command->data.text.green = green;
    command->data.text.blue = blue;
    command->data.text.alpha = alpha;
    command->data.text.text_offset = offset;
    command->data.text.text_length = length;
    return true;
}

bool render_command_buffer_push_texture(RenderCommandBuffer *buffer,
                                        uint32_t texture,
                                        float x, float y,
                                        float width, float height,
                                        float rotation,
                                        float scale_x, float scale_y) {
    RenderCommand *command =
        render_command_buffer_append(buffer, RENDER_COMMAND_TEXTURE);
    if (!command) return false;
    command->data.texture.texture = texture;
    command->data.texture.x = x;
    command->data.texture.y = y;
    command->data.texture.width = width;
    command->data.texture.height = height;
    command->data.texture.rotation = rotation;
    command->data.texture.scale_x = scale_x;
    command->data.texture.scale_y = scale_y;
    return true;
}

bool render_command_buffer_push_texture_region(RenderCommandBuffer *buffer,
                                               uint32_t texture,
                                               float sx, float sy,
                                               float sw, float sh,
                                               float x, float y,
                                               float width, float height,
                                               bool flip_x, bool flip_y,
                                               float rotation) {
    RenderCommand *command =
        render_command_buffer_append(buffer, RENDER_COMMAND_TEXTURE_REGION);
    if (!command) return false;
    command->data.texture_region.texture = texture;
    command->data.texture_region.sx = sx;
    command->data.texture_region.sy = sy;
    command->data.texture_region.sw = sw;
    command->data.texture_region.sh = sh;
    command->data.texture_region.x = x;
    command->data.texture_region.y = y;
    command->data.texture_region.width = width;
    command->data.texture_region.height = height;
    command->data.texture_region.flip_x = flip_x;
    command->data.texture_region.flip_y = flip_y;
    command->data.texture_region.rotation = rotation;
    return true;
}

bool render_command_buffer_push_clip(RenderCommandBuffer *buffer,
                                     float x, float y,
                                     float width, float height) {
    RenderCommand *command =
        render_command_buffer_append(buffer, RENDER_COMMAND_PUSH_CLIP);
    if (!command) return false;
    command->data.clip.x = x;
    command->data.clip.y = y;
    command->data.clip.width = width;
    command->data.clip.height = height;
    return true;
}

bool render_command_buffer_pop_clip(RenderCommandBuffer *buffer) {
    return render_command_buffer_append(buffer, RENDER_COMMAND_POP_CLIP) != NULL;
}

bool render_command_buffer_push_transform(RenderCommandBuffer *buffer,
                                          RenderTransform2D transform) {
    RenderCommand *command =
        render_command_buffer_append(buffer, RENDER_COMMAND_PUSH_TRANSFORM);
    if (!command) return false;
    command->data.transform = transform;
    return true;
}

bool render_command_buffer_pop_transform(RenderCommandBuffer *buffer) {
    return render_command_buffer_append(buffer, RENDER_COMMAND_POP_TRANSFORM) != NULL;
}

/* ============================ DEVICE ============================ */

struct RenderDevice {
    const RenderDriver *driver;
    void *state;
    RenderCommandBuffer commands;
    size_t submit_count;
};

RenderDevice *render_device_create(const RenderDriver *driver, void *state) {
    if (!driver) return NULL;
    RenderDevice *device = calloc(1, sizeof(*device));
    if (!device) return NULL;
    device->driver = driver;
    device->state = state;
    render_command_buffer_init(&device->commands);
    return device;
}

const char *render_device_driver_name(const RenderDevice *device) {
    if (!device || !device->driver || !device->driver->name) return "";
    return device->driver->name;
}

const RenderCommandBuffer *render_device_commands(const RenderDevice *device) {
    return device ? &device->commands : NULL;
}

size_t render_device_submit_count(const RenderDevice *device) {
    return device ? device->submit_count : 0;
}

bool render_device_available(const RenderDevice *device) {
    if (!device || !device->driver) return false;
    if (device->driver->available)
        return device->driver->available(device->state);
    return true;
}

bool render_device_init(RenderDevice *device, int width, int height,
                        const char *title) {
    if (!device || !device->driver) return false;
    render_command_buffer_clear(&device->commands);
    if (!device->driver->init) return true;
    return device->driver->init(device->state, width, height, title);
}

void render_device_shutdown(RenderDevice *device) {
    if (!device || !device->driver) return;
    render_command_buffer_clear(&device->commands);
    if (device->driver->shutdown) device->driver->shutdown(device->state);
}

void render_device_destroy(RenderDevice **device) {
    if (!device || !*device) return;
    RenderDevice *self = *device;
    if (self->driver && self->driver->destroy)
        self->driver->destroy(self->state);
    render_command_buffer_destroy(&self->commands);
    free(self);
    *device = NULL;
}

bool render_device_begin_frame(RenderDevice *device) {
    if (!device || !device->driver) return false;
    render_command_buffer_clear(&device->commands);
    if (device->driver->begin_frame)
        return device->driver->begin_frame(device->state);
    return true;
}

bool render_device_submit(RenderDevice *device) {
    if (!device || !device->driver) return false;
    if (!device->driver->execute) return false;
    bool ok = device->driver->execute(device->state, &device->commands);
    if (ok) device->submit_count++;
    return ok;
}

bool render_device_end_frame(RenderDevice *device) {
    if (!device || !device->driver) return false;
    bool ok = render_device_submit(device);
    if (device->driver->end_frame && !device->driver->end_frame(device->state))
        ok = false;
    return ok;
}

bool render_device_present(RenderDevice *device) {
    if (!device || !device->driver) return false;
    if (!device->driver->present) return true;
    return device->driver->present(device->state);
}

bool render_device_clear(RenderDevice *device,
                         uint8_t red, uint8_t green,
                         uint8_t blue, uint8_t alpha) {
    if (!device || !device->driver) return false;
    return render_command_buffer_push_clear(&device->commands,
                                            red, green, blue, alpha);
}

bool render_device_draw_rect(RenderDevice *device,
                             float x, float y, float width, float height,
                             uint8_t red, uint8_t green,
                             uint8_t blue, uint8_t alpha, bool filled) {
    if (!device || !device->driver) return false;
    return render_command_buffer_push_rect(&device->commands,
                                           x, y, width, height,
                                           red, green, blue, alpha, filled);
}

bool render_device_draw_line(RenderDevice *device,
                             float x1, float y1, float x2, float y2,
                             float thickness,
                             uint8_t red, uint8_t green,
                             uint8_t blue, uint8_t alpha) {
    if (!device || !device->driver) return false;
    return render_command_buffer_push_line(&device->commands,
                                           x1, y1, x2, y2, thickness,
                                           red, green, blue, alpha);
}

bool render_device_draw_text(RenderDevice *device, const char *text,
                             float x, float y,
                             uint8_t red, uint8_t green,
                             uint8_t blue, uint8_t alpha, float scale) {
    if (!device || !device->driver) return false;
    return render_command_buffer_push_text(&device->commands, text,
                                           x, y, scale,
                                           red, green, blue, alpha);
}

bool render_device_draw_texture(RenderDevice *device, uint32_t texture,
                                float x, float y, float width, float height,
                                float rotation, float scale_x, float scale_y) {
    if (!device || !device->driver) return false;
    return render_command_buffer_push_texture(&device->commands, texture,
                                              x, y, width, height,
                                              rotation, scale_x, scale_y);
}

bool render_device_draw_texture_region(RenderDevice *device, uint32_t texture,
                                       float sx, float sy, float sw, float sh,
                                       float x, float y, float width, float height,
                                       bool flip_x, bool flip_y, float rotation) {
    if (!device || !device->driver) return false;
    return render_command_buffer_push_texture_region(
        &device->commands, texture, sx, sy, sw, sh, x, y,
        width, height, flip_x, flip_y, rotation);
}

bool render_device_push_clip(RenderDevice *device, float x, float y,
                             float width, float height) {
    if (!device || !device->driver) return false;
    return render_command_buffer_push_clip(&device->commands, x, y, width, height);
}

bool render_device_pop_clip(RenderDevice *device) {
    if (!device || !device->driver) return false;
    return render_command_buffer_pop_clip(&device->commands);
}

bool render_device_push_transform(RenderDevice *device, float tx, float ty,
                                  float rotation, float scale_x, float scale_y) {
    if (!device || !device->driver) return false;
    float c = cosf(rotation);
    float sn = sinf(rotation);
    RenderTransform2D transform;
    transform.a = c * scale_x;
    transform.b = sn * scale_x;
    transform.c = -sn * scale_y;
    transform.d = c * scale_y;
    transform.e = tx;
    transform.f = ty;
    return render_command_buffer_push_transform(&device->commands, transform);
}

bool render_device_pop_transform(RenderDevice *device) {
    if (!device || !device->driver) return false;
    return render_command_buffer_pop_transform(&device->commands);
}

bool render_device_texture_valid(RenderDevice *device, uint32_t texture) {
    if (!device || !device->driver) return false;
    if (device->driver->texture_valid)
        return device->driver->texture_valid(device->state, texture);
    return true;
}

bool render_device_texture_size(RenderDevice *device, uint32_t texture,
                                int *width, int *height) {
    if (!device || !device->driver) return false;
    if (device->driver->texture_size)
        return device->driver->texture_size(device->state, texture,
                                            width, height);
    return false;
}

uint32_t render_device_load_texture(RenderDevice *device, const char *path) {
    if (!device || !device->driver || !device->driver->load_texture)
        return 0;
    return device->driver->load_texture(device->state, path);
}

uint32_t render_device_load_palette_texture(RenderDevice *device,
                                            const char *path,
                                            const RenderColorSwap *swaps,
                                            unsigned int count) {
    if (!device || !device->driver ||
        !device->driver->load_palette_texture)
        return 0;
    return device->driver->load_palette_texture(device->state, path,
                                                swaps, count);
}

uint32_t render_device_gradient_atlas(RenderDevice *device) {
    if (!device || !device->driver || !device->driver->gradient_atlas)
        return 0;
    return device->driver->gradient_atlas(device->state);
}

void render_device_free_texture(RenderDevice *device, uint32_t texture) {
    if (device && device->driver && device->driver->free_texture)
        device->driver->free_texture(device->state, texture);
}

bool render_device_measure_text(RenderDevice *device, const char *text,
                                float scale, float *width, float *height) {
    if (!device || !device->driver || !device->driver->measure_text)
        return false;
    return device->driver->measure_text(device->state, text, scale,
                                        width, height);
}

bool render_device_mouse_pos(RenderDevice *device, int *mx, int *my) {
    if (!device || !device->driver || !device->driver->mouse_pos)
        return false;
    return device->driver->mouse_pos(device->state, mx, my);
}

bool render_device_set_cursor(RenderDevice *device, int cursor) {
    if (!device || !device->driver || !device->driver->set_cursor)
        return false;
    return device->driver->set_cursor(device->state, cursor);
}

void render_device_get_size(RenderDevice *device, int *width, int *height) {
    if (!device || !device->driver || !device->driver->get_size) {
        if (width) *width = 0;
        if (height) *height = 0;
        return;
    }
    device->driver->get_size(device->state, width, height);
}

bool render_device_set_size(RenderDevice *device, int width, int height) {
    if (!device || !device->driver || !device->driver->set_size)
        return false;
    return device->driver->set_size(device->state, width, height);
}

/* ============================ SDL ADAPTER ============================ */

#define SDL_TRANSFORM_STACK_MAX 64

typedef struct {
    Renderer2D *renderer;
    RenderTransform2D transform;
    RenderTransform2D stack[SDL_TRANSFORM_STACK_MAX];
    int stack_depth;
} SdlDriverState;

static void sdl_transform_identity(RenderTransform2D *m) {
    m->a = 1.0f; m->b = 0.0f;
    m->c = 0.0f; m->d = 1.0f;
    m->e = 0.0f; m->f = 0.0f;
}

static RenderTransform2D sdl_transform_multiply(const RenderTransform2D *a,
                                                const RenderTransform2D *b) {
    RenderTransform2D out;
    out.a = a->a * b->a + a->c * b->b;
    out.b = a->b * b->a + a->d * b->b;
    out.c = a->a * b->c + a->c * b->d;
    out.d = a->b * b->c + a->d * b->d;
    out.e = a->a * b->e + a->c * b->f + a->e;
    out.f = a->b * b->e + a->d * b->f + a->f;
    return out;
}

static void sdl_transform_point(const RenderTransform2D *m, float x, float y,
                                float *out_x, float *out_y) {
    *out_x = m->a * x + m->c * y + m->e;
    *out_y = m->b * x + m->d * y + m->f;
}

static void sdl_transform_bbox(const RenderTransform2D *m,
                               float x, float y, float w, float h,
                               float *min_x, float *min_y,
                               float *max_x, float *max_y) {
    float cx[4] = {x, x + w, x + w, x};
    float cy[4] = {y, y, y + h, y + h};
    for (int i = 0; i < 4; i++) {
        float px, py;
        sdl_transform_point(m, cx[i], cy[i], &px, &py);
        if (i == 0) { *min_x = *max_x = px; *min_y = *max_y = py; }
        else {
            if (px < *min_x) *min_x = px;
            if (px > *max_x) *max_x = px;
            if (py < *min_y) *min_y = py;
            if (py > *max_y) *max_y = py;
        }
    }
}

static float sdl_transform_scale_x(const RenderTransform2D *m) {
    return sqrtf(m->a * m->a + m->b * m->b);
}

static float sdl_transform_scale_y(const RenderTransform2D *m) {
    return sqrtf(m->c * m->c + m->d * m->d);
}

static Renderer2D *sdl_renderer(void *state) {
    SdlDriverState *driver = state;
    return driver ? driver->renderer : NULL;
}

static bool sdl_driver_available(void *state) {
    return sdl_renderer(state) != NULL && renderer_2d_available();
}

static bool sdl_driver_init(void *state, int width, int height,
                            const char *title) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer && renderer_2d_init(renderer, width, height, title);
}

static void sdl_driver_shutdown(void *state) {
    Renderer2D *renderer = sdl_renderer(state);
    if (renderer) renderer_2d_shutdown(renderer);
}

static void sdl_driver_destroy(void *state) {
    SdlDriverState *driver = state;
    if (!driver) return;
    if (driver->renderer) renderer_2d_destroy(&driver->renderer);
    free(driver);
}

static bool sdl_driver_begin_frame(void *state) {
    SdlDriverState *driver = state;
    if (!driver || !driver->renderer) return false;
    sdl_transform_identity(&driver->transform);
    driver->stack_depth = 0;
    renderer_2d_reset_clip(driver->renderer);
    return renderer_2d_begin_frame(driver->renderer);
}

static bool sdl_driver_execute(void *state,
                               const RenderCommandBuffer *commands) {
    SdlDriverState *driver = state;
    if (!driver || !driver->renderer || !commands) return false;
    Renderer2D *renderer = driver->renderer;
    bool ok = true;
    for (size_t i = 0; i < commands->count; i++) {
        const RenderCommand *command = &commands->commands[i];
        bool step = true;
        switch (command->kind) {
            case RENDER_COMMAND_CLEAR:
                step = renderer_2d_clear(
                    renderer,
                    command->data.clear.red, command->data.clear.green,
                    command->data.clear.blue, command->data.clear.alpha);
                break;
            case RENDER_COMMAND_RECT: {
                const RenderRectCommand *rc = &command->data.rect;
                float min_x, min_y, max_x, max_y;
                sdl_transform_bbox(&driver->transform,
                                   rc->x, rc->y, rc->width, rc->height,
                                   &min_x, &min_y, &max_x, &max_y);
                step = isfinite(min_x) && isfinite(min_y) &&
                       isfinite(max_x) && isfinite(max_y) &&
                       renderer_2d_draw_rect(
                           renderer, min_x, min_y, max_x - min_x,
                           max_y - min_y, rc->red, rc->green, rc->blue,
                           rc->alpha, rc->filled);
                break;
            }
            case RENDER_COMMAND_LINE: {
                const RenderLineCommand *lc = &command->data.line;
                float x1, y1, x2, y2;
                sdl_transform_point(&driver->transform, lc->x1, lc->y1, &x1, &y1);
                sdl_transform_point(&driver->transform, lc->x2, lc->y2, &x2, &y2);
                float det = driver->transform.a * driver->transform.d -
                            driver->transform.b * driver->transform.c;
                float scale = isfinite(det) ? sqrtf(fabsf(det)) : 1.0f;
                if (scale < 1e-4f) scale = 1.0f;
                step = renderer_2d_draw_line(renderer, x1, y1, x2, y2,
                                             lc->thickness * scale,
                                             lc->red, lc->green, lc->blue,
                                             lc->alpha);
                break;
            }
            case RENDER_COMMAND_TEXT: {
                const char *text = render_command_text(commands, command);
                Renderer2DTexture font = renderer_2d_font_texture(renderer);
                const RenderTextCommand *tc = &command->data.text;
                float tx, ty;
                sdl_transform_point(&driver->transform, tc->x, tc->y, &tx, &ty);
                float det = driver->transform.a * driver->transform.d -
                            driver->transform.b * driver->transform.c;
                float scale = isfinite(det) ? sqrtf(fabsf(det)) : 1.0f;
                if (scale < 1e-4f) scale = 1.0f;
                step = text && font != RENDERER2D_TEXTURE_INVALID &&
                       renderer_2d_draw_text(renderer, font, text,
                                             tx, ty,
                                             tc->red, tc->green, tc->blue,
                                             tc->alpha, tc->scale * scale);
                break;
            }
            case RENDER_COMMAND_TEXTURE: {
                const RenderTextureCommand *tc = &command->data.texture;
                float cx, cy;
                sdl_transform_point(&driver->transform, tc->x, tc->y, &cx, &cy);
                float angle = atan2f(driver->transform.b, driver->transform.a);
                float sx = sdl_transform_scale_x(&driver->transform);
                float sy = sdl_transform_scale_y(&driver->transform);
                step = renderer_2d_draw_texture(
                    renderer, (Renderer2DTexture)tc->texture,
                    cx, cy, tc->width, tc->height,
                    tc->rotation + angle,
                    tc->scale_x * sx, tc->scale_y * sy);
                break;
            }
            case RENDER_COMMAND_TEXTURE_REGION: {
                const RenderTextureRegionCommand *r = &command->data.texture_region;
                float cx, cy;
                sdl_transform_point(&driver->transform,
                                    r->x + r->width / 2.0f,
                                    r->y + r->height / 2.0f, &cx, &cy);
                float angle = atan2f(driver->transform.b, driver->transform.a);
                float sx = sdl_transform_scale_x(&driver->transform);
                float sy = sdl_transform_scale_y(&driver->transform);
                float w = r->width * sx;
                float h = r->height * sy;
                step = renderer_2d_draw_texture_region_rotated(
                    renderer, (Renderer2DTexture)r->texture,
                    r->sx, r->sy, r->sw, r->sh,
                    cx - w / 2.0f, cy - h / 2.0f, w, h,
                    r->flip_x, r->flip_y, r->rotation + angle);
                break;
            }
            case RENDER_COMMAND_PUSH_CLIP: {
                float min_x, min_y, max_x, max_y;
                sdl_transform_bbox(&driver->transform,
                                   command->data.clip.x,
                                   command->data.clip.y,
                                   command->data.clip.width,
                                   command->data.clip.height,
                                   &min_x, &min_y, &max_x, &max_y);
                step = renderer_2d_push_clip(renderer, min_x, min_y,
                                             max_x - min_x, max_y - min_y);
                break;
            }
            case RENDER_COMMAND_POP_CLIP:
                step = renderer_2d_pop_clip(renderer);
                break;
            case RENDER_COMMAND_PUSH_TRANSFORM:
                if (driver->stack_depth >= SDL_TRANSFORM_STACK_MAX) {
                    step = false;
                } else {
                    driver->stack[driver->stack_depth++] = driver->transform;
                    driver->transform = sdl_transform_multiply(
                        &driver->transform, &command->data.transform);
                }
                break;
            case RENDER_COMMAND_POP_TRANSFORM:
                if (driver->stack_depth > 0)
                    driver->transform = driver->stack[--driver->stack_depth];
                break;
            default:
                step = false;
                break;
        }
        if (!step) ok = false;
    }
    return ok;
}

static bool sdl_driver_end_frame(void *state) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer && renderer_2d_end_frame(renderer);
}

static bool sdl_driver_present(void *state) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer && renderer_2d_present(renderer);
}

static bool sdl_driver_measure_text(void *state, const char *text,
                                    float scale, float *width, float *height) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer && renderer_2d_measure_text(renderer, text, scale,
                                                width, height);
}

static bool sdl_driver_mouse_pos(void *state, int *mx, int *my) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer && renderer_2d_mouse_pos(renderer, mx, my);
}

static bool sdl_driver_set_cursor(void *state, int cursor) {
    Renderer2D *renderer = sdl_renderer(state);
    if (!renderer || cursor < 0 || cursor >= RENDERER2D_CURSOR_COUNT)
        return false;
    return renderer_2d_set_cursor(renderer, (Renderer2DCursor)cursor);
}

static void sdl_driver_get_size(void *state, int *width, int *height) {
    Renderer2D *renderer = sdl_renderer(state);
    if (!renderer) { if (width) *width = 0; if (height) *height = 0; return; }
    renderer_2d_size(renderer, width, height);
}

static bool sdl_driver_set_size(void *state, int width, int height) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer && renderer_2d_set_size(renderer, width, height);
}

static uint32_t sdl_driver_load_texture(void *state, const char *path) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer ? (uint32_t)renderer_2d_load_texture(renderer, path) : 0;
}

static uint32_t sdl_driver_load_palette_texture(void *state, const char *path,
                                                const RenderColorSwap *swaps,
                                                unsigned int count) {
    Renderer2D *renderer = sdl_renderer(state);
    if (!renderer || count > 64) return 0;
    Renderer2DColorSwap converted[64];
    for (unsigned int i = 0; i < count; i++) {
        memcpy(converted[i].from, swaps[i].from, 3);
        memcpy(converted[i].to, swaps[i].to, 3);
    }
    return (uint32_t)renderer_2d_load_palette_texture(
        renderer, path, converted, count);
}

static uint32_t sdl_driver_gradient_atlas(void *state) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer ? (uint32_t)renderer_2d_gradient_atlas(renderer) : 0;
}

static void sdl_driver_free_texture(void *state, uint32_t texture) {
    Renderer2D *renderer = sdl_renderer(state);
    if (renderer)
        renderer_2d_free_texture(renderer, (Renderer2DTexture)texture);
}

static bool sdl_driver_texture_valid(void *state, uint32_t texture) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer && renderer_2d_texture_valid(renderer,
                                                 (Renderer2DTexture)texture);
}

static bool sdl_driver_texture_size(void *state, uint32_t texture,
                                    int *width, int *height) {
    Renderer2D *renderer = sdl_renderer(state);
    return renderer && renderer_2d_texture_size(renderer,
                                                (Renderer2DTexture)texture,
                                                width, height);
}

static const RenderDriver render_driver_sdl = {
    .name = "sdl3",
    .available = sdl_driver_available,
    .init = sdl_driver_init,
    .shutdown = sdl_driver_shutdown,
    .destroy = sdl_driver_destroy,
    .begin_frame = sdl_driver_begin_frame,
    .execute = sdl_driver_execute,
    .end_frame = sdl_driver_end_frame,
    .present = sdl_driver_present,
    .measure_text = sdl_driver_measure_text,
    .mouse_pos = sdl_driver_mouse_pos,
    .set_cursor = sdl_driver_set_cursor,
    .get_size = sdl_driver_get_size,
    .set_size = sdl_driver_set_size,
    .load_texture = sdl_driver_load_texture,
    .load_palette_texture = sdl_driver_load_palette_texture,
    .gradient_atlas = sdl_driver_gradient_atlas,
    .free_texture = sdl_driver_free_texture,
    .texture_valid = sdl_driver_texture_valid,
    .texture_size = sdl_driver_texture_size,
};

RenderDevice *render_device_create_sdl(void) {
    Renderer2D *renderer = renderer_2d_create();
    if (!renderer) return NULL;
    SdlDriverState *state = calloc(1, sizeof(*state));
    if (!state) {
        renderer_2d_destroy(&renderer);
        return NULL;
    }
    state->renderer = renderer;
    sdl_transform_identity(&state->transform);
    RenderDevice *device = render_device_create(&render_driver_sdl, state);
    if (!device) {
        renderer_2d_destroy(&renderer);
        free(state);
        return NULL;
    }
    return device;
}

RenderDevice *render_device_create_sdl_attached(void *native_window,
                                                int width, int height,
                                                const char *title) {
    if (!native_window) return NULL;
    Renderer2D *renderer = renderer_2d_create();
    if (!renderer) return NULL;
    if (!renderer_2d_init_attached(renderer, native_window,
                                   width, height, title)) {
        renderer_2d_destroy(&renderer);
        return NULL;
    }
    SdlDriverState *state = calloc(1, sizeof(*state));
    if (!state) {
        renderer_2d_destroy(&renderer);
        return NULL;
    }
    state->renderer = renderer;
    sdl_transform_identity(&state->transform);
    RenderDevice *device = render_device_create(&render_driver_sdl, state);
    if (!device) {
        renderer_2d_destroy(&renderer);
        free(state);
        return NULL;
    }
    return device;
}

/* ============================ SOFTWARE ADAPTER ============================ */

#define SOFTWARE_MAX_TEXTURES 256

typedef struct {
    bool valid;
    uint8_t *pixels;
    int width;
    int height;
} SoftwareTexture;

#define SOFTWARE_MAX_STACK 64

typedef struct {
    int x0, y0, x1, y1;
} SoftwareClip;

typedef struct {
    int width;
    int height;
    uint8_t *pixels;
    SoftwareTexture textures[SOFTWARE_MAX_TEXTURES];
    int mouse_x;
    int mouse_y;
    int cursor;
    bool available;
    RenderSoftwarePresenter presenter;
    void *presenter_user;
    RenderSoftwareCursorCallback cursor_callback;
    void *cursor_user;
    RenderTransform2D transform;
    RenderTransform2D transform_stack[SOFTWARE_MAX_STACK];
    int transform_depth;
    SoftwareClip clip;
    SoftwareClip clip_stack[SOFTWARE_MAX_STACK];
    int clip_depth;
} SoftwareDriverState;

static void software_clear_textures(SoftwareDriverState *s) {
    if (!s) return;
    for (int i = 0; i < SOFTWARE_MAX_TEXTURES; i++) {
        free(s->textures[i].pixels);
        memset(&s->textures[i], 0, sizeof(s->textures[i]));
    }
}

static void software_reset_draw_state(SoftwareDriverState *s) {
    if (!s) return;
    s->transform.a = 1.0f;
    s->transform.b = 0.0f;
    s->transform.c = 0.0f;
    s->transform.d = 1.0f;
    s->transform.e = 0.0f;
    s->transform.f = 0.0f;
    s->transform_depth = 0;
    s->clip.x0 = 0;
    s->clip.y0 = 0;
    s->clip.x1 = s->width;
    s->clip.y1 = s->height;
    s->clip_depth = 0;
}

static bool software_resize(SoftwareDriverState *s, int width, int height) {
    if (!s || width <= 0 || height <= 0) return false;
    if (s->pixels && s->width == width && s->height == height) return true;
    size_t count = (size_t)width * (size_t)height;
    if (count > SIZE_MAX / 4) return false;
    uint8_t *pixels = calloc(count, 4);
    if (!pixels) return false;
    free(s->pixels);
    s->pixels = pixels;
    s->width = width;
    s->height = height;
    software_reset_draw_state(s);
    return true;
}

static void software_transform_point(const RenderTransform2D *m,
                                     float x, float y,
                                     float *out_x, float *out_y) {
    *out_x = m->a * x + m->c * y + m->e;
    *out_y = m->b * x + m->d * y + m->f;
}

static float software_determinant(const RenderTransform2D *m) {
    return m->a * m->d - m->b * m->c;
}

static bool software_inverse_point(const RenderTransform2D *m,
                                   float det, float x, float y,
                                   float *out_x, float *out_y) {
    if (!isfinite(det) || fabsf(det) < 1e-7f) return false;
    float dx = x - m->e;
    float dy = y - m->f;
    *out_x = (m->d * dx - m->c * dy) / det;
    *out_y = (-m->b * dx + m->a * dy) / det;
    return true;
}

static RenderTransform2D software_transform_multiply(const RenderTransform2D *a,
                                                     const RenderTransform2D *b) {
    RenderTransform2D out;
    out.a = a->a * b->a + a->c * b->b;
    out.b = a->b * b->a + a->d * b->b;
    out.c = a->a * b->c + a->c * b->d;
    out.d = a->b * b->c + a->d * b->d;
    out.e = a->a * b->e + a->c * b->f + a->e;
    out.f = a->b * b->e + a->d * b->f + a->f;
    return out;
}

/* Exact rounded division by 255 for 0..65025; avoids an integer divide per
 * channel in the software rasterizer's inner pixel loops. */
static inline uint8_t software_div255_round(unsigned value) {
    unsigned t = value + 128u;
    return (uint8_t)((t + (t >> 8)) >> 8);
}

static void software_put_pixel(SoftwareDriverState *s, int x, int y,
                               uint8_t red, uint8_t green,
                               uint8_t blue, uint8_t alpha) {
    if (!s || !s->pixels || alpha == 0 || x < s->clip.x0 || y < s->clip.y0 ||
        x >= s->clip.x1 || y >= s->clip.y1 || x < 0 || y < 0 ||
        x >= s->width || y >= s->height)
        return;
    uint8_t *p = s->pixels + ((size_t)y * (size_t)s->width + (size_t)x) * 4;
    if (alpha >= 255) {
        p[0] = red;
        p[1] = green;
        p[2] = blue;
        p[3] = 255;
        return;
    }
    unsigned inv = 255u - alpha;
    p[0] = software_div255_round((unsigned)red * alpha + (unsigned)p[0] * inv);
    p[1] = software_div255_round((unsigned)green * alpha + (unsigned)p[1] * inv);
    p[2] = software_div255_round((unsigned)blue * alpha + (unsigned)p[2] * inv);
    p[3] = 255;
}

static bool software_available(void *raw) {
    SoftwareDriverState *s = raw;
    return s && s->available;
}

static bool software_init(void *raw, int width, int height, const char *title) {
    (void)title;
    SoftwareDriverState *s = raw;
    if (!s) return false;
    if (!software_resize(s, width, height)) return false;
    software_reset_draw_state(s);
    s->available = true;
    return true;
}

static void software_shutdown(void *raw) {
    SoftwareDriverState *s = raw;
    if (!s) return;
    software_clear_textures(s);
    free(s->pixels);
    s->pixels = NULL;
    s->width = 0;
    s->height = 0;
    s->available = false;
    software_reset_draw_state(s);
}

static void software_destroy(void *raw) {
    SoftwareDriverState *s = raw;
    if (!s) return;
    software_shutdown(s);
    free(s);
}

static bool software_begin_frame(void *raw) {
    SoftwareDriverState *s = raw;
    if (!software_available(s)) return false;
    software_reset_draw_state(s);
    return true;
}

static bool software_end_frame(void *raw) {
    return software_available(raw);
}

static bool software_present(void *raw) {
    SoftwareDriverState *s = raw;
    if (!software_available(s)) return false;
    if (s->presenter)
        s->presenter(s->presenter_user, s->pixels, s->width, s->height);
    return true;
}

static void software_fill_local_rect(SoftwareDriverState *s,
                                     float x, float y, float width, float height,
                                     uint8_t red, uint8_t green,
                                     uint8_t blue, uint8_t alpha) {
    if (!s || !s->pixels || width <= 0.0f || height <= 0.0f || alpha == 0) return;
    const RenderTransform2D *m = &s->transform;
    if (m->a == 1.0f && m->b == 0.0f && m->c == 0.0f &&
        m->d == 1.0f && m->e == 0.0f && m->f == 0.0f) {
        int ix0 = (int)floorf(x);
        int iy0 = (int)floorf(y);
        int ix1 = (int)ceilf(x + width);
        int iy1 = (int)ceilf(y + height);
        if (ix0 < s->clip.x0) ix0 = s->clip.x0;
        if (iy0 < s->clip.y0) iy0 = s->clip.y0;
        if (ix1 > s->clip.x1) ix1 = s->clip.x1;
        if (iy1 > s->clip.y1) iy1 = s->clip.y1;
        if (ix0 >= ix1 || iy0 >= iy1) return;
        size_t stride = (size_t)s->width * 4u;
        uint8_t *base = s->pixels + (size_t)iy0 * stride + (size_t)ix0 * 4u;
        if (alpha >= 255) {
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
            uint32_t packed = (uint32_t)red |
                              ((uint32_t)green << 8) |
                              ((uint32_t)blue << 16) |
                              ((uint32_t)alpha << 24);
            for (int py = iy0; py < iy1; py++) {
                uint8_t *row = base + (size_t)(py - iy0) * stride;
                uint32_t *dst = (uint32_t *)(void *)row;
                for (int px = ix0; px < ix1; px++) *dst++ = packed;
            }
#else
            for (int py = iy0; py < iy1; py++) {
                uint8_t *row = base + (size_t)(py - iy0) * stride;
                for (int px = ix0; px < ix1; px++) {
                    row[0] = red; row[1] = green; row[2] = blue; row[3] = 255;
                    row += 4;
                }
            }
#endif
            return;
        }
        unsigned inv = 255u - alpha;
        unsigned red_a = (unsigned)red * alpha;
        unsigned green_a = (unsigned)green * alpha;
        unsigned blue_a = (unsigned)blue * alpha;
        for (int py = iy0; py < iy1; py++) {
            uint8_t *row = base + (size_t)(py - iy0) * stride;
            for (int px = ix0; px < ix1; px++) {
                row[0] = software_div255_round(red_a + (unsigned)row[0] * inv);
                row[1] = software_div255_round(green_a + (unsigned)row[1] * inv);
                row[2] = software_div255_round(blue_a + (unsigned)row[2] * inv);
                row[3] = 255;
                row += 4;
            }
        }
        return;
    }
    float det = software_determinant(&s->transform);
    if (!isfinite(det) || fabsf(det) < 1e-7f) return;
    float corners_x[4] = {x, x + width, x + width, x};
    float corners_y[4] = {y, y, y + height, y + height};
    float min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    for (int i = 0; i < 4; i++) {
        float sx, sy;
        software_transform_point(&s->transform, corners_x[i], corners_y[i], &sx, &sy);
        if (i == 0) { min_x = max_x = sx; min_y = max_y = sy; }
        else {
            if (sx < min_x) min_x = sx;
            if (sx > max_x) max_x = sx;
            if (sy < min_y) min_y = sy;
            if (sy > max_y) max_y = sy;
        }
    }
    int ix0 = (int)floorf(min_x);
    int iy0 = (int)floorf(min_y);
    int ix1 = (int)ceilf(max_x);
    int iy1 = (int)ceilf(max_y);
    if (ix0 < s->clip.x0) ix0 = s->clip.x0;
    if (iy0 < s->clip.y0) iy0 = s->clip.y0;
    if (ix1 > s->clip.x1) ix1 = s->clip.x1;
    if (iy1 > s->clip.y1) iy1 = s->clip.y1;
    for (int py = iy0; py < iy1; py++) {
        for (int px = ix0; px < ix1; px++) {
            float lx, ly;
            if (!software_inverse_point(&s->transform, det,
                                        (float)px + 0.5f, (float)py + 0.5f,
                                        &lx, &ly))
                continue;
            if (lx < x || lx >= x + width || ly < y || ly >= y + height)
                continue;
            software_put_pixel(s, px, py, red, green, blue, alpha);
        }
    }
}

static void software_draw_line_screen(SoftwareDriverState *s,
                                      float x1, float y1, float x2, float y2,
                                      float thickness,
                                      uint8_t red, uint8_t green,
                                      uint8_t blue, uint8_t alpha) {
    if (!s || !s->pixels || thickness <= 0.0f ||
        !isfinite(x1) || !isfinite(y1) || !isfinite(x2) ||
        !isfinite(y2) || !isfinite(thickness))
        return;
    float dx = x2 - x1;
    float dy = y2 - y1;
    float steps_f = fmaxf(fabsf(dx), fabsf(dy));
    int steps = (int)ceilf(steps_f);
    if (steps < 1) steps = 1;
    int brush = (int)ceilf(thickness);
    if (brush < 1) brush = 1;
    int start = -(brush / 2);
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / (float)steps;
        int px = (int)floorf(x1 + dx * t + 0.5f);
        int py = (int)floorf(y1 + dy * t + 0.5f);
        for (int oy = 0; oy < brush; oy++)
            for (int ox = 0; ox < brush; ox++)
                software_put_pixel(s, px + start + ox, py + start + oy,
                                   red, green, blue, alpha);
    }
}

static void software_draw_rect_impl(SoftwareDriverState *s,
                                    float x, float y, float width, float height,
                                    uint8_t red, uint8_t green,
                                    uint8_t blue, uint8_t alpha,
                                    bool filled) {
    if (!s || !s->pixels || width <= 0.0f || height <= 0.0f ||
        !isfinite(x) || !isfinite(y) || !isfinite(width) || !isfinite(height))
        return;
    if (filled) {
        software_fill_local_rect(s, x, y, width, height, red, green, blue, alpha);
        return;
    }
    float det = software_determinant(&s->transform);
    if (!isfinite(det) || fabsf(det) < 1e-7f) return;
    float thickness = sqrtf(fabsf(det));
    if (thickness < 1.0f) thickness = 1.0f;
    float cx[4] = {x, x + width, x + width, x};
    float cy[4] = {y, y, y + height, y + height};
    float sx[4], sy[4];
    for (int i = 0; i < 4; i++)
        software_transform_point(&s->transform, cx[i], cy[i], &sx[i], &sy[i]);
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) % 4;
        software_draw_line_screen(s, sx[i], sy[i], sx[j], sy[j], thickness,
                                  red, green, blue, alpha);
    }
}

static void software_draw_line_impl(SoftwareDriverState *s,
                                    float x1, float y1, float x2, float y2,
                                    float thickness,
                                    uint8_t red, uint8_t green,
                                    uint8_t blue, uint8_t alpha) {
    if (!s || !s->pixels || thickness <= 0.0f ||
        !isfinite(x1) || !isfinite(y1) || !isfinite(x2) ||
        !isfinite(y2) || !isfinite(thickness))
        return;
    float det = software_determinant(&s->transform);
    float scale = isfinite(det) ? sqrtf(fabsf(det)) : 1.0f;
    if (scale < 1e-4f) scale = 1.0f;
    float tx1, ty1, tx2, ty2;
    software_transform_point(&s->transform, x1, y1, &tx1, &ty1);
    software_transform_point(&s->transform, x2, y2, &tx2, &ty2);
    software_draw_line_screen(s, tx1, ty1, tx2, ty2, thickness * scale,
                              red, green, blue, alpha);
}

static uint32_t software_decode_utf8(const unsigned char **cursor) {
    const unsigned char *p = *cursor;
    unsigned int first = *p++;
    if (!first) { *cursor = p; return 0; }
    if (first < 0x80) { *cursor = p; return first; }
    int extra = 0;
    uint32_t code = 0;
    if ((first & 0xE0) == 0xC0) { code = first & 0x1F; extra = 1; }
    else if ((first & 0xF0) == 0xE0) { code = first & 0x0F; extra = 2; }
    else if ((first & 0xF8) == 0xF0) { code = first & 0x07; extra = 3; }
    else { *cursor = p; return '?'; }
    for (int i = 0; i < extra; i++) {
        if ((*p & 0xC0) != 0x80) { *cursor = p; return '?'; }
        code = (code << 6) | (*p++ & 0x3F);
    }
    *cursor = p;
    return code;
}

static const RedenUiFontGlyph *software_ui_glyph(uint32_t codepoint) {
    if (codepoint >= REDEN_UI_FONT_FIRST_CHAR &&
        codepoint <= REDEN_UI_FONT_LAST_CHAR)
        return &reden_ui_font_glyphs[codepoint - REDEN_UI_FONT_FIRST_CHAR];
    for (size_t i = 0; i < REDEN_UI_FONT_SPECIAL_COUNT; i++) {
        if (reden_ui_font_specials[i].codepoint == codepoint)
            return &reden_ui_font_specials[i].glyph;
    }
    return &reden_ui_font_glyphs['?' - REDEN_UI_FONT_FIRST_CHAR];
}

static void software_draw_text_impl(SoftwareDriverState *s, const char *text,
                                    float x, float y, float scale,
                                    uint8_t red, uint8_t green,
                                    uint8_t blue, uint8_t alpha) {
    if (!s || !s->pixels || !text || scale <= 0.0f ||
        !isfinite(x) || !isfinite(y) || !isfinite(scale))
        return;
    const RenderTransform2D *m = &s->transform;
    if (m->a == 1.0f && m->b == 0.0f && m->c == 0.0f &&
        m->d == 1.0f && m->e == 0.0f && m->f == 0.0f) {
        int clip_x0 = s->clip.x0 < 0 ? 0 : s->clip.x0;
        int clip_y0 = s->clip.y0 < 0 ? 0 : s->clip.y0;
        int clip_x1 = s->clip.x1 > s->width ? s->width : s->clip.x1;
        int clip_y1 = s->clip.y1 > s->height ? s->height : s->clip.y1;
        if (clip_x0 >= clip_x1 || clip_y0 >= clip_y1) return;
        size_t stride = (size_t)s->width * 4u;
        const unsigned char *cursor = (const unsigned char *)text;
        float pen_x = x;
        while (*cursor) {
            uint32_t codepoint = software_decode_utf8(&cursor);
            if (!codepoint) break;
            const RedenUiFontGlyph *glyph = software_ui_glyph(codepoint);
            float glyph_x = pen_x + (float)glyph->x_offset * scale;
            if (glyph->width > 0 && alpha > 0) {
                for (int row = 0; row < REDEN_UI_FONT_LINE_HEIGHT; row++) {
                    const uint8_t *coverage_row = reden_ui_font_bitmap +
                        glyph->offset + (uint32_t)row * glyph->width;
                    float gy = y + (float)row * scale;
                    int iy0 = (int)floorf(gy);
                    int iy1 = (int)ceilf(gy + scale);
                    if (iy0 < clip_y0) iy0 = clip_y0;
                    if (iy1 > clip_y1) iy1 = clip_y1;
                    if (iy0 >= iy1) continue;
                    for (int col = 0; col < glyph->width; col++) {
                        uint8_t coverage = coverage_row[col];
                        if (!coverage) continue;
                        unsigned pixel_alpha = software_div255_round(
                            (unsigned)coverage * alpha);
                        if (pixel_alpha == 0) continue;
                        float gx = glyph_x + (float)col * scale;
                        int ix0 = (int)floorf(gx);
                        int ix1 = (int)ceilf(gx + scale);
                        if (ix0 < clip_x0) ix0 = clip_x0;
                        if (ix1 > clip_x1) ix1 = clip_x1;
                        if (ix0 >= ix1) continue;
                        if (pixel_alpha >= 255) {
                            for (int py = iy0; py < iy1; py++) {
                                uint8_t *dst = s->pixels + (size_t)py * stride +
                                               (size_t)ix0 * 4u;
                                for (int px = ix0; px < ix1; px++) {
                                    dst[0] = red;
                                    dst[1] = green;
                                    dst[2] = blue;
                                    dst[3] = 255;
                                    dst += 4;
                                }
                            }
                        } else {
                            unsigned inv = 255u - pixel_alpha;
                            unsigned red_a = (unsigned)red * pixel_alpha;
                            unsigned green_a = (unsigned)green * pixel_alpha;
                            unsigned blue_a = (unsigned)blue * pixel_alpha;
                            for (int py = iy0; py < iy1; py++) {
                                uint8_t *dst = s->pixels + (size_t)py * stride +
                                               (size_t)ix0 * 4u;
                                for (int px = ix0; px < ix1; px++) {
                                    dst[0] = software_div255_round(
                                        red_a + (unsigned)dst[0] * inv);
                                    dst[1] = software_div255_round(
                                        green_a + (unsigned)dst[1] * inv);
                                    dst[2] = software_div255_round(
                                        blue_a + (unsigned)dst[2] * inv);
                                    dst[3] = 255;
                                    dst += 4;
                                }
                            }
                        }
                    }
                }
            }
            pen_x += (float)glyph->advance * scale;
        }
        return;
    }
    const unsigned char *cursor = (const unsigned char *)text;
    float pen_x = x;
    while (*cursor) {
        uint32_t codepoint = software_decode_utf8(&cursor);
        if (!codepoint) break;
        const RedenUiFontGlyph *glyph = software_ui_glyph(codepoint);
        float glyph_x = pen_x + (float)glyph->x_offset * scale;
        if (glyph->width > 0 && alpha > 0) {
            for (int row = 0; row < REDEN_UI_FONT_LINE_HEIGHT; row++) {
                for (int col = 0; col < glyph->width; col++) {
                    uint8_t coverage = reden_ui_font_bitmap[
                        glyph->offset + (uint32_t)row * glyph->width +
                        (uint32_t)col];
                    if (!coverage) continue;
                    uint8_t pixel_alpha =
                        (uint8_t)(((unsigned)coverage * alpha + 127u) / 255u);
                    software_fill_local_rect(
                        s, glyph_x + (float)col * scale,
                        y + (float)row * scale, scale, scale,
                        red, green, blue, pixel_alpha);
                }
            }
        }
        pen_x += (float)glyph->advance * scale;
    }
}

static void software_blit_rect(SoftwareDriverState *s, const SoftwareTexture *tex,
                               float src_x, float src_y, float src_w, float src_h,
                               float dst_x, float dst_y, float dst_w, float dst_h,
                               float center_x, float center_y,
                               bool flip_x, bool flip_y, float rotation) {
    if (!s || !s->pixels || !tex || !tex->valid || !tex->pixels ||
        dst_w <= 0.0f || dst_h <= 0.0f || src_w <= 0.0f || src_h <= 0.0f ||
        !isfinite(rotation))
        return;
    float det = software_determinant(&s->transform);
    if (!isfinite(det) || fabsf(det) < 1e-7f) return;
    float c = cosf(rotation);
    float sn = sinf(rotation);
    float corners_x[4] = {dst_x, dst_x + dst_w, dst_x + dst_w, dst_x};
    float corners_y[4] = {dst_y, dst_y, dst_y + dst_h, dst_y + dst_h};
    float min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    for (int i = 0; i < 4; i++) {
        float rx = corners_x[i] - center_x;
        float ry = corners_y[i] - center_y;
        float lx = center_x + rx * c - ry * sn;
        float ly = center_y + rx * sn + ry * c;
        float px, py;
        software_transform_point(&s->transform, lx, ly, &px, &py);
        if (i == 0) { min_x = max_x = px; min_y = max_y = py; }
        else {
            if (px < min_x) min_x = px;
            if (px > max_x) max_x = px;
            if (py < min_y) min_y = py;
            if (py > max_y) max_y = py;
        }
    }
    int ix0 = (int)floorf(min_x);
    int iy0 = (int)floorf(min_y);
    int ix1 = (int)ceilf(max_x);
    int iy1 = (int)ceilf(max_y);
    if (ix0 < s->clip.x0) ix0 = s->clip.x0;
    if (iy0 < s->clip.y0) iy0 = s->clip.y0;
    if (ix1 > s->clip.x1) ix1 = s->clip.x1;
    if (iy1 > s->clip.y1) iy1 = s->clip.y1;
    int src_iw = (int)src_w;
    int src_ih = (int)src_h;
    if (src_iw <= 0) src_iw = 1;
    if (src_ih <= 0) src_ih = 1;
    for (int py = iy0; py < iy1; py++) {
        for (int px = ix0; px < ix1; px++) {
            float user_x, user_y;
            if (!software_inverse_point(&s->transform, det,
                                        (float)px + 0.5f, (float)py + 0.5f,
                                        &user_x, &user_y))
                continue;
            float dx = user_x - center_x;
            float dy = user_y - center_y;
            float lx = dx * c + dy * sn;
            float ly = -dx * sn + dy * c;
            float gx = center_x + lx;
            float gy = center_y + ly;
            float u = (gx - dst_x) / dst_w;
            float v = (gy - dst_y) / dst_h;
            if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) continue;
            if (flip_x) u = 1.0f - u;
            if (flip_y) v = 1.0f - v;
            int sxo = (int)floorf(u * src_w);
            int syo = (int)floorf(v * src_h);
            if (sxo < 0) sxo = 0;
            if (sxo >= src_iw) sxo = src_iw - 1;
            if (syo < 0) syo = 0;
            if (syo >= src_ih) syo = src_ih - 1;
            int tx = (int)floorf(src_x) + sxo;
            int ty = (int)floorf(src_y) + syo;
            if (tx < 0 || ty < 0 || tx >= tex->width || ty >= tex->height) continue;
            const uint8_t *sp = tex->pixels +
                ((size_t)ty * (size_t)tex->width + (size_t)tx) * 4;
            software_put_pixel(s, px, py, sp[0], sp[1], sp[2], sp[3]);
        }
    }
}

static bool software_push_clip(SoftwareDriverState *s,
                               float x, float y, float width, float height) {
    if (s->clip_depth >= SOFTWARE_MAX_STACK) return false;
    float corners_x[4] = {x, x + width, x + width, x};
    float corners_y[4] = {y, y, y + height, y + height};
    float min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    for (int i = 0; i < 4; i++) {
        float sx, sy;
        software_transform_point(&s->transform, corners_x[i], corners_y[i], &sx, &sy);
        if (i == 0) { min_x = max_x = sx; min_y = max_y = sy; }
        else {
            if (sx < min_x) min_x = sx;
            if (sx > max_x) max_x = sx;
            if (sy < min_y) min_y = sy;
            if (sy > max_y) max_y = sy;
        }
    }
    int x0 = (int)floorf(min_x);
    int y0 = (int)floorf(min_y);
    int x1 = (int)ceilf(max_x);
    int y1 = (int)ceilf(max_y);
    if (x0 < s->clip.x0) x0 = s->clip.x0;
    if (y0 < s->clip.y0) y0 = s->clip.y0;
    if (x1 > s->clip.x1) x1 = s->clip.x1;
    if (y1 > s->clip.y1) y1 = s->clip.y1;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    s->clip_stack[s->clip_depth++] = s->clip;
    s->clip.x0 = x0;
    s->clip.y0 = y0;
    s->clip.x1 = x1;
    s->clip.y1 = y1;
    return true;
}

static bool software_pop_clip(SoftwareDriverState *s) {
    if (s->clip_depth <= 0) return true;
    s->clip = s->clip_stack[--s->clip_depth];
    return true;
}

static bool software_push_transform(SoftwareDriverState *s,
                                    RenderTransform2D transform) {
    if (s->transform_depth >= SOFTWARE_MAX_STACK) return false;
    s->transform_stack[s->transform_depth++] = s->transform;
    s->transform = software_transform_multiply(&s->transform, &transform);
    return true;
}

static bool software_pop_transform(SoftwareDriverState *s) {
    if (s->transform_depth <= 0) return true;
    s->transform = s->transform_stack[--s->transform_depth];
    return true;
}

static bool software_execute(void *raw, const RenderCommandBuffer *commands) {
    SoftwareDriverState *s = raw;
    if (!s || !commands) return false;
    bool ok = true;
    for (size_t i = 0; i < commands->count; i++) {
        const RenderCommand *command = &commands->commands[i];
        switch (command->kind) {
            case RENDER_COMMAND_CLEAR: {
                if (!s->pixels) { ok = false; break; }
                size_t count = (size_t)s->width * (size_t)s->height;
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
                uint32_t packed = (uint32_t)command->data.clear.red |
                                  ((uint32_t)command->data.clear.green << 8) |
                                  ((uint32_t)command->data.clear.blue << 16) |
                                  ((uint32_t)command->data.clear.alpha << 24);
                uint32_t *dst = (uint32_t *)(void *)s->pixels;
                for (size_t p = 0; p < count; p++) dst[p] = packed;
#else
                uint8_t *dst = s->pixels;
                for (size_t p = 0; p < count; p++) {
                    dst[0] = command->data.clear.red;
                    dst[1] = command->data.clear.green;
                    dst[2] = command->data.clear.blue;
                    dst[3] = command->data.clear.alpha;
                    dst += 4;
                }
#endif
                break;
            }
            case RENDER_COMMAND_RECT:
                software_draw_rect_impl(s,
                    command->data.rect.x, command->data.rect.y,
                    command->data.rect.width, command->data.rect.height,
                    command->data.rect.red, command->data.rect.green,
                    command->data.rect.blue, command->data.rect.alpha,
                    command->data.rect.filled);
                break;
            case RENDER_COMMAND_LINE:
                software_draw_line_impl(s,
                    command->data.line.x1, command->data.line.y1,
                    command->data.line.x2, command->data.line.y2,
                    command->data.line.thickness,
                    command->data.line.red, command->data.line.green,
                    command->data.line.blue, command->data.line.alpha);
                break;
            case RENDER_COMMAND_TEXT: {
                const char *text = render_command_text(commands, command);
                if (!text) { ok = false; break; }
                software_draw_text_impl(s, text,
                    command->data.text.x, command->data.text.y,
                    command->data.text.scale,
                    command->data.text.red, command->data.text.green,
                    command->data.text.blue, command->data.text.alpha);
                break;
            }
            case RENDER_COMMAND_TEXTURE: {
                uint32_t handle = command->data.texture.texture;
                if (handle == 0 || handle > SOFTWARE_MAX_TEXTURES ||
                    !s->textures[handle - 1].valid) { ok = false; break; }
                const SoftwareTexture *tex = &s->textures[handle - 1];
                float dw = command->data.texture.width * command->data.texture.scale_x;
                float dh = command->data.texture.height * command->data.texture.scale_y;
                float cx = command->data.texture.x;
                float cy = command->data.texture.y;
                software_blit_rect(s, tex, 0, 0, (float)tex->width, (float)tex->height,
                                   cx - dw / 2.0f, cy - dh / 2.0f, dw, dh,
                                   cx, cy, false, false,
                                   command->data.texture.rotation);
                break;
            }
            case RENDER_COMMAND_TEXTURE_REGION: {
                const RenderTextureRegionCommand *r = &command->data.texture_region;
                if (r->texture == 0 || r->texture > SOFTWARE_MAX_TEXTURES ||
                    !s->textures[r->texture - 1].valid ||
                    r->sx < 0 || r->sy < 0 || r->sw <= 0 || r->sh <= 0 ||
                    r->width <= 0 || r->height <= 0 ||
                    !isfinite(r->rotation)) { ok = false; break; }
                const SoftwareTexture *tex = &s->textures[r->texture - 1];
                if (r->sx + r->sw > tex->width || r->sy + r->sh > tex->height) {
                    ok = false;
                    break;
                }
                software_blit_rect(s, tex, r->sx, r->sy, r->sw, r->sh,
                                   r->x, r->y, r->width, r->height,
                                   r->x + r->width / 2.0f,
                                   r->y + r->height / 2.0f,
                                   r->flip_x, r->flip_y, r->rotation);
                break;
            }
            case RENDER_COMMAND_PUSH_CLIP:
                if (!software_push_clip(s, command->data.clip.x,
                                        command->data.clip.y,
                                        command->data.clip.width,
                                        command->data.clip.height))
                    ok = false;
                break;
            case RENDER_COMMAND_POP_CLIP:
                if (!software_pop_clip(s)) ok = false;
                break;
            case RENDER_COMMAND_PUSH_TRANSFORM:
                if (!software_push_transform(s, command->data.transform))
                    ok = false;
                break;
            case RENDER_COMMAND_POP_TRANSFORM:
                if (!software_pop_transform(s)) ok = false;
                break;
            default:
                ok = false;
                break;
        }
    }
    return ok;
}

static bool software_measure_text(void *raw, const char *text, float scale,
                                  float *width, float *height) {
    (void)raw;
    if (!text) return false;
    const unsigned char *cursor = (const unsigned char *)text;
    float measured_width = 0.0f;
    while (*cursor) {
        uint32_t codepoint = software_decode_utf8(&cursor);
        if (!codepoint) break;
        const RedenUiFontGlyph *glyph = software_ui_glyph(codepoint);
        measured_width += (float)glyph->advance * scale;
    }
    if (width) *width = measured_width;
    if (height) *height = (float)REDEN_UI_FONT_LINE_HEIGHT * scale;
    return true;
}

static bool software_mouse_pos(void *raw, int *mx, int *my) {
    SoftwareDriverState *s = raw;
    if (!s) return false;
    if (mx) *mx = s->mouse_x;
    if (my) *my = s->mouse_y;
    return true;
}

static bool software_set_cursor(void *raw, int cursor) {
    SoftwareDriverState *s = raw;
    if (!s || cursor < 0 || cursor >= 6) return false;
    s->cursor = cursor;
    if (s->cursor_callback)
        s->cursor_callback(s->cursor_user, cursor);
    return true;
}

static void software_get_size(void *raw, int *width, int *height) {
    SoftwareDriverState *s = raw;
    if (!s) { if (width) *width = 0; if (height) *height = 0; return; }
    if (width) *width = s->width;
    if (height) *height = s->height;
}

static bool software_set_size(void *raw, int width, int height) {
    SoftwareDriverState *s = raw;
    return software_resize(s, width, height);
}

static uint32_t software_store_texture(SoftwareDriverState *s,
                                       uint8_t *rgba, int width, int height) {
    if (!s || !rgba || width <= 0 || height <= 0) {
        free(rgba);
        return 0;
    }
    int slot = -1;
    for (int i = 0; i < SOFTWARE_MAX_TEXTURES; i++) {
        if (!s->textures[i].valid) { slot = i; break; }
    }
    if (slot < 0) {
        fprintf(stderr, "[SOFTWARE] Texture table full (%d max)\n",
                SOFTWARE_MAX_TEXTURES);
        free(rgba);
        return 0;
    }
    s->textures[slot].valid = true;
    s->textures[slot].pixels = rgba;
    s->textures[slot].width = width;
    s->textures[slot].height = height;
    return (uint32_t)(slot + 1);
}

static uint32_t software_load_texture(void *raw, const char *path) {
    SoftwareDriverState *s = raw;
    if (!s || !path) return 0;
    int width = 0, height = 0, channels = 0;
    stbi_uc *pixels = stbi_load(path, &width, &height, &channels, 4);
    if (!pixels) {
        fprintf(stderr, "[SOFTWARE] stbi_load failed for %s: %s\n",
                path, stbi_failure_reason());
        return 0;
    }
    return software_store_texture(s, pixels, width, height);
}

static uint32_t software_load_palette_texture(void *raw, const char *path,
                                              const RenderColorSwap *swaps,
                                              unsigned int count) {
    SoftwareDriverState *s = raw;
    if (!s || !path || count > 64) return 0;
    int width = 0, height = 0, channels = 0;
    stbi_uc *pixels = stbi_load(path, &width, &height, &channels, 4);
    if (!pixels) {
        fprintf(stderr, "[SOFTWARE] stbi_load failed for %s: %s\n",
                path, stbi_failure_reason());
        return 0;
    }
    for (size_t i = 0; i < (size_t)width * (size_t)height; i++) {
        stbi_uc *pixel = pixels + i * 4;
        if (!pixel[3]) continue;
        for (unsigned int j = 0; j < count; j++) {
            if (pixel[0] == swaps[j].from[0] &&
                pixel[1] == swaps[j].from[1] &&
                pixel[2] == swaps[j].from[2]) {
                memcpy(pixel, swaps[j].to, 3);
                break;
            }
        }
    }
    return software_store_texture(s, pixels, width, height);
}

static uint32_t software_gradient_atlas(void *raw) {
    SoftwareDriverState *s = raw;
    if (!s) return 0;
    const int width = 256, height = 259;
    uint8_t *pixels = calloc((size_t)width * (size_t)height, 4);
    if (!pixels) return 0;
    for (int x = 0; x < 256; x++) {
        uint8_t *p = pixels + (size_t)x * 4;
        p[0] = p[1] = p[2] = 255;
        p[3] = (uint8_t)(255 - x);
    }
    for (int y = 1; y < 256; y++) {
        uint8_t *p = pixels + ((size_t)y * width + 255) * 4;
        p[0] = p[1] = p[2] = 0;
        p[3] = (uint8_t)y;
    }
    pixels[255 * 4 + 3] = 0;
    for (int y = 1; y < 256; y++) {
        double h = (double)(y - 1) * 6.0 / 254.0;
        int sector = (int)h;
        double f = h - sector;
        double af = 1.0 - f;
        uint8_t *p = pixels + ((size_t)y * width + 254) * 4;
        double r = 0, g = 0, b = 0;
        switch (sector) {
            case 0: r = 1; g = f; b = 0; break;
            case 1: r = af; g = 1; b = 0; break;
            case 2: r = 0; g = 1; b = f; break;
            case 3: r = 0; g = af; b = 1; break;
            case 4: r = f; g = 0; b = 1; break;
            default: r = 1; g = 0; b = af; break;
        }
        p[0] = (uint8_t)(r * 255.0 + 0.5);
        p[1] = (uint8_t)(g * 255.0 + 0.5);
        p[2] = (uint8_t)(b * 255.0 + 0.5);
        p[3] = 255;
    }
    for (int row = 0; row < 3; row++) {
        for (int x = 0; x < 256; x++) {
            uint8_t *p = pixels + ((size_t)(256 + row) * width + x) * 4;
            p[0] = row == 0 ? (uint8_t)x : 0;
            p[1] = row == 1 ? (uint8_t)x : 0;
            p[2] = row == 2 ? (uint8_t)x : 0;
            p[3] = 255;
        }
    }
    return software_store_texture(s, pixels, width, height);
}

static void software_free_texture(void *raw, uint32_t texture) {
    SoftwareDriverState *s = raw;
    if (!s || texture == 0 || texture > SOFTWARE_MAX_TEXTURES) return;
    free(s->textures[texture - 1].pixels);
    memset(&s->textures[texture - 1], 0, sizeof(s->textures[texture - 1]));
}

static bool software_texture_valid(void *raw, uint32_t texture) {
    SoftwareDriverState *s = raw;
    return s && texture > 0 && texture <= SOFTWARE_MAX_TEXTURES &&
           s->textures[texture - 1].valid;
}

static bool software_texture_size(void *raw, uint32_t texture,
                                  int *width, int *height) {
    SoftwareDriverState *s = raw;
    if (!s || texture == 0 || texture > SOFTWARE_MAX_TEXTURES ||
        !s->textures[texture - 1].valid)
        return false;
    if (width) *width = s->textures[texture - 1].width;
    if (height) *height = s->textures[texture - 1].height;
    return true;
}

static const RenderDriver render_driver_software = {
    .name = "software",
    .available = software_available,
    .init = software_init,
    .shutdown = software_shutdown,
    .destroy = software_destroy,
    .begin_frame = software_begin_frame,
    .execute = software_execute,
    .end_frame = software_end_frame,
    .present = software_present,
    .measure_text = software_measure_text,
    .mouse_pos = software_mouse_pos,
    .set_cursor = software_set_cursor,
    .get_size = software_get_size,
    .set_size = software_set_size,
    .load_texture = software_load_texture,
    .load_palette_texture = software_load_palette_texture,
    .gradient_atlas = software_gradient_atlas,
    .free_texture = software_free_texture,
    .texture_valid = software_texture_valid,
    .texture_size = software_texture_size,
};

RenderDevice *render_device_create_software(int width, int height) {
    SoftwareDriverState *state = calloc(1, sizeof(*state));
    if (!state) return NULL;
    state->available = true;
    if (!software_resize(state, width, height)) {
        free(state);
        return NULL;
    }
    RenderDevice *device = render_device_create(&render_driver_software, state);
    if (!device) {
        software_destroy(state);
        return NULL;
    }
    return device;
}

bool render_device_is_software(const RenderDevice *device) {
    return device && device->driver == &render_driver_software;
}

const uint8_t *render_device_software_pixels(const RenderDevice *device) {
    if (!render_device_is_software(device)) return NULL;
    SoftwareDriverState *s = device->state;
    return s ? s->pixels : NULL;
}

bool render_device_software_pixel(const RenderDevice *device, int x, int y,
                                  uint8_t rgba[4]) {
    if (!render_device_is_software(device) || !rgba) return false;
    SoftwareDriverState *s = device->state;
    if (!s || !s->pixels || x < 0 || y < 0 || x >= s->width || y >= s->height)
        return false;
    memcpy(rgba, s->pixels + ((size_t)y * (size_t)s->width + (size_t)x) * 4, 4);
    return true;
}

void render_device_software_set_presenter(RenderDevice *device,
                                          RenderSoftwarePresenter presenter,
                                          void *user) {
    if (!render_device_is_software(device)) return;
    SoftwareDriverState *s = device->state;
    if (!s) return;
    s->presenter = presenter;
    s->presenter_user = user;
}

void render_device_software_set_mouse(RenderDevice *device, int x, int y) {
    if (!render_device_is_software(device)) return;
    SoftwareDriverState *s = device->state;
    if (!s) return;
    s->mouse_x = x;
    s->mouse_y = y;
}

void render_device_software_set_cursor_callback(
    RenderDevice *device, RenderSoftwareCursorCallback callback, void *user) {
    if (!render_device_is_software(device)) return;
    SoftwareDriverState *s = device->state;
    if (!s) return;
    s->cursor_callback = callback;
    s->cursor_user = user;
}

/* ============================ RECORDING ADAPTER ============================ */

typedef struct {
    int width;
    int height;
    int cursor;
    bool available;
    uint32_t next_texture;
} RecordingDriverState;

static bool recording_available(void *state) {
    RecordingDriverState *recording = (RecordingDriverState *)state;
    return recording && recording->available;
}

static bool recording_init(void *state, int width, int height,
                           const char *title) {
    (void)title;
    RecordingDriverState *recording = (RecordingDriverState *)state;
    if (!recording) return false;
    recording->width = width;
    recording->height = height;
    recording->available = true;
    return true;
}

static void recording_shutdown(void *state) {
    RecordingDriverState *recording = (RecordingDriverState *)state;
    if (recording) recording->available = false;
}

static void recording_destroy(void *state) {
    free(state);
}

static bool recording_begin_frame(void *state) {
    return recording_available(state);
}

static bool recording_execute(void *state,
                              const RenderCommandBuffer *commands) {
    return recording_available(state) && commands != NULL;
}

static bool recording_end_frame(void *state) {
    return recording_available(state);
}

static bool recording_present(void *state) {
    return recording_available(state);
}

static bool recording_measure_text(void *state, const char *text,
                                   float scale, float *width, float *height) {
    if (!recording_available(state) || !text) return false;
    if (width) *width = (float)strlen(text) * 8.0f * scale;
    if (height) *height = 8.0f * scale;
    return true;
}

static bool recording_mouse_pos(void *state, int *mx, int *my) {
    if (!recording_available(state)) return false;
    if (mx) *mx = 0;
    if (my) *my = 0;
    return true;
}

static bool recording_set_cursor(void *state, int cursor) {
    RecordingDriverState *recording = (RecordingDriverState *)state;
    if (!recording_available(recording) || cursor < 0 || cursor > 5)
        return false;
    recording->cursor = cursor;
    return true;
}

static void recording_get_size(void *state, int *width, int *height) {
    RecordingDriverState *recording = (RecordingDriverState *)state;
    if (!recording) {
        if (width) *width = 0;
        if (height) *height = 0;
        return;
    }
    if (width) *width = recording->width;
    if (height) *height = recording->height;
}

static bool recording_set_size(void *state, int width, int height) {
    RecordingDriverState *recording = (RecordingDriverState *)state;
    if (!recording_available(recording) || width <= 0 || height <= 0)
        return false;
    recording->width = width;
    recording->height = height;
    return true;
}

static uint32_t recording_load_texture(void *state, const char *path) {
    RecordingDriverState *recording = (RecordingDriverState *)state;
    if (!recording_available(recording) || !path) return 0;
    return recording->next_texture++;
}

static uint32_t recording_load_palette_texture(void *state, const char *path,
                                              const RenderColorSwap *swaps,
                                              unsigned int count) {
    (void)swaps;
    (void)count;
    return recording_load_texture(state, path);
}

static uint32_t recording_gradient_atlas(void *state) {
    RecordingDriverState *recording = (RecordingDriverState *)state;
    if (!recording_available(recording)) return 0;
    return recording->next_texture++;
}

static void recording_free_texture(void *state, uint32_t texture) {
    (void)state;
    (void)texture;
}

static bool recording_texture_valid(void *state, uint32_t texture) {
    RecordingDriverState *recording = (RecordingDriverState *)state;
    if (!recording_available(recording)) return false;
    return texture >= 1 && texture < recording->next_texture;
}

static bool recording_texture_size(void *state, uint32_t texture,
                                   int *width, int *height) {
    if (!recording_texture_valid(state, texture)) return false;
    if (width) *width = 256;
    if (height) *height = 256;
    return true;
}

static const RenderDriver render_driver_recording = {
    .name = "recording",
    .available = recording_available,
    .init = recording_init,
    .shutdown = recording_shutdown,
    .destroy = recording_destroy,
    .begin_frame = recording_begin_frame,
    .execute = recording_execute,
    .end_frame = recording_end_frame,
    .present = recording_present,
    .measure_text = recording_measure_text,
    .mouse_pos = recording_mouse_pos,
    .set_cursor = recording_set_cursor,
    .get_size = recording_get_size,
    .set_size = recording_set_size,
    .load_texture = recording_load_texture,
    .load_palette_texture = recording_load_palette_texture,
    .gradient_atlas = recording_gradient_atlas,
    .free_texture = recording_free_texture,
    .texture_valid = recording_texture_valid,
    .texture_size = recording_texture_size,
};

RenderDevice *render_device_create_recording(int width, int height) {
    RecordingDriverState *state = calloc(1, sizeof(*state));
    if (!state) return NULL;
    state->width = width;
    state->height = height;
    state->available = true;
    state->next_texture = 1;
    RenderDevice *device = render_device_create(&render_driver_recording, state);
    if (!device) free(state);
    return device;
}
