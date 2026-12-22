# 2D Renderer — Architecture

## Design principle

**C owns the graphics driver and command buffer; REAL owns draw/UI policy —
including the camera.**

REAL emits renderer-neutral draw primitives (`draw-clear`, `draw-rect`,
`draw-line`, `draw-text`, `draw-texture`, `draw-texture-region`). Those calls
append small commands to a C-side command buffer instead of talking to SDL
directly. At frame submit/end, the active `RenderDriver` consumes the buffer.
SDL3 is one adapter; a recording/headless adapter uses the same interface for
deterministic tests. No SDL types or pointers appear in REAL-facing APIs.

Camera transforms (translation, rotation, zoom) are pure math. Math belongs in
REAL, not C. C only draws at screen-space coordinates. If you want a camera,
write a REAL function that converts world coordinates to screen coordinates
before calling `draw-texture` or `draw-rect`.

**Shaders are not needed** for a 2D renderer at this stage. SDL3's 2D render
API handles everything (color tint, alpha, additive/mod blend modes). Adding
shaders would add massive complexity for no benefit. Keep it in mind for later
(palette swaps, outline, wavy effects), but don't implement yet.

## Files

| File | Purpose |
|------|---------|
| `anima/include/platform_driver.h` | Compile-time selected window/event/input/platform `PlatformDriver` |
| `anima/src/platform_driver.c` | Platform wrapper, compile-time backend dispatch |
| `anima/src/platform_sdl.c` | SDL3 platform adapter: window, events, input, clipboard, services, attached renderer |
| `anima/src/platform_x11.c` | Custom Linux/X11 platform backend (runtime-loaded libX11, no SDL/Xlib headers) |
| `anima/src/platform_win32.c` | Native Win32 platform backend paired with the software renderer |
| `anima/src/win32_entry.c` | Minimal PE entry point for the Clang/Wine Windows cross-build |
| `cmake/toolchains/windows-wine.cmake` | Clang + lld + Wine headers/import-libs Windows toolchain |
| `anima/src/platform_headless.c` | Headless/no-window platform backend |
| `anima/include/render_driver.h` | Renderer-neutral command buffer, `RenderDevice`/`RenderDriver` API and adapters |
| `anima/src/render_driver.c` | Command buffer, device dispatch, SDL3 adapter, software renderer and recording driver |
| `anima/src/bitmap_font.c` | Shared embedded 8x8 fallback font |
| `anima/include/ui_font.h`, `anima/src/ui_font.c` | Antialiased 16px DejaVu Sans bitmap font for the software renderer |
| `anima/src/image_info.c` | Shared image size/pixel reader for REAL builtins |
| `anima/src/stb_image_impl.c` | Single STB image implementation for all render backends |
| `anima/include/renderer_2d.h` | Low-level 2D backend interface (wrapped by the SDL driver) |
| `anima/src/renderer_2d.c` | SDL3 backend; stub when `REDEN_HAVE_SDL3` is not defined |
| `anima/include/stb_image.h` | PNG/JPG/BMP/TGA/GIF/PSD/PNM image loader (public domain, single header) |
| `archive/c-interpreter/anima/src/renderer_bindings.c` | REAL builtins; enqueues generic commands and exposes driver capabilities |
| `anima/include/math_bindings.h` | Math builtin declarations |
| `archive/c-interpreter/anima/src/math_bindings.c` | sin, cos, tan, atan2, sqrt, pow (libm wrappers) |
| `anima/include/platform_module.h` | `PlatformModule` vtable |
| `anima/src/platform_module_renderer.c` | Renderer module adapter over a `RenderDevice` |

## Command buffer and driver

`RenderCommandBuffer` stores a flat array of `RenderCommand` entries plus a
text arena. Command kinds are renderer-neutral:

- `RENDER_COMMAND_CLEAR` — clear colour (RGBA bytes)
- `RENDER_COMMAND_RECT` — position, size, RGBA and filled/outline flag
- `RENDER_COMMAND_LINE` — endpoints, thickness and RGBA
- `RENDER_COMMAND_TEXT` — screen position, scale, RGBA and text arena span
- `RENDER_COMMAND_TEXTURE` — texture handle, destination, rotation and scale
- `RENDER_COMMAND_TEXTURE_REGION` — source rectangle, destination, flips and rotation

`RenderDevice` owns the active command buffer, a driver pointer and opaque
driver state. Draw calls only append commands; they do not touch a graphics
backend. Frame lifecycle:

1. `render_device_begin_frame()` clears the previous command list and calls the
   driver's frame-begin hook.
2. Draw primitives enqueue commands.
3. `render_device_end_frame()` submits the buffer through the driver and calls
   its frame-end hook. `render_device_present()` presents the completed frame.
4. `render_device_submit()` submits the current buffer without ending the frame
   when a host wants explicit control.

The `RenderDriver` vtable covers frame lifecycle, command execution, and
capabilities that are not pure draw commands: text measurement, mouse position,
cursor selection, display size, texture loading/freeing/validation and the
procedural gradient atlas. `available`, `init`, `shutdown` and `destroy` own
driver lifetime. Adding a backend means implementing this vtable; REAL code and
UI libraries do not change.

## Adapters

### Compile-time platform selection

CMake selects one platform backend at configure time:

```sh
cmake --preset linux-debug                                  # SDL
cmake -S . -B build/headless -DREDEN_PLATFORM_BACKEND=HEADLESS
```

`REDEN_PLATFORM_BACKEND` accepts `SDL` (default), `X11`, `WIN32` or
`HEADLESS`. The
legacy `REDEN_WITH_SDL=OFF` maps to `HEADLESS`. Only the selected platform
adapter is compiled into Anima; headless and X11 builds do not include or link
SDL. `PlatformDriver` owns window creation, event polling, neutral input
translation, clipboard/text-input mode, random bytes and preference paths, and
creates the attached `RenderDevice`. `RenderDriver` remains responsible for
command-buffer execution and renderer capabilities. New window/backend systems
implement `PlatformDriver` (and may pair with their own `RenderDriver`) without
changing REAL.

`linux-x11` selects the custom X11 + software pair:
- `platform_x11.c` loads `libX11.so.6` at runtime via `dlopen`, creates the
  window and translates X11 keyboard/mouse/window/client events to neutral
  input. It implements CLIPBOARD selection ownership and requests
  (`UTF8_STRING`/`TEXT`/`STRING`/`TARGETS`), Xcursor font shapes for the
  cursor API, and XIM/Xutf8 text input (falling back to XLookupString when no
  input method is available).
- The software `RenderDriver` (`render_device_create_software()`) draws into a
  CPU RGBA8888 framebuffer (clear, rects, lines, alpha blending, antialiased
  16px DejaVu Sans bitmap text, textures, texture regions, palette swaps,
  gradient atlas, nested screen-space clip stack and full affine transform
  stack). The X11 platform installs a presenter callback that converts and
  sends the framebuffer with `XPutImage`, and sets `_NET_WM_ICON` from
  `redenfountaininteractivelogo.png`. The same driver is usable offscreen for
  pixel tests and exposes `render_device_software_pixels()` /
  `render_device_software_pixel()`.
- `tests/x11_platform_test.c` checks X11 window creation, software rendering,
  presenter execution, clip/transform pixels, clipboard, cursor, text-input
  mode, platform services and shutdown (skips cleanly if no X11 display is
  available).
- `platform_win32.c` implements the same `PlatformDriver` contract with Win32
  windows/messages, keyboard/mouse/wheel/Unicode text input, clipboard, cursor
  shapes, `BCryptGenRandom`, `%APPDATA%` paths and `StretchDIBits` software
  presentation. The `windows-wine` preset cross-compiles `game.exe` with
  Clang + lld using Wine's Windows headers/import libraries, no MinGW needed.

### SDL3 adapter

`platform_sdl.c` creates the SDL window and calls
`render_device_create_sdl_attached()` so the SDL `RenderDriver` renders into
that platform-owned window. The driver's `execute` maps each neutral command to
the matching `renderer_2d_*` call. SDL textures, fonts and rendering stay inside
`renderer_2d.c`; `render_device_create_sdl()` remains as a standalone
window-owning path for tests/tools, while the normal engine path attaches to
the platform window. When SDL3 is not compiled in, the stub backend builds and
reports unavailable.

The `Renderer2D` type remains opaque. Its low-level API provides create/destroy,
init/shutdown, frame lifecycle, clear, texture load/free/validate/size, image
sizing/pixel reading, palette-swap textures, gradient atlas, line/rect/texture/
text drawing, text measurement, mouse position, cursor and size control.

### Recording / headless adapter

`render_device_create_recording(width, height)` is a deterministic driver with
no SDL dependency. It initializes in memory, records submit counts, validates
monotonic texture handles, accepts every command, fixes text metrics at
8×8 pixels per glyph scaled by `scale`, and returns mouse `(0, 0)`. Tests can
inspect the command list through `render_device_commands(device)`,
`render_command_text()` and `render_device_submit_count()`. This is the
intended path for golden draw-list tests and future headless recording. See
`tests/render_driver_test.c`.

## REAL primitives

The command buffer also carries nested clip and transform stacks:
`RENDER_COMMAND_PUSH_CLIP`/`POP_CLIP` and
`RENDER_COMMAND_PUSH_TRANSFORM`/`POP_TRANSFORM`. Pushed clips intersect with
the current clip (transformed clip rectangles use their screen-space bounding
box); pushed transforms compose a 2D affine matrix
`x' = a*x + c*y + e, y' = b*x + d*y + f`. The software renderer implements
exact affine geometry and clipping in its rasterizer; the SDL adapter applies
the SDL clip stack and maps transforms onto its primitives (rotated rectangles
use their bounding box and text rotation is approximated).

Generic draw primitives are registered by `renderer_bindings_register()`:

- `(display-available?)` — `#t` when the active driver is available
- `(display-init width height title)` / `(display-shutdown)` — explicit
  lifecycle for tools/hosts
- `(display-begin-frame)` / `(display-end-frame)` / `(display-present)` —
  frame lifecycle; `(display-submit)` submits the current command list
- `(draw-clear r g b a)`
- `(draw-rect x y w h r g b a filled)`
- `(draw-line x1 y1 x2 y2 r g b a [thickness])`
- `(draw-text text x y r g b a scale)`
- `(draw-texture handle x y width height [rotation scale-x scale-y])`
- `(draw-texture-region handle sx sy sw sh x y width height [flip-x flip-y rotation])`
- `(draw-push-clip x y width height)` / `(draw-pop-clip)` — nested clip stack
- `(draw-push-transform tx ty [rotation [scale-x [scale-y]]])` /
  `(draw-pop-transform)` — nested affine translate/rotate/scale stack
- `(measure-text text scale)` — `(width height)` from the active driver
- `(display-mouse-pos)`, `(display-size)`, `(display-set-size width height)`,
  `(display-set-cursor name)`
- `(display-load-texture path)`, `(display-load-palette-texture path swaps)`,
  `(display-gradient-atlas)`, `(display-free-texture handle)`
- `(display-image-size path)`, `(display-image-pixel path x y)`

Colours are 0–255; rectangle `filled` is numeric 1/0. `display-set-size`
requires bounded integer dimensions (width 320–7680, height 240–4320).
`display-set-cursor` accepts `"default"`, `"ew-resize"`, `"ns-resize"`,
`"nwse-resize"`, `"nesw-resize"` or `"move"` and returns `#t`/`#f`.
`draw-texture` draws the entire image centered on `(x y)`; positive rotation
is clockwise. `draw-texture-region` draws a top-left destination rectangle
with nearest-neighbor scaling and validates the source rectangle against the
actual texture dimensions. `draw-image`/`draw-image-region` remain aliases of
the texture primitives.

The legacy `renderer-*` names (`renderer-clear`, `renderer-draw-rect`,
`renderer-draw-line`, `renderer-draw-text`, `renderer-draw-texture`,
`renderer-draw-texture-region`, `renderer-load-texture`, `renderer-mouse-pos`,
`renderer-size`, `renderer-set-size`, `renderer-set-cursor`,
`renderer-available?`, frame helpers, texture helpers and `measure-text`) are
kept as compatibility bindings. They route through the same `RenderDevice` and
command buffer, so existing projects keep working. New and migrated REAL code
uses the generic names; `examples/lib/text-ui.real` and engine examples/libs
have been migrated.

Example REAL usage:

```lisp
(define player-sprite nil)

(define (init)
  (set! player-sprite (display-load-texture "assets/sprites/player.png")))

(define (render)
  (draw-clear 20 24 32 255)
  (draw-texture player-sprite 100 100 32 32)
  (draw-rect 10 10 120 40 40 50 70 255 1)
  (draw-text "score" 20 20 255 255 255 255 1.0))
```

Inside the normal engine loop, `render` runs within the engine-owned frame; do
not call frame begin/end/present yourself. In headless/CLI builds the renderer
module is skipped and the bindings register without a backend; calls report
clean errors or unavailable status instead of touching SDL.

## Texture loading (PNG support)

`display-load-texture` / `renderer-load-texture` uses **stb_image** — a single
public-domain header (`anima/include/stb_image.h`) that supports PNG, BMP, TGA,
JPEG, GIF, PSD, PNM, and HDR. No external dependencies (unlike SDL3_image which
needs to be installed separately).

stb_image is:
- **Stable**: widely used in games and tools for over a decade
- **Modifiable**: it's one header file; you can edit it directly if needed
- **Dependency-free**: no zlib, no libpng, just standard C

`display-load-palette-texture` applies up to 64 exact RGB replacements while
preserving alpha. The caller must free handles; a freed handle must not be used
again because its slot can be reused. Avoid loading on every rendered frame.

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

Text is measured and drawn through the active driver. The software renderer
uses an antialiased 16px DejaVu Sans bitmap font (line height 19px; coverage
from `fonts/DejaVuSans.ttf`); the SDL adapter uses SDL3_ttf when compiled with
`REDEN_HAVE_TTF` and a font is available, otherwise an embedded 8×8 fallback;
the recording driver uses deterministic 8×8 metrics.

```lisp
(draw-text "Hello, World" 10 10 255 255 255 255 1.0)
```

Arguments: `text x y r g b a scale`
- `scale`: multiplies the active font size (software font: 16px/19px line
  height; SDL fallback: 8px; recording driver: 8px).
- Color: 0..255 each channel

No SDL3_ttf dependency is required — if you need scalable fonts, load a font
atlas PNG with `display-load-texture` and draw characters manually with
`draw-texture-region`.

## Input hit-testing

`display-mouse-pos` (or legacy `renderer-mouse-pos`) returns `(x y)` in
screen-space coordinates. REAL can do hit-testing by comparing mouse position
against rect bounds:

```lisp
(define (mouse-over? x y w h)
  (let ((pos (display-mouse-pos)))
    (and (>= (car pos) x)
         (< (car pos) (+ x w))
         (>= (cadr pos) y)
         (< (cadr pos) (+ y h)))))
```

## Focus / keyboard navigation

Not yet implemented. Controller-based navigation is crude; if needed, expose
keyboard/mouse state from `input_manager.c` as REAL builtins and let REAL
handle focus order. This is deliberately left out — add it when you have a
specific UI that needs it.

## Pluggable backends

Backends implement `RenderDriver` and are attached to a `RenderDevice` with
`render_device_create(driver, state)`. The SDL adapter wraps `Renderer2D`; the
recording adapter is built in; future software, Vulkan or web backends can
implement the same vtable without changing REAL code. C currently compiles the
SDL3 and stub `Renderer2D` paths via `REDEN_HAVE_SDL3`; REAL never knows which
backend is active.

## Headless mode

`--headless` and `--cli` never initialize the platform or renderer module. The
renderer builtins are still registered so compiled REAL projects resolve host
names, but without an active renderer calls return errors/false. Headless game
logic should keep draw calls out of `update` paths used by automated tests.
The recording driver is available to C tests and hosts that want deterministic
command recording without a window. `REDEN_PLATFORM_BACKEND=HEADLESS` is a
compile-time windowless build; `--headless`/`--cli` also work in SDL builds
without opening a window.

## Current limitations

- No font scaling beyond integer scale for the bitmap fallback (use a TTF font
  or larger atlas for HD)
- No word wrapping or text alignment in C — REAL handles layout
- No per-character color — whole string is one color
- No batched draw-call submission yet; the command buffer preserves order
- SDL adapter rotation for filled rectangles/text is approximate; the software
  renderer has exact affine geometry
- No focus/navigation system
