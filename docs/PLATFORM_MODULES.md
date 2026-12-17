# Platform Modules — Architecture

## Design principle

**`main.c` knows nothing about individual platform modules.** It iterates a
registry of `PlatformModule` vtables and loads whatever modules `engine.real`
config selects. Adding a new module (physics, networking, etc.) requires zero
changes to `main.c`.

## Files

| File | Purpose |
|------|---------|
| `anima/include/platform_module.h` | Vtable interface + registry functions |
| `anima/src/platform_modules.c` | Module registry + file-io module |
| `anima/src/platform_module_renderer.c` | Renderer module adapter |
| `anima/include/game_context.h` | `GameContext` with `LoadedModule[16]` array |

## The vtable

```c
struct PlatformModule {
    const char *name;          /* "renderer", "file-io", ... */

    void *(*create)(void);                              /* allocate backend */
    void (*destroy)(void **backend);                    /* free backend */
    bool (*init)(void *backend, struct GameContext *ctx); /* open device, etc. */
    void (*shutdown)(void *backend, struct GameContext *ctx);
    void (*register_bindings)(void *backend, struct lisp_env *env); /* REAL builtins */
    void (*frame_begin)(void *backend);                 /* optional: begin/clear */
    void (*render)(void *backend);                      /* optional: module-owned draw */
    void (*frame_end)(void *backend);                   /* optional: end/present */
};
```

Each module implements this vtable and is listed in the registry
(`platform_modules.c`). Modules that can't initialize (e.g. SDL3 absent)
return `false` from `init()` and are skipped by `main.c`.

## How main.c loads modules

1. Load `examples/config/engine.real` as passive S-expression data
2. Find the `(modules ...)` entry — a list of module names
3. For each registered module whose name appears in the config list:
   - `create()` → allocate backend
   - `init(backend, ctx)` → initialize (reads window config from `engine-config`)
   - `register_bindings(backend, env)` → expose REAL builtins
4. In the game loop, call each module's `frame_begin()`, then REAL `render`,
   then each module's `render()`, then each module's `frame_end()`
5. On shutdown, call `shutdown()` then `destroy()` in reverse order

## Config-driven selection

`examples/config/engine.real` lists active modules:

```lisp
((modules (renderer file-io))
 (window (title "RedenFountain") (width 1280) (height 720))
 ...)
```

Each module entry can be a bare symbol (`renderer`) or a list with a backend
override (`(renderer "sdl3")`). In headless mode, `renderer` is skipped
regardless of config.

## Module lifecycle

| Phase | Who calls | What happens |
|-------|-----------|--------------|
| create | main.c | Allocate backend state |
| init | main.c | Open SDL device, read window config |
| register_bindings | main.c | Expose `renderer-init`, `file-read`, etc. to REAL |
| frame_begin | main.c (each frame) | Open/clear frame (renderer only) |
| render | main.c (each frame) | Module-owned drawing after REAL `render` |
| frame_end | main.c (each frame) | End/present frame (renderer only) |
| shutdown | main.c (reverse order) | Close device, release resources |
| destroy | main.c (reverse order) | Free backend memory |

## REAL builtins per module

Modules register their own builtins into the Lisp environment. REAL never
knows which C module provides a builtin — it just calls `renderer-init`,
`file-read`, etc. Sound builtins live in the separate BlueFountainEngine
project.

## Adding a new module

1. Create `anima/include/<module>.h` (backend API)
2. Create `anima/src/<module>.c` (backend implementation)
3. Create `anima/src/platform_module_<module>.c` (vtable adapter)
4. Add the module interface to the registry in `platform_modules.c`
5. Rebuild — `main.c` needs no changes

Physics, networking, and other systems follow this same pattern. They stay in
REAL unless a hardware bottleneck requires a C module.
