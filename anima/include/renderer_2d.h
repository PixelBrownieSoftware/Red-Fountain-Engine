#ifndef RENDERER_2D_H
#define RENDERER_2D_H

#include <stdbool.h>
#include <stdint.h>

/*
 * RENDERER_2D.H
 *
 * Minimal pluggable 2D renderer backend.
 *
 * C owns the graphics API (SDL3). REAL owns what to draw and when — including
 * the camera. Camera transforms (translation, rotation, zoom) are pure math
 * and belong in REAL, not C. C only draws at screen-space coordinates.
 *
 * A texture handle is an opaque uint32 returned by renderer_2d_load_texture.
 * REAL stores handles in entities or define-persistent state.
 *
 * When no backend is available (headless mode, or SDL3 not installed),
 * renderer_2d_create() returns NULL and renderer_2d_available() returns
 * false.
 */

typedef struct Renderer2D Renderer2D;
typedef uint32_t Renderer2DTexture;

#define RENDERER2D_TEXTURE_INVALID 0

/* Create a backend. Returns NULL if none is available. */
Renderer2D *renderer_2d_create(void);
void renderer_2d_destroy(Renderer2D **r);

/* Initialize window + graphics context. Standalone path creates its own window. */
bool renderer_2d_init(Renderer2D *r, int width, int height, const char *title);
/* Initialize a renderer attached to a platform-owned native window (opaque). */
bool renderer_2d_init_attached(Renderer2D *r, void *native_window,
                               int width, int height, const char *title);
/* Apply the engine window icon to a platform-owned native window (opaque). */
void renderer_2d_set_window_icon(void *native_window);

/* Shutdown graphics context + window. */
void renderer_2d_shutdown(Renderer2D *r);

/* Frame lifecycle. */
bool renderer_2d_begin_frame(Renderer2D *r);
bool renderer_2d_end_frame(Renderer2D *r);
bool renderer_2d_present(Renderer2D *r);

/* Scissor/clip stack (screen-space rectangles; pushed clips intersect). */
bool renderer_2d_push_clip(Renderer2D *r, float x, float y,
                           float width, float height);
bool renderer_2d_pop_clip(Renderer2D *r);
bool renderer_2d_reset_clip(Renderer2D *r);

/* Clear the screen. */
bool renderer_2d_clear(Renderer2D *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);

/* Texture management. */
Renderer2DTexture renderer_2d_load_texture(Renderer2D *r, const char *path);
typedef struct {
    uint8_t from[3];
    uint8_t to[3];
} Renderer2DColorSwap;
Renderer2DTexture renderer_2d_load_palette_texture(Renderer2D *r, const char *path,
                                                   const Renderer2DColorSwap *swaps,
                                                   unsigned int count);
void renderer_2d_free_texture(Renderer2D *r, Renderer2DTexture texture);
bool renderer_2d_texture_valid(Renderer2D *r, Renderer2DTexture texture);
bool renderer_2d_texture_size(Renderer2D *r, Renderer2DTexture texture,
                              int *width, int *height);

/* Font texture (embedded 8x8 bitmap font, uploaded at first use). */
Renderer2DTexture renderer_2d_font_texture(Renderer2D *r);

/* Procedural 256x259 HSV/colour-picker gradient atlas (no image file). */
Renderer2DTexture renderer_2d_gradient_atlas(Renderer2D *r);

/* Draw text using the embedded font.
 * src is in pixels of the font texture; dst in screen-space. */
bool renderer_2d_draw_text(Renderer2D *r, Renderer2DTexture font,
                           const char *text,
                           float x, float y,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           float scale);

/* Measure the pixel width/height of text at the given scale. */
bool renderer_2d_measure_text(Renderer2D *r, const char *text, float scale,
                              float *width, float *height);

/* Mouse position (screen-space). Returns false if no backend. */
bool renderer_2d_mouse_pos(Renderer2D *r, int *mx, int *my);

/* System cursor shapes for interactive editing affordances. */
typedef enum {
    RENDERER2D_CURSOR_DEFAULT = 0,
    RENDERER2D_CURSOR_EW_RESIZE,
    RENDERER2D_CURSOR_NS_RESIZE,
    RENDERER2D_CURSOR_NWSE_RESIZE,
    RENDERER2D_CURSOR_NESW_RESIZE,
    RENDERER2D_CURSOR_MOVE,
    RENDERER2D_CURSOR_COUNT
} Renderer2DCursor;

/* Set the active system cursor. Returns false without a backend. */
bool renderer_2d_set_cursor(Renderer2D *r, Renderer2DCursor cursor);

/* Draw a texture at screen-space coordinates.
 * rotation is in radians. scale defaults to 1.0. No tint, no source rect. */
bool renderer_2d_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                              float x, float y, float w, float h,
                              float rotation, float scale_x, float scale_y);
bool renderer_2d_draw_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                     float sx, float sy, float sw, float sh,
                                     float x, float y, float w, float h);
bool renderer_2d_draw_texture_region_flipped(Renderer2D *r, Renderer2DTexture texture,
                                             float sx, float sy, float sw, float sh,
                                             float x, float y, float w, float h,
                                             bool flip_x, bool flip_y);
/* Rotation is in radians clockwise around the centre of the destination rectangle. */
bool renderer_2d_draw_texture_region_rotated(Renderer2D *r, Renderer2DTexture texture,
                                             float sx, float sy, float sw, float sh,
                                             float x, float y, float w, float h,
                                             bool flip_x, bool flip_y, float rotation);
bool renderer_2d_image_pixel(const char *path, int x, int y, uint8_t rgba[4]);
bool renderer_2d_image_size(const char *path, int *width, int *height);

/* Draw a filled or outline rectangle at screen-space coordinates. */
bool renderer_2d_draw_rect(Renderer2D *r, float x, float y, float w, float h,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           bool filled);

/* Draw a straight line at screen-space coordinates. Thickness is in pixels. */
bool renderer_2d_draw_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                           float thickness,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha);

/* Is a backend available? */
bool renderer_2d_available(void);

/* Get the logical window size. */
void renderer_2d_size(Renderer2D *r, int *width, int *height);

/* Resize an initialized interactive window; false without an SDL backend. */
bool renderer_2d_set_size(Renderer2D *r, int width, int height);

#endif // RENDERER_2D_H
