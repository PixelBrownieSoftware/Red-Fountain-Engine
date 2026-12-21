# RedFountainEngine Architecture

## Overview

RedFountainEngine is a split-layer architecture game engine designed to minimize the C backend and maximize live-editing capability through a Lisp-based scripting layer.

```
┌─────────────────────────────────────────────────────────────┐
│                    ARBITER (Lisp/REAL)                      │
│  Game Logic | Entities | Components | Rendering Commands   │
│                 (Hot-reloadable, No Recompile)              │
└──────────────────────────────┬──────────────────────────────┘
                               │
                        (Function Calls)
                               │
┌──────────────────────────────▼──────────────────────────────┐
│                      ANIMA (C + SDL3)                       │
│  Window | I/O | Input Polling | Rendering API Bindings     │
│              (Minimal, Stable Backend)                      │
└─────────────────────────────────────────────────────────────┘
```

## Philosophy

### Alan Kay Object-Oriented Programming

Traditional OOP with rigid class hierarchies is replaced by **message-passing between objects** with no predetermined structure. This matches Alan Kay's original vision:

- Objects are autonomous agents
- Communication via messages (function calls with data)
- Composition over inheritance
- Dynamic dispatch at runtime

**Benefit:** Easy addition of new behaviors without modifying existing code. Perfect for game entities with dynamic components.

### No Recompile Cycles

The core innovation: Lisp code (Arbiter) lives in separate files and **reloads when changed**. No edit→compile→test loop.

- Lisp interpreter watches config and game code files
- On change, reloads only the modified module
- Persistent state (entities, components) survives reload
- Immediate feedback in running game

### Minimal C Backend (Anima)

The C layer (Anima) handles **only**:
- SDL3 windowing and event loop
- File I/O operations
- Low-level input polling
- Rendering API calls (OpenGL/Vulkan)

**Everything else** (game logic, rendering commands, entity management) lives in Lisp. This minimizes C code burden and reduces bugs.

## Project Structure

### `/anima/`

The C backend layer. Pure C, minimal dependencies (eventually just SDL3).

```
anima/
├── include/
│   ├── io_system.h         # File I/O, asset caching, file watching
│   ├── input_manager.h     # Input abstraction (keyboard, mouse, gamepad)
│   ├── platform_module.h   # Module vtable registry
│   ├── renderer_2d.h       # 2D renderer backend
└── src/
    ├── io_system.c
    ├── input_manager.c
    ├── platform_modules.c
    ├── renderer_2d.c
```

**Design principles:**
- No dynamic allocation for hot-reload (memory must survive reload)
- Type-safe interfaces
- Minimal state; expose raw data to Lisp
- POSIX compatible (Linux, Windows via shim)

### `/arbiter/`

The Lisp scripting layer (future). Will contain REAL language implementation, standard library, and example game code.

```
arbiter/
├── src/
│   ├── interpreter.c     # REAL Lisp evaluator
│   ├── environment.c     # Symbol table, variable binding
│   └── builtin.c         # Builtin functions (print, +, *, define, etc.)
├── include/
│   └── real.h            # Public Lisp API
└── stdlib/
    ├── core.real         # Basic functions
    ├── entities.real     # Entity system
    └── game.real         # Game-loop hooks
```

### `/examples/`

Example configurations and games.

```
examples/
├── config/
│   └── engine.real       # Window, input bindings, asset paths
├── lib/                  # Reusable REAL libraries
└── game/
    └── main.real         # Example game code
```

### `/docs/`

Architecture and design documentation.

```
docs/
├── ARCHITECTURE.md       # This file
├── REAL_SPEC.md         # Lisp language specification
├── PHASES.md            # Development roadmap
└── HOT_RELOAD.md        # Reload implementation details
```

## Phase 0: Foundation (Complete)

### I/O System (`io_system.h/c`)

**Purpose:** Abstract file operations and provide caching for game assets.

**Key Features:**
- `io_load_file()`: Load file by relative path
- `io_save_file()`: Save file (for saves, configs, etc.)
- `io_load_asset()`: Load with caching and reference counting
- `io_unload_asset()`: Release when use_count reaches 0
- `io_resolve_path()`: Convert relative paths to absolute
- `io_poll_changes()`: Detect file modifications for hot-reload
- File watching stubs (inotify integration later)

**Design:**
- Stateful `IOSystem` struct manages asset cache
- Reference counting prevents premature unload
- Modified time tracking for hot-reload detection
- Future: inotify on Linux, SetWindowsHookEx on Windows

**Example Usage (Lisp):**
```lisp
(let ((config (read-data-file "examples/config/engine.real")))
  (nth 0 config))
```

### Configuration Data (`examples/config/engine.real`)

**Purpose:** Describe engine configuration as passive REAL data.

**Key Features:**
- S-expression data loaded with `read-data-file`/`lisp_read_data_file()`
- No evaluation; REAL owns the data schema and C reads the parsed values
- Supports nested lists, strings, symbols, numbers and booleans
- Hot-reloadable through the engine file watcher

**Design:**
- The C host reads only the configuration entries it needs
- Game policy and configuration helpers stay in REAL
- Comments use the normal REAL `;` syntax

**Example Data:**
```lisp
((modules renderer file-io)
 (window (title "RedenFountain") (width 1280) (height 720)
          (fullscreen #f) (vsync #t) (frame-cap 60))
 (input (deadzone-stick 0.15) (deadzone-trigger 0.1)
        (bindings ((move-forward "w") (jump "space")))))
```

### Platform Driver (`platform_driver.h/c`)

**Purpose:** Compile-time selected window, event loop, input translation and
platform-services backend (`platform_sdl.c` or `platform_headless.c`). It owns
the native window and supplies neutral `InputEvent`/`InputState` updates; SDL
types stay inside `platform_sdl.c`. `REDEN_PLATFORM_BACKEND=SDL|HEADLESS`
selects the compiled adapter. `RenderDriver` attaches to the platform window.

### Input Manager (`input_manager.h/c`)

**Purpose:** Platform-neutral keyboard, mouse, and gamepad state.

**Key Features:**
- Keyboard: 50+ common keys (A-Z, 0-9, arrows, function keys)
- Mouse: Position, 3 buttons (left, middle, right)
- Gamepad: Up to 4 controllers, buttons, analog sticks, triggers
- **Press/Release Detection:** Track button state changes (pressed this frame? released?)
- **Deadzone Handling:** Automatic threshold for analog sticks and triggers
- State management: platform drivers call `input_begin_frame()`, `input_handle_*()`, then `input_end_frame()`

**Design:**
- Stateful `InputState` tracks current and previous frame state
- Poll-based (not event-based) for consistency
- Minimal; just exposes state to Lisp
- Future: Rebindable actions via config

**Example Usage (C each frame):**
```c
platform_poll_events(ctx->platform, &input);
if (input_key_pressed(&input, KEY_A)) {
    printf("A pressed this frame\n");
}
if (input_gamepad_button_held(&input, 0, GAMEPAD_BUTTON_A)) {
    printf("Gamepad 0 A button held\n");
}
```

## Phase 1: Rendering (Future)

Minimal rendering layer exposing OpenGL/Vulkan to Lisp:
- Shader compilation and binding
- Mesh/texture loading
- Render command queue (populated by Lisp)
- Simple 3D math (Vec3, Mat4)

## Phase 2: Entity System (Future)

Lisp-based entity management:
- ECS-inspired (entities, components, systems)
- Dynamic component attachment
- Event system (entity created, died, collided)
- Transform hierarchy

## Phase 3: Editor (Future)

In-engine visual editor for:
- Levels (place entities, geometry)
- REAL code (syntax error prevention)
- Shader graphs

## Design Decisions

### Why Lisp?

1. **Code as Data:** S-expressions can be generated by GUI without syntax errors
2. **Homoiconicity:** Parsing and execution are identical; perfect for visual editors
3. **Dynamic:** No recompilation; interpreted and reloaded live
4. **Minimal Syntax:** Easier for visual editor to enforce correctness
5. **Metaprogramming:** Macros enable domain-specific languages (e.g., entity definitions)

### Why C for Backend?

1. **Performance:** System-level code needs speed
2. **Control:** Direct memory management for persistent state
3. **Compatibility:** SDL3 is C-based
4. **Stability:** Proven, boring backend while Lisp handles innovation

### Why Separate Layers?

1. **Concerns:** Rendering API changes don't touch game logic
2. **Reload:** Lisp reloads without C recompilation
3. **Testing:** Mock Anima layer for game logic tests
4. **Extensibility:** New game features added in Lisp without C rebuild

## Hot-Reload Strategy

### File Watching

Anima polls file modification times each frame via `io_poll_changes()`.

When a `.real` file changes:
1. Lisp interpreter is notified
2. Reloads and re-evaluates the file
3. Entity state persists (references maintained)
4. Game loop continues uninterrupted

### Persistent State

During reload, entities and their components must survive. Strategy:

- Lisp maintains object identity (memory pointers)
- Code changes (function definitions) update in-place
- Entity list and properties preserved
- Only entity *behavior* (Lisp functions) updates

### Example

```lisp
; examples/config/engine.real - reloads on save
((player (speed 50) (jump-force 500)))
```

```lisp
; arbiter/platformer.real - reloads on save
(define (player-update player dt)
  (let ((speed 50))
    (move-entity player speed)))
```

Change speed from 50 → 75, save → instantly takes effect in running game.

## Future: REAL Language Specification

REAL (Red Energy Action Lisp) will be a minimal Lisp dialect designed for game scripting:

**Goals:**
- No syntax errors (visual editor generates valid code)
- Simple S-expression syntax: `(function arg1 arg2 ...)`
- Built-in forms: `define`, `lambda`, `if`, `let`, `cond`
- Game-domain functions: `entity-create`, `component-add`, `input-pressed`
- Rendering commands: `draw-mesh`, `set-transform`, `render-to-target`

**Example:**

```lisp
; Define a system that moves entities
(define (move-system entities dt)
  (for-each entities
    (lambda (entity)
      (let ((vel (get-component entity 'velocity)))
        (when vel
          (set-entity-position entity
            (vec3-add (get-entity-position entity)
                      (vec3-mul vel dt))))))))

; Hook into game loop
(register-system move-system)
```

No classes, no rigid hierarchies. Just functions and data. Perfect for live editing.

## References

**Inspiration:**
- Naughty Dog Jak & Daxter engine (Lisp scripting)
- Alan Kay's OOP philosophy (messaging)
- Lisp in Small Pieces (Paul Graham)
- Clojure (practical functional Lisp)

**Existing Projects (Reference):**
- ArbiterEngine: Entity system, component patterns
- ManEngine: I/O and input abstractions
- GEL: Hot-reload architecture

---

**Status:** Phase 0 complete. Ready for Phase 1 (rendering).
