#include "render_driver.h"
#include "renderer_2d.h"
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

static bool sdl_driver_available(void *state) {
    return state != NULL && renderer_2d_available();
}

static bool sdl_driver_init(void *state, int width, int height,
                            const char *title) {
    return renderer_2d_init((Renderer2D *)state, width, height, title);
}

static void sdl_driver_shutdown(void *state) {
    renderer_2d_shutdown((Renderer2D *)state);
}

static void sdl_driver_destroy(void *state) {
    Renderer2D *renderer = (Renderer2D *)state;
    renderer_2d_destroy(&renderer);
}

static bool sdl_driver_begin_frame(void *state) {
    return renderer_2d_begin_frame((Renderer2D *)state);
}

static bool sdl_driver_execute(void *state,
                               const RenderCommandBuffer *commands) {
    Renderer2D *renderer = (Renderer2D *)state;
    if (!renderer || !commands) return false;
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
            case RENDER_COMMAND_RECT:
                step = renderer_2d_draw_rect(
                    renderer,
                    command->data.rect.x, command->data.rect.y,
                    command->data.rect.width, command->data.rect.height,
                    command->data.rect.red, command->data.rect.green,
                    command->data.rect.blue, command->data.rect.alpha,
                    command->data.rect.filled);
                break;
            case RENDER_COMMAND_LINE:
                step = renderer_2d_draw_line(
                    renderer,
                    command->data.line.x1, command->data.line.y1,
                    command->data.line.x2, command->data.line.y2,
                    command->data.line.thickness,
                    command->data.line.red, command->data.line.green,
                    command->data.line.blue, command->data.line.alpha);
                break;
            case RENDER_COMMAND_TEXT: {
                const char *text = render_command_text(commands, command);
                Renderer2DTexture font = renderer_2d_font_texture(renderer);
                step = text && font != RENDERER2D_TEXTURE_INVALID &&
                       renderer_2d_draw_text(
                           renderer, font, text,
                           command->data.text.x, command->data.text.y,
                           command->data.text.red, command->data.text.green,
                           command->data.text.blue, command->data.text.alpha,
                           command->data.text.scale);
                break;
            }
            case RENDER_COMMAND_TEXTURE:
                step = renderer_2d_draw_texture(
                    renderer,
                    (Renderer2DTexture)command->data.texture.texture,
                    command->data.texture.x, command->data.texture.y,
                    command->data.texture.width, command->data.texture.height,
                    command->data.texture.rotation,
                    command->data.texture.scale_x,
                    command->data.texture.scale_y);
                break;
            case RENDER_COMMAND_TEXTURE_REGION:
                step = renderer_2d_draw_texture_region_rotated(
                    renderer,
                    (Renderer2DTexture)command->data.texture_region.texture,
                    command->data.texture_region.sx,
                    command->data.texture_region.sy,
                    command->data.texture_region.sw,
                    command->data.texture_region.sh,
                    command->data.texture_region.x,
                    command->data.texture_region.y,
                    command->data.texture_region.width,
                    command->data.texture_region.height,
                    command->data.texture_region.flip_x,
                    command->data.texture_region.flip_y,
                    command->data.texture_region.rotation);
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
    return renderer_2d_end_frame((Renderer2D *)state);
}

static bool sdl_driver_present(void *state) {
    return renderer_2d_present((Renderer2D *)state);
}

static bool sdl_driver_measure_text(void *state, const char *text,
                                    float scale, float *width, float *height) {
    return renderer_2d_measure_text((Renderer2D *)state, text, scale,
                                    width, height);
}

static bool sdl_driver_mouse_pos(void *state, int *mx, int *my) {
    return renderer_2d_mouse_pos((Renderer2D *)state, mx, my);
}

static bool sdl_driver_set_cursor(void *state, int cursor) {
    if (cursor < 0 || cursor >= RENDERER2D_CURSOR_COUNT) return false;
    return renderer_2d_set_cursor((Renderer2D *)state,
                                  (Renderer2DCursor)cursor);
}

static void sdl_driver_get_size(void *state, int *width, int *height) {
    renderer_2d_size((Renderer2D *)state, width, height);
}

static bool sdl_driver_set_size(void *state, int width, int height) {
    return renderer_2d_set_size((Renderer2D *)state, width, height);
}

static uint32_t sdl_driver_load_texture(void *state, const char *path) {
    return (uint32_t)renderer_2d_load_texture((Renderer2D *)state, path);
}

static uint32_t sdl_driver_load_palette_texture(void *state, const char *path,
                                                const RenderColorSwap *swaps,
                                                unsigned int count) {
    if (count > 64) return 0;
    Renderer2DColorSwap converted[64];
    for (unsigned int i = 0; i < count; i++) {
        memcpy(converted[i].from, swaps[i].from, 3);
        memcpy(converted[i].to, swaps[i].to, 3);
    }
    return (uint32_t)renderer_2d_load_palette_texture(
        (Renderer2D *)state, path, converted, count);
}

static uint32_t sdl_driver_gradient_atlas(void *state) {
    return (uint32_t)renderer_2d_gradient_atlas((Renderer2D *)state);
}

static void sdl_driver_free_texture(void *state, uint32_t texture) {
    renderer_2d_free_texture((Renderer2D *)state, (Renderer2DTexture)texture);
}

static bool sdl_driver_texture_valid(void *state, uint32_t texture) {
    return renderer_2d_texture_valid((Renderer2D *)state,
                                     (Renderer2DTexture)texture);
}

static bool sdl_driver_texture_size(void *state, uint32_t texture,
                                    int *width, int *height) {
    return renderer_2d_texture_size((Renderer2D *)state,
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
    RenderDevice *device = render_device_create(&render_driver_sdl, renderer);
    if (!device) {
        renderer_2d_destroy(&renderer);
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
    RenderDevice *device = render_device_create(&render_driver_sdl, renderer);
    if (!device) {
        renderer_2d_destroy(&renderer);
        return NULL;
    }
    return device;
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
