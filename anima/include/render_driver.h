#ifndef RENDER_DRIVER_H
#define RENDER_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * RENDER_DRIVER.H
 *
 * Renderer/driver-agnostic C display command buffer and driver interface.
 *
 * REAL UI and game code enqueue renderer-neutral draw commands (rect, line,
 * text, image regions, clear). At frame end a RenderDriver consumes the
 * command buffer. SDL3 is one adapter (wrapping renderer_2d.c); a recording
 * driver is provided for headless tests and future backends can implement the
 * same vtable without exposing backend types to REAL.
 */

typedef struct RenderCommandBuffer RenderCommandBuffer;
typedef struct RenderDevice RenderDevice;

typedef enum {
    RENDER_COMMAND_CLEAR = 0,
    RENDER_COMMAND_RECT,
    RENDER_COMMAND_LINE,
    RENDER_COMMAND_TEXT,
    RENDER_COMMAND_TEXTURE,
    RENDER_COMMAND_TEXTURE_REGION,
    RENDER_COMMAND_PUSH_CLIP,
    RENDER_COMMAND_POP_CLIP,
    RENDER_COMMAND_PUSH_TRANSFORM,
    RENDER_COMMAND_POP_TRANSFORM
} RenderCommandKind;

typedef struct {
    float x;
    float y;
    float width;
    float height;
} RenderClipCommand;

typedef struct {
    float a, b, c, d, e, f;
} RenderTransform2D;

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
} RenderClearCommand;

typedef struct {
    float x;
    float y;
    float width;
    float height;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
    bool filled;
} RenderRectCommand;

typedef struct {
    float x1;
    float y1;
    float x2;
    float y2;
    float thickness;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
} RenderLineCommand;

typedef struct {
    float x;
    float y;
    float scale;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
    size_t text_offset;
    size_t text_length;
} RenderTextCommand;

typedef struct {
    uint32_t texture;
    float x;
    float y;
    float width;
    float height;
    float rotation;
    float scale_x;
    float scale_y;
} RenderTextureCommand;

typedef struct {
    uint32_t texture;
    float sx;
    float sy;
    float sw;
    float sh;
    float x;
    float y;
    float width;
    float height;
    float rotation;
    bool flip_x;
    bool flip_y;
} RenderTextureRegionCommand;

typedef struct {
    RenderCommandKind kind;
    union {
        RenderClearCommand clear;
        RenderRectCommand rect;
        RenderLineCommand line;
        RenderTextCommand text;
        RenderTextureCommand texture;
        RenderTextureRegionCommand texture_region;
        RenderClipCommand clip;
        RenderTransform2D transform;
    } data;
} RenderCommand;

struct RenderCommandBuffer {
    RenderCommand *commands;
    size_t count;
    size_t capacity;
    char *text;
    size_t text_used;
    size_t text_capacity;
};

void render_command_buffer_init(RenderCommandBuffer *buffer);
void render_command_buffer_destroy(RenderCommandBuffer *buffer);
void render_command_buffer_clear(RenderCommandBuffer *buffer);
const char *render_command_text(const RenderCommandBuffer *buffer,
                                const RenderCommand *command);
bool render_command_buffer_push_clear(RenderCommandBuffer *buffer,
                                      uint8_t red, uint8_t green,
                                      uint8_t blue, uint8_t alpha);
bool render_command_buffer_push_rect(RenderCommandBuffer *buffer,
                                     float x, float y, float width, float height,
                                     uint8_t red, uint8_t green,
                                     uint8_t blue, uint8_t alpha,
                                     bool filled);
bool render_command_buffer_push_line(RenderCommandBuffer *buffer,
                                     float x1, float y1, float x2, float y2,
                                     float thickness,
                                     uint8_t red, uint8_t green,
                                     uint8_t blue, uint8_t alpha);
bool render_command_buffer_push_text(RenderCommandBuffer *buffer,
                                     const char *text,
                                     float x, float y, float scale,
                                     uint8_t red, uint8_t green,
                                     uint8_t blue, uint8_t alpha);
bool render_command_buffer_push_texture(RenderCommandBuffer *buffer,
                                        uint32_t texture,
                                        float x, float y,
                                        float width, float height,
                                        float rotation,
                                        float scale_x, float scale_y);
bool render_command_buffer_push_texture_region(RenderCommandBuffer *buffer,
                                               uint32_t texture,
                                               float sx, float sy,
                                               float sw, float sh,
                                               float x, float y,
                                               float width, float height,
                                               bool flip_x, bool flip_y,
                                               float rotation);
bool render_command_buffer_push_clip(RenderCommandBuffer *buffer,
                                     float x, float y,
                                     float width, float height);
bool render_command_buffer_pop_clip(RenderCommandBuffer *buffer);
bool render_command_buffer_push_transform(RenderCommandBuffer *buffer,
                                          RenderTransform2D transform);
bool render_command_buffer_pop_transform(RenderCommandBuffer *buffer);

typedef struct {
    uint8_t from[3];
    uint8_t to[3];
} RenderColorSwap;

typedef struct RenderDriver {
    const char *name;

    /* Lifecycle. destroy releases driver state when the device is destroyed. */
    bool (*available)(void *state);
    bool (*init)(void *state, int width, int height, const char *title);
    void (*shutdown)(void *state);
    void (*destroy)(void *state);

    /* Frame lifecycle and command-buffer execution. */
    bool (*begin_frame)(void *state);
    bool (*execute)(void *state, const RenderCommandBuffer *commands);
    bool (*end_frame)(void *state);
    bool (*present)(void *state);

    /* Driver capabilities that cannot be pure draw commands. */
    bool (*measure_text)(void *state, const char *text, float scale,
                         float *width, float *height);
    bool (*mouse_pos)(void *state, int *mx, int *my);
    bool (*set_cursor)(void *state, int cursor);
    void (*get_size)(void *state, int *width, int *height);
    bool (*set_size)(void *state, int width, int height);
    uint32_t (*load_texture)(void *state, const char *path);
    uint32_t (*load_palette_texture)(void *state, const char *path,
                                     const RenderColorSwap *swaps,
                                     unsigned int count);
    uint32_t (*gradient_atlas)(void *state);
    void (*free_texture)(void *state, uint32_t texture);
    bool (*texture_valid)(void *state, uint32_t texture);
    bool (*texture_size)(void *state, uint32_t texture,
                         int *width, int *height);
} RenderDriver;

RenderDevice *render_device_create(const RenderDriver *driver, void *state);
RenderDevice *render_device_create_sdl(void);
/* Create an SDL-backed RenderDevice attached to a platform-owned window. */
RenderDevice *render_device_create_sdl_attached(void *native_window,
                                                int width, int height,
                                                const char *title);
RenderDevice *render_device_create_recording(int width, int height);

/* Custom CPU/software renderer: RGBA8888 framebuffer + embedded 8x8 font. */
typedef void (*RenderSoftwarePresenter)(void *user, const uint8_t *pixels,
                                        int width, int height);
typedef void (*RenderSoftwareCursorCallback)(void *user, int cursor);
RenderDevice *render_device_create_software(int width, int height);
bool render_device_is_software(const RenderDevice *device);
const uint8_t *render_device_software_pixels(const RenderDevice *device);
bool render_device_software_pixel(const RenderDevice *device, int x, int y,
                                  uint8_t rgba[4]);
void render_device_software_set_presenter(RenderDevice *device,
                                          RenderSoftwarePresenter presenter,
                                          void *user);
void render_device_software_set_mouse(RenderDevice *device, int x, int y);
void render_device_software_set_cursor_callback(
    RenderDevice *device, RenderSoftwareCursorCallback callback, void *user);
void render_device_destroy(RenderDevice **device);

const char *render_device_driver_name(const RenderDevice *device);
const RenderCommandBuffer *render_device_commands(const RenderDevice *device);
size_t render_device_submit_count(const RenderDevice *device);
bool render_device_available(const RenderDevice *device);
bool render_device_init(RenderDevice *device, int width, int height,
                        const char *title);
void render_device_shutdown(RenderDevice *device);
bool render_device_begin_frame(RenderDevice *device);
bool render_device_submit(RenderDevice *device);
bool render_device_end_frame(RenderDevice *device);
bool render_device_present(RenderDevice *device);

bool render_device_clear(RenderDevice *device,
                         uint8_t red, uint8_t green,
                         uint8_t blue, uint8_t alpha);
bool render_device_draw_rect(RenderDevice *device,
                             float x, float y, float width, float height,
                             uint8_t red, uint8_t green,
                             uint8_t blue, uint8_t alpha, bool filled);
bool render_device_draw_line(RenderDevice *device,
                             float x1, float y1, float x2, float y2,
                             float thickness,
                             uint8_t red, uint8_t green,
                             uint8_t blue, uint8_t alpha);
bool render_device_draw_text(RenderDevice *device, const char *text,
                             float x, float y,
                             uint8_t red, uint8_t green,
                             uint8_t blue, uint8_t alpha, float scale);
bool render_device_draw_texture(RenderDevice *device, uint32_t texture,
                                float x, float y, float width, float height,
                                float rotation, float scale_x, float scale_y);
bool render_device_draw_texture_region(RenderDevice *device, uint32_t texture,
                                       float sx, float sy, float sw, float sh,
                                       float x, float y, float width, float height,
                                       bool flip_x, bool flip_y, float rotation);
bool render_device_push_clip(RenderDevice *device, float x, float y,
                             float width, float height);
bool render_device_pop_clip(RenderDevice *device);
bool render_device_push_transform(RenderDevice *device, float tx, float ty,
                                  float rotation, float scale_x, float scale_y);
bool render_device_pop_transform(RenderDevice *device);

bool render_device_texture_valid(RenderDevice *device, uint32_t texture);
bool render_device_texture_size(RenderDevice *device, uint32_t texture,
                                int *width, int *height);
uint32_t render_device_load_texture(RenderDevice *device, const char *path);
uint32_t render_device_load_palette_texture(RenderDevice *device,
                                            const char *path,
                                            const RenderColorSwap *swaps,
                                            unsigned int count);
uint32_t render_device_gradient_atlas(RenderDevice *device);
void render_device_free_texture(RenderDevice *device, uint32_t texture);
bool render_device_measure_text(RenderDevice *device, const char *text,
                                float scale, float *width, float *height);
bool render_device_mouse_pos(RenderDevice *device, int *mx, int *my);
bool render_device_set_cursor(RenderDevice *device, int cursor);
void render_device_get_size(RenderDevice *device, int *width, int *height);
bool render_device_set_size(RenderDevice *device, int width, int height);

#endif // RENDER_DRIVER_H
