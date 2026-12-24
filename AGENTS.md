# RedFountainEngine — agent instructions

Read this file before changing the repository. It applies to human and AI
contributors. `CLAUDE.md` points here.

## Core rules

1. **REAL owns behavior and content.** All runtime logic, UI/game policy, project
   content, configuration, manifests and structured data are `.real` files.
   Exceptions: C engine/platform code, binary assets/formats (PNG, fonts,
   `.resvsl`, models), and non-runtime repository tooling/docs (CMake files,
   Markdown, license, CI/tooling scripts).
2. **The engine repository is public and engine-only.** Never commit game/world
   projects, story content, private design notes, personal paths or private
   assets here. Worlds live in an external folder configured by
   `REDEN_WORLDS_DIR`. Never hardcode a personal absolute path in committed
   engine files.
3. **Use reusable modules.** Put shared models/helpers under `arbiter/real/` or
   `examples/lib/` and keep story/world-specific wiring in the world folder.
4. **Ask before destructive or ambiguous changes.** Preserve user work and
   existing local changes. Prefer best practices and explain tradeoffs when a
   decision affects architecture, licensing or public release.
5. **Do not use the C interpreter unless absolutely necessary.** The legacy C
   interpreter lives in `archive/c-interpreter/` and is an explicit opt-in
   compatibility/oracle path (`--real-runtime`, `--real-host-loop`,
   `--c-host-loop`, headless/CLI/oracle tests). Use the native REAL runtime and
   REAL evaluator/RVM by default; only touch or route work through the C
   interpreter for C-host/platform integration, explicit compatibility/oracle
   comparisons, or when a task truly requires it. Do not add new
   runtime/UI/compiler policy there; extend REAL under `arbiter/real/`,
   `examples/lib/`, or `compiler/`.
6. **REAL tests first; C is the matchup.** Write future REAL language, runtime,
   compiler, UI and library tests in REAL and run them on the REAL path. Use
   the C-hosted interpreter as a differential oracle/matchup, not as the only
   test implementation. Reserve C tests for C platform/render drivers, OS
   bindings, memory safety and host integration. See `TODO.md` for the public
   roadmap, including shrinking the C host and the native RISC-V backend tasks.
7. **Edit numbers directly, not with `+`/`-` buttons.** For numeric fields in
   UI, do not implement `+` and `-` stepper buttons. Let the user type the
   number directly or use a slider/scrubber instead.
8. **Treat REAL like a Lisp image with live reload.** `.real` files are
   interactive image code, not batch-only source. Prefer editing watched files
   in a running native game — saving triggers in-place reload while persistent
   state stays alive — and use the in-game REPL/reload hooks for incremental
   checks. Rebuild/relaunch the engine only when native C/platform/compiler
   runtime code or host wiring changes, not for ordinary `.real` edits. Never
   restart, rebuild or kill-and-relaunch the engine merely to apply a `.real`
   change; that destroys the Lisp-image workflow and persistent state.
9. **Edit real variables and structured records directly, not text blobs.**
   In editors, debug panels and UI, bind each control or field to the actual
   variable/entity field/structured record (direct numeric fields or sliders,
   toggles, selectors, individual list rows). Do not replace structured editing
   with a packed text mini-language that is parsed on Apply — e.g.
   `mood:player:calm_excited:0.03;trait:player:kiki:nasty_nice:0.05;oblivion:...`
   or a combined `effects` string standing in for real fields. Text is for
   genuine free-form content or explicit import/export formats, not the
   editing representation of live state. Modify the authoritative fields
   directly through their normal helpers so dependent state stays consistent.

## Lisp-style live workflow

- The default interactive native host watches the manifest, its listed project
  files and the engine bootstrap files. Saving a `.real` change reloads the
  project/bootstrap in place; do not restart, rebuild or relaunch the engine
  for `.real`-only edits, and avoid launching competing game instances just to
  test a reloadable change. Saving the watched file is the normal apply step.
- For newly inserted REAL code, use Red Stone Forge as a pre-flight smoke check
  when practical before touching the live watched file: stage the change in a
  temporary REAL file or a temporary copy of the project, run
  `redstone --project <dir>` and/or `redstone --asm --project <dir> <out.s>`
  (or `--elf --project` when the native backend supports that code), then
  apply the complete edit to the watched file atomically in one save/rename.
  Keep the staging context and manifest load order matching the real project.
  This compile smoke check is not a substitute for REAL runtime tests, and a
  standalone native compile may report expected unsupported host bindings for
  engine/world APIs; in that case rely on the live reload and headless REAL
  tests rather than restarting the engine.
- Use the engine-wide F4 / F1 → REPL overlay (or a project's Debug panel
  Reload/REPL) for expression-level iteration. Top-level forms are re-evaluated
  on reload, so keep reloadable top-level code
  idempotent and put one-shot side effects behind persistent guards or inside
  `update`/`render` callbacks.
- `define-persistent` bindings and entities survive reloads and their
  initializers do not re-run; ordinary `define` and other top-level forms do.
  Store live session state with `define-persistent` and durable saves through
  the vessel API.
- Keep fast checks callable from the REPL and real tests (`try-eval`, headless
  REAL tests). Rebuild the native runtime ELF with the CMake/Red Stone Forge
  path only after changing compiler/runtime/host code; keep REAL behavior in
  `.real` and C limited to thin platform/render/OS primitives.

## Build and test pipeline

CMake is the single build pipeline. `CMakePresets.json` is the only tracked
JSON file. There is no `build.sh` or `Makefile`.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --parallel
ctest --test-dir build/linux-debug --output-on-failure
./build/linux-debug/game
```

Other presets: `linux-release`, `linux-x11`, `linux-headless`,
`linux-riscv64`, `macos-debug`, `macos-release`, `windows-msvc`, `web`.
SDL3/SDL3_ttf are resolved with CMake
FetchContent when not found locally. Platform/windowing backends are selected
at configure time with `REDEN_PLATFORM_BACKEND=SDL` (default), `X11`, `WIN32`
or `HEADLESS`; `REDEN_WITH_SDL=OFF` maps to `HEADLESS`. The `windows-wine`
preset cross-builds `build/windows-wine/game.exe` with Clang + lld and Wine's
Win32 headers/import libraries (set `CLANG=/path/to/clang`; run with
`WINEDEBUG=-all wine build/windows-wine/game.exe`). Keep platform code behind
`PlatformDriver` and rendering behind `RenderDriver`; REAL must stay
backend-agnostic. Keep cross-platform code portable; use
small guarded platform helpers rather than POSIX-only assumptions.

Before building or configuring:

- Check `cmake --version`; CMake 3.21+ is required.
- If CMake is missing or too old, **ask the user to install it** and show
  platform-appropriate options (system package manager or cmake.org), then
  wait. Do not silently download a temporary CMake/compiler into `/tmp` or
  elsewhere unless the user explicitly approves.
- Routine builds may use the already-approved pinned SDL3/SDL3_ttf FetchContent
  dependencies. Any additional network download or dependency needs explicit
  user approval first (see below).

## Running the app for the user

The user may say **"run please"** instead of typing launch commands. When they
do:

- Build the requested backend if it is missing or stale, then launch from the
  repository root so `load-file`, config and font paths resolve.
- Default **"run please"** on Linux: build/run `build/linux-x11/game` in the
  background with stdout/stderr redirected to an ignored log such as
  `build/run.log`, and report the PID and log path.
- **"run SDL please"**: use `build/linux-debug/game`.
- **"run headless please"**: use `build/linux-headless-release/game --headless`
  with the requested ticks/project; do not open a window.
- **"run --cli please"** / **"run ARC please"**: use the headless release host
  with `--cli`.
- **"stop please"**: stop the game process launched for the user and confirm.
- If the user names a `.real` file or project, pass it as the launch argument.
- If a graphical launch fails (for example no `DISPLAY`), report the error from
  the log instead of silently falling back to headless unless asked.

## World/project creation workflow

When the user asks to create a new world/project:

1. Check `REDEN_WORLDS_DIR` (or the launcher's saved worlds-folder setting in
   the user config `worlds.real`; `REDEN_CONFIG_DIR` overrides that folder)
   for the worlds folder. If it is unset, empty or does not exist, **stop and
   confirm the worlds folder location with the user** before creating
   anything. If a local `RedFountainWorlds` folder is visible outside the
   engine repository, mention it when asking for confirmation. Do not create a
   project inside the engine repository or guess a personal absolute path.
2. Before creating any files or running `git init`, ask exactly:
   **"Do you want to create a git repo?"**
   Wait for the answer. Run `git init` inside the new project folder only if
   the user says yes.
3. After both the worlds folder location and the git-repo answer are
   confirmed, create the new project in its own folder inside that worlds
   folder.
4. Give the project a unique id using letters, digits, `-` or `_`, and create
   `manifest.real`:

```lisp
(project
  (id "my-world")
  (title "My World")
  (version "0.1.0")
  (entry "main.real")
  (files ("lib.real" "main.real"))
  (save (schema 1)))
```

5. List every project source file in `files` in load order. Engine files still
   use engine-root `load-file` paths such as `"arbiter/real/ui.real"`;
   project-local data/assets use `(project-file "relative/path")`.
6. Save game state through the native vessel API (`vessel-save`,
   `vessel-load`, `vessel-exists?`, `vessel-delete`, `vessel-path`) into
   `.resvsl` files. Never replace vessels with plaintext save files.

## Borrowing features and dependencies

Research and reuse are encouraged; blind copy-paste is not. Before
implementing a substantial feature:

1. **Search engine modules first:** check `arbiter/real/`, `examples/lib/` and
   other reusable engine code. If an engine module fits, reuse or extend it.
2. **Inspect other worlds for precedent:** you may look at sibling worlds in
   the worlds folder for features/patterns, but treat their content as private
   unless the user says otherwise. Do not silently copy story content, assets,
   saves or private design notes between worlds. If a feature is general,
   extract it into a reusable engine module instead of coupling worlds
   together; if it is world-specific, adapt it inside that world and note
   where it came from. Never let one world’s hardcoded names/paths become
   engine requirements.
3. **External/open-source projects:** feature ideas may inspire an independent
   REAL implementation. For code or assets, check license compatibility with
   the MIT engine, maintenance, size and platform support before borrowing.
   GPL, unknown-license or private/unlicensed assets are a hard stop requiring
   explicit user approval. Preserve upstream license/NOTICE files and record
   significant borrowed features in README/docs or a third-party notice.
4. **Keep the engine rule:** borrowed application features should remain
   `.real` unless they are native/platform code or an approved third-party
   library. Don’t paste large native code or binary dumps into the engine
   without discussing tradeoffs and alternatives.
5. **Dependencies use CMake:** prefer pinned CMake `FetchContent` tags/commits
   or an explicitly documented system package. Before adding a dependency,
   tell the user what will be downloaded, why, the exact version/commit,
   license and build impact, and wait for approval. Add tests/verification for
   any borrowed behavior and keep cross-platform presets working.

## Format conversion and porting guidance

Converters are an assisted migration tool, not a guarantee of lossless
translation:

- **Data conversions** (JSON, YAML, XML, CSV, TOML, INI, Godot `.tres` subset)
  should preserve a documented mapping and have round-trip tests where the
  format allows it. Report lossy fields/comments/ordering.
- **Code conversions** (Lua, GDScript, Unity scripts, etc.) are best-effort.
  Before translating, inspect calls into engine/library/project-specific
  functions and **ask the user what those functions do** — side effects,
  return values, error behavior and state. Do not guess. Record questions and
  unsupported constructs as explicit TODOs for review.

## Public repository hygiene

- Do not commit `OPENCODE_HANDOFF.md`, `DEV_DIARY.md`, private design notes,
  personal asset dumps or generated saves/logs. They are local/ignored.
- Audit for private project names, personal paths and hardcoded world names
  before committing.
- The logo and `character-editor/assets/*.png` are intentionally retained
  engine assets; other removed PNGs belong outside the public engine repo.
- Keep API changes synchronized with `README.md`, `REAL_REFERENCE.md` and
  this file.

## Saves (`.resvsl`)

`.resvsl` is a binary container: authenticated encryption (Monocypher
XChaCha20-Poly1305 + keyed BLAKE2b derivation), project id and schema binding,
atomic writes and owner-only permissions. It is a portable keylock against
casual text editing, not DRM. Default location is the platform user-data
folder under `RedFountainVessels/<project-id>/`; `REDEN_SAVE_DIR` overrides
the base folder for tests/portable runs.
