# 2D Renderer — Architecture

## Design principle

**C owns the graphics API; REAL owns everything else — including the camera.**

Camera transforms (translation, rotation, zoom) are pure math. Math belongs in
REAL, not C. C only draws at screen-space coordinates. If you want a camera,
write a REAL function that converts world coordinates to screen coordinates
before calling `renderer-draw-texture` or `renderer-draw-rect`.

**Shaders are not needed** for a 2D renderer at this stage. SDL3's 2D render
API handles everything (color tint, alpha, additive/mod blend modes). Adding
shaders would add massive complexity for no benefit. Keep it in mind for later
(palette swaps, outline, wavy effects), but don't implement yet.

## Files

| File | Purpose |
|------|---------|
| `anima/include/renderer_2d.h` | Minimal backend interface |
| `anima/src/renderer_2d.c` | SDL3 backend; stub when `REDEN_HAVE_SDL3` is not defined |
| `anima/include/stb_image.h` | PNG/JPG/BMP/TGA/GIF/PSD/PNM image loader (public domain, single header) |
| `anima/src/renderer_bindings.c` | REAL builtins |
| `anima/include/math_bindings.h` | Math builtin declarations |
| `anima/src/math_bindings.c` | sin, cos, tan, atan2, sqrt, pow (libm wrappers) |
| `anima/include/platform_module.h` | `PlatformModule` vtable |
| `anima/src/platform_module_renderer.c` | Renderer module adapter |

## Backend interface

The `Renderer2D` type is opaque. SDL types never leak out of `renderer_2d.c`.
The backend provides:

- `renderer_2d_create()` / `renderer_2d_destroy()` — allocate/free
- `renderer_2d_init(width, height, title)` — create window + graphics context
- `renderer_2d_shutdown()` — tear down
- `renderer_2d_begin_frame()` / `renderer_2d_end_frame()` / `renderer_2d_present()` — frame lifecycle
- `renderer_2d_clear(r, g, b, a)` — clear screen
- `renderer_2d_load_texture(path)` → handle — upload image to GPU (PNG, BMP, etc. via stb_image)
- `renderer_2d_free_texture(handle)` — release GPU texture
- `renderer_2d_draw_texture(handle, x, y, w, h, rotation, scale_x, scale_y)` — draw at screen-space coords
- `renderer_2d_draw_rect(x, y, w, h, r, g, b, a, filled)` — draw rectangle at screen-space coords
- `renderer_2d_draw_line(x1, y1, x2, y2, thickness, r, g, b, a)` — draw straight line at screen-space coords
- `renderer_2d_font_texture()` → handle — embedded 8x8 bitmap font, uploaded on first use
- `renderer_2d_draw_text(font, text, x, y, r, g, b, a, scale)` — draw text using embedded font
- `renderer_2d_mouse_pos(&mx, &my)` → bool — get mouse position (screen-space)
- `renderer_2d_available()` — is a backend compiled in?
- `renderer_2d_size(r, &w, &h)` — window dimensions

When SDL3 is not installed, a stub backend is compiled instead: all calls
return `false`/nil, `renderer_2d_available()` returns `false`. This lets the
engine build and run headless without SDL3.

## Texture loading (PNG support)

`renderer-load-texture` uses **stb_image** — a single public-domain header
(`anima/include/stb_image.h`) that supports PNG, BMP, TGA, JPEG, GIF, PSD,
PNM, and HDR. No external dependencies (unlike SDL3_image which needs to be
installed separately).

stb_image is:
- **Stable**: widely used in games and tools for over a decade
- **Modifiable**: it's one header file; you can edit it directly if needed
- **Dependency-free**: no zlib, no libpng, just standard C

Example REAL usage:

```lisp
(define player-sprite nil)

(define (init)
  (set! player-sprite (renderer-load-texture "assets/sprites/player.png")))

(define (update)
  (renderer-clear 20 24 32 255)
  (renderer-draw-texture player-sprite 100 100 32 32))
```

## Camera is in REAL

The camera is not in C. It's just math:

```lisp
(define (apply-camera wx wy cam-x cam-y cam-zoom cam-rot screen-w screen-h)
  (let ((dx (- wx cam-x))
        (dy (- wy cam-y))
        (cr (cos (* cam-rot -1)))
        (sr (sin (* cam-rot -1))))
    (list (+ (* (- (* dx cr) (* dy sr)) cam-zoom) (/ screen-w 2))
          (+ (* (+ (* dx sr) (* dy cr)) cam-zoom) (/ screen-h 2)))))
```

Uses `sin`/`cos` from the math builtins.

## Math builtins

| Builtin | Signature | Description |
|---------|-----------|-------------|
| `sin` | (x) → number | Sine (radians) |
| `cos` | (x) → number | Cosine (radians) |
| `tan` | (x) → number | Tangent (radians) |
| `atan2` | (y x) → number | Arc tangent of y/x |
| `sqrt` | (x) → number | Square root |
| `pow` | (base exp) → number | Base raised to exp |

All call libm — fast and correct.

## Text rendering

Uses an embedded 8x8 bitmap font (printable ASCII 32-126). The font is uploaded
to a GPU texture on first use; `renderer-draw-text` draws each character as a
textured quad.

```lisp
(renderer-draw-text "Hello, World" 10 10 255 255 255 255 1.0)
```

Arguments: `text x y [r g b a scale]`
- `scale`: 1.0 = 8 pixels tall, 2.0 = 16 pixels tall, etc.
- Color: 0..255 each channel

No SDL3_ttf dependency — if you need scalable fonts, load a font atlas PNG
with `renderer-load-texture` and draw characters manually with
`renderer-draw-texture`.

## Input hit-testing

`renderer-mouse-pos` returns `(x y)` in screen-space coordinates. REAL can do
hit-testing by comparing mouse position against rect bounds:

```lisp
(define (mouse-over? x y w h)
  (let ((pos (renderer-mouse-pos)))
    (and (>= (car pos) x)
         (< (car pos) (+ x w))
         (>= (cadr pos) y)
         (< (cadr pos) (+ y h)))))
```

## Focus / keyboard navigation

Not yet implemented. Controller-based navigation is crude; if needed, expose
keyboard/gamepad state from `input_manager.c` as REAL builtins and let REAL
handle focus order. This is deliberately left out — add it when you have a
specific UI that needs it.

## Pluggable backends

The interface is designed so additional backends can be added behind the same
`Renderer2D` type (e.g., software renderer, Vulkan backend). C compiles in one
backend at a time via `REDEN_HAVE_SDL3`; REAL never knows which backend is
active.

## Headless mode

`--headless` never initializes SDL3 or the renderer. All draw/text/mouse
builtins return nil/false. The headless game loop runs REAL `update` ticks
deterministically and is suitable for automated tests.

## Current limitations

- No font scaling beyond integer scale (use larger font texture for HD)
- No word wrapping or text alignment — REAL handles layout
- No per-character color — whole string is one color
- No keyboard/gamepad input builtins yet
- No focus/navigation system
