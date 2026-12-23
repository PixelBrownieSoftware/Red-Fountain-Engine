# RedFountainEngine

REAL means **Red Energy Auxiliary Language/Lisp**. RedFountainEngine is a
work-in-progress engine with an SDL3 platform layer, a portable REAL runtime,
hot reload, and a REAL-on-REAL development workflow (REALITY).

Anima (C + SDL3) supplies windowing, input, rendering, file I/O, audio hooks
and OS primitives.

Arbiter (REAL) is the REAL interpreter/runtime. Logic, UI policy, project
navigation, tools and data live in `.real` files.

The engine repository is engine-only. Games and worlds live in separate
external project folders; see [Worlds and manifests](#worlds-and-manifests).

RedFountainEngine is designed for both human and AI-agent contributors:
`AGENTS.md` (also pointed to by `CLAUDE.md`) records repository rules and
agent workflows, runtime/UI/tooling behavior lives in hot-reloadable `.real`
files, and the engine exposes an in-app REPL/F1 overlay plus deterministic
CMake/CTest commands and REAL-first tests so agents can inspect, edit and
verify changes iteratively without rebuilding the native host unnecessarily.

## REAL compiler and VM bootstrap

RedFountainEngine has a self-hosting REAL-in-REAL compiler path:

- `archive/c-interpreter/arbiter/src/real_vm.c` — the stage-0 register VM executing bytecode version 13
- `compiler/real_expr_compiler.real` — the REAL compiler (written in REAL)
- `compiler/rvasm.real` — the REAL assembler (written in REAL), producing
  `rvm-code` bytecode from textual VM assembly
- `compiler/redstoneforge/reader.real` — the REAL-native compiler rsfrg reader/lexer,
  producing spanned syntax nodes (`rsfrg-node`) plus plain-datum compatibility
  helpers (`rsfrg->datum`) for the clean native-compiler effort
- `compiler/redstoneforge/load.real` — top-level multi-file `load-file` source loader:
  recursively splices `(load-file "path")` top-level forms with path
  de-duplication before expansion, so the native driver needs no external
  source concatenation
- `compiler/redstoneforge/core.real` — spans-preserving core AST lowering for rsfrg
  (`literal`, `quote`, `var`, `define`, `define-persistent`, `lambda`, `if`,
  `begin`, `set!`, `call`) with structured reader/core errors
- `compiler/redstoneforge/resolve.real` — rsfrg binding resolver mapping variables/set! to
  lexical `(depth index)` addresses, global slots or external runtime names
- `compiler/redstoneforge/expand.real` — rsfrg syntax expander for derived forms (`cond`,
  `and`, `or`, `when`, `unless`, `let`, `let*`, `letrec`), quasiquote, and
  top-level `syntax-rules` macro expansion at syntax-node level
- `compiler/redstoneforge/macro.real` — rsfrg `syntax-rules` pattern matcher/template
  expander with flat ellipsis, literals, multiple rules and basic binder
  hygiene for template-introduced lambda/let binders
- `compiler/redstoneforge/ir.real` — rsfrg ANF IR lowering: explicit temp `let` bindings for
  non-atomic subexpressions, left-to-right operand evaluation, tail calls,
  spans and structured ANF errors
- `compiler/redstoneforge/optimize.real` — rsfrg ANF optimizer: constant-if folding,
  dead pure `let` elimination and single-use pure temp substitution while
  preserving spans and semantics
- `compiler/redstoneforge/closure.real` — rsfrg closure conversion: free-variable analysis,
  closure labels/environments, captured-parameter boxing for shared mutation,
  `param`/`env`/`box-ref`/`box`/`box-set!` IR kinds and deterministic names
- `compiler/redstoneforge/targets.real` — target triple registry
  (`x86_64-linux-sysv`, `aarch64-linux-aapcs64`, `riscv64-linux-lp64d` ready;
  `x86_64-windows-win64` and `aarch64-windows-win64` experimental;
  macOS/WASM planned entries), host ABI/capability constants and host-payload
  compatibility checks
- `compiler/redstoneforge/package.real` — REAL SHA-256, `RFEP` payload envelope
  encode/parse/verify, host artifact descriptors and bundle manifest writing
- `compiler/redstoneforge/aarch64_asm.real` — direct AArch64 fixed-width
  instruction encoder/image builder and branch/page-address fixup emission
- `compiler/redstoneforge/aarch64.real` — AArch64/Linux native backend
  (closure IR to freestanding ELF with core runtime, float/file/entity helpers
  and mark-sweep GC)
- `compiler/redstoneforge/riscv_asm.real` — direct RV64IMFD fixed-width
  instruction encoder/image builder and auipc/addi/jalr fixup emission
- `compiler/redstoneforge/riscv64.real` — RISC-V 64/Linux (LP64D) native backend
  (closure IR to freestanding ELF with core runtime, float/file/entity helpers
  and mark-sweep GC)
- `compiler/redstoneforge/pe64.real` — PE32+ Windows x86-64/ARM64 executable
  writer (headers, section table, kernel32 import directory/ILT/IAT, RVA/VA fixups)
- `compiler/redstoneforge/abi.real` — rsfrg native runtime ABI: tagged 64-bit values
  (fixnums, booleans, nil, heap pointers), closure/box/pair/string/symbol object
  layouts and closure/runtime calling conventions
- `compiler/redstoneforge/x86_64.real` — rsfrg x86-64/Linux backend (assembly-text stage):
  lowers closure-converted IR to freestanding GNU as Intel-syntax assembly with
  static runtime helpers (~2 GiB mmap-backed heap with bounds-checked bump/free-list
  allocation and explicit non-moving mark-sweep `(gc-collect)` safepoints,
  arithmetic/comparison/print, Linux syscalls, argv/argc capture,
  `args`/`arg-count`/`exit`/`file-read`/`file-write`/`file-exists?`,
  pair/list/string/symbol primitives, interned symbols, runtime type checks,
  `equal?`/`append`/`reverse`/`map`/`write-to-string`/`string->number`/
  integer bitwise operations (`bit-and`/`bit-or`/`bit-xor`/`bit-not`/
  `bit-shl`/`bit-shr`; arithmetic right shift)/
  boxed binary64 floats (`+ - * / = < > <= >=`, `floor`, `sqrt`, `number?`/
  `integer?`, decimal/exponent `string->number`, `write-to-string`/`print`),
  `file-write-bytes`/`string-split-lines`/`gensym`/`apply`/`filter`/
  `callable?`/`string-utf8-codepoints`/`string-utf8-rest`/`string-utf8-pop`/
  `string-utf8-length`/`string-utf8-first-char`/`string-utf8-take`/
  `string-utf8-drop`/`random-u32` (deterministic seed-1 LCG)/
  `symbol-count`, `for-each`, `project-file` (with compile-time project root
  discovery via an ancestor `manifest.real` and loader support for top-level
  `(load-file (project-file "path"))`), entity type-8 objects
  (`entity-create`/`entity-get`/`entity-set`), and data serialization
  (`write-data`/`read-data-file`),
  `catch-result`/`throw`/`error` with a 256-record handler stack, a guarded
  65536-entry symbol intern table, stable dispatch cells, and `heap-used`/
  `heap-allocated`/`gc-collect`/`gc-count`/`heap-live` GC builtins) and constant-stack
  tail-call optimization for closure calls in tail position
- `compiler/redstoneforge/x86_asm.real` — rsfrg internal x86-64 machine-code assembler:
  encodes the backend/runtime instruction subset, section directives, labels,
  rel32/rip32 fixups, `.byte`/`.quad`/`.align`/`.skip` into section byte images
  without a host assembler; buffers section bytes directly in reverse byte
  lists, uses host/native-portable floor division, parses full signed /
  unsigned 64-bit integer literals via high/low limbs beyond the native
  2^60-1 fixnum range, and encodes the SSE2 scalar-double/register subset used
  by the float runtime (`movq`, `movsd`, `addsd`/`subsd`/`mulsd`/`divsd`,
  `sqrtsd`, `ucomisd`, `cvtsi2sd`/`cvttsd2si`, variable shifts)
- `compiler/redstoneforge/elf64.real` — rsfrg ELF64 executable writer: lays out text/data/
  rodata/bss into a freestanding static x86-64 ET_EXEC with one PT_LOAD,
  resolves fixups through a sorted label tree and emits raw executable bytes
  (plus optional hex/file-write)
- `arbiter/real/runtime.real` — REAL-owned runtime bootstrap entry: reads
  `examples/config/engine.real`, loads keybindings, global commands and
  `red_fountain_pull.real`, then exposes `runtime-bootstrap` (which calls
  `engine-start`) and `runtime-bootstrap-update`. The C host can run it with
  `--real-runtime`. `arbiter/real/runtime_host.real` adds the REAL-owned
  interactive host loop (`runtime-host-loop`), redraw/update dispatch,
  file-change handling, project reload, bootstrap reload and pending compiled
  launch processing; `--real-host-loop` selects it with thin C `host-*`
  driver primitives.
- `arbiter/real/runtime_native.real` — REAL native runtime seed: loads
  `compiler/redstoneforge/eval.real` and `rvm_runtime.real`, evaluates
  `arbiter/real/runtime.real` through the REAL evaluator, calls
  `runtime-bootstrap`, and runs one `engine-update` tick in standalone headless
  mode. In host mode (when the C platform host loads the image in-process for
  the default interactive `--native-runtime` path) it runs the REAL-owned
  `runtime-host-loop` instead and exposes window/input/render/palette/vessel/
  file-watch host shims through the `native-host-*` Red Stone Forge bridge
  primitives; manifest projects can launch compiled RVM bytecode through the
  REAL VM. Variadic/optional wrappers are evaluated from
  `arbiter/real/runtime_native_shims.real` at startup.
- `compiler/redstoneforge/rvm_runtime.real` — REAL-owned RVM bytecode world
  runner (`rvm-world-start/call/active?/has-label?/stop`, `rvm-run`) used by
  the native runtime; hostcalls dispatch into loaded REAL host bindings.
- `arbiter/real/runtime_native_shims.real` — evaluator-loaded variadic/optional
  wrappers for native host bindings (`draw-rect`, `draw-line`, `draw-texture`,
  `draw-texture-region`, `measure-text`, `file-append`, `rvm-world-call`).
  `(file-append path text)` appends through the native host without rewriting
  the whole file; projects that also target C/headless hosts should probe it or
  fall back. `runtime_native.real`
  also implements REAL world/project manifest discovery
  (`engine-world-project-entries`, `engine-world-project-entries-in`) plus
  platform/engine host shims; Red Stone Forge's native runtime provides
  `getenv`, `dir-list`, `file-directory?`, `file-delete` and `mkdir` syscalls
  for this path. Built as `bin/real-runtime-native` on Linux x86-64 builds;
  this is the launch path that avoids the C interpreter.
- `anima/src/native_runtime_host.c` — thin C host bridge for the windowed
  native runtime: maps the native runtime image into the host process at its
  fixed address, passes one dispatch function pointer through the entry boot
  struct, and implements platform/render/input/file-watch/primitives plus
  palette texture and `.resvsl` vessel container services (`PlatformDriver`,
  `RenderDevice`, `InputState`, `IOSystem`, `vessel_store_*`). No Lisp
  environment is created; runtime and UI policy remain in REAL.
- `compiler/redstoneforge/redstone.real` — Red Stone Forge native CLI program entry:
  loads the full rsfrg compiler and command-line driver
- `compiler/redstoneforge/cli.real` — Red Stone Forge command-line driver: pipeline
  summary, `--asm`, `--elf`, `--asm/--elf --project DIR|manifest.real`,
  `--project DIR|manifest.real` summary, `--assemble`, `--help` and `--version`
- `compiler/redstoneforge/eval.real` — Stage-1 pure-REAL AST evaluator and
  transactional Regeneration Latch (expanded-form kernel, atomic dispatch
  staging/rollback, persistent-cell preservation, fixed-arity native bridges;
  sequential top-level evaluation supports top-level `defmacro`/`define-macro`
  procedural macros with `&rest`, `&optional`, destructuring parameter patterns,
  quasiquote/gensym/helper lookup, `macroexpand`, `eval`, nested quasiquote,
  multiple values (`values`/`call-with-values`, so `let-values` works),
  `define-module` exports/nested re-exports, local expression-scoped macros,
  `catch`/`catch-result`/`throw`, `try-eval` structured error results,
  `load-string` with source locations, `macro?`, `bindings`,
  `special-form?`/`special-form-info`, `value-location`, recursion-limit
  diagnostics and tail-call trampolining for interpreted closures);
  `expand.real` also
  evaluates top-level procedural macros at compile time (including helper
  functions, `&rest`/destructuring parameters and `gensym`) for the native
  Red Stone Forge compiler, and the shared reader datum conversion is
  iterative for large compiler function bodies. `syntax-rules` expansions
  provide definition-site free-identifier hygiene for top-level and local
  `define-syntax` bodies by aliasing template free identifiers at the macro
  definition point.

- `tools/rvasm_editor.real` — visual assembler/debugger with a **Compile REAL**
  panel that compiles high-level REAL programs, shows generated assembly, and
  can load it straight into the debugger

Native rsfrg runtime policy: numbers are fixnums or boxed IEEE-754 binary64 float
objects (type 6); mixed arithmetic/comparisons work, `floor` returns an
integral number, `sqrt` maps to SSE `sqrtsd`, and `string->number` parses
fixnum integers or decimal/exponent floats (invalid/non-finite forms return
`nil`). Float `print`/`write-to-string` currently renders decimal-normalized
significant digits (15-digit display); `apply`, `filter` and `callable?` use
boxed closures for both lambdas and recognized native externals (external
values become callable closure wrappers); `string-utf8-codepoints` decodes
valid UTF-8 into integer code points, `string-utf8-rest` removes the first
UTF-8 code point (requiring nonempty valid UTF-8), `string-utf8-pop`
removes the last UTF-8 code point (empty stays empty), and
`string-utf8-length`/`first-char`/`take`/`drop` count and slice valid UTF-8
code points; `random-u32` uses the host headless LCG with fixed default seed 1
(`state = state * 1664525 + 1013904223` wrapped to 32 bits); `error` writes to
stderr and exits 1
immediately (not catchable
by `catch-result`); `symbol-count` reports intern-table high-water and the
table aborts cleanly at 65536 entries; `gensym` symbols are uninterned and
GC-reclaimable, so expander/macro temporaries do not grow `symbol-count`;
handler unwind aborts cleanly beyond
256 nested `catch-result` frames; the ~2 GiB mmap-backed heap allocates through
a bump/free-list allocator and collects explicitly at `(gc-collect)` safe
points with non-moving mark-sweep, conservative validated roots (stack/register
candidates checked against an object-start bitmap plus globals, closures/boxes,
symbols and handler state). `gc-count` returns completed collection count,
`heap-live` returns the last collected live-byte total, `heap-allocated` is
the cumulative allocator request total, and `heap-used` stays the bump
high-water extent. Native headless host helpers cover the Delicate
Potency-style kernel surface: `project-file` and manifest-rooted top-level
`load-file`, opaque entity property stores (`entity-create`/`entity-get`/
`entity-set`), `for-each`, and passive data `write-data`/`read-data-file`
(escaped strings, bytes, numbers, symbols, booleans, nil, proper/dotted lists
and reader quote forms). The stage-1 native driver performs
top-level `load-file` multi-file loading, `reader -> expander/macro -> core ->
resolve -> ir -> optimize`, and supports `--asm`, `--elf`, `--assemble`,
`--help` and `--version` modes. `closure.real`, `x86_64.real`, `x86_asm.real`
and `elf64.real` compile through the native pipeline (library modules carry
declared `load-file` dependency chains), and the full compiler reaches a
**Stage-1 == Stage-2 == Stage-3 byte-identical fixed point** through native
compile + assemble + ELF. Remaining limits: GC is explicit at safe points
rather than allocation-triggered, and the heap still has a ~2 GiB cap with no
streaming for future growth beyond it; native `file-read` accepts files up to
64 MiB (enough for packaging payloads and host artifacts); full engine/world
programs also need native host-api bindings
(entities, renderer, input, UI and project/engine services), and exact host
`%.17g` float display parity is not implemented yet.

### Red Stone Forge CLI

Red Stone Forge is the native REAL compiler rsfrg command-line interface. On
Linux x86-64, CMake can bootstrap it into a standalone native executable:

```sh
cmake --build --preset linux-headless-release --target redstone --parallel
```

The output is `build/linux-headless-release/bin/redstone`, a freestanding
Linux x86-64 binary with no C/libc/SDL runtime dependency:

```sh
# Pipeline summary: prints OK, IR form count, heap-used and symbol-count.
./build/linux-headless-release/bin/redstone program.real

# Emit Intel-syntax x86-64 assembly text.
./build/linux-headless-release/bin/redstone --asm program.real program.s

# Compile + assemble + write a Linux x86-64 ELF64 executable.
./build/linux-headless-release/bin/redstone --elf program.real program

# Select a target explicitly (unknown/planned targets fail with TARGETERR;
# x86_64-linux, aarch64-linux and riscv64-linux are ready native backends).
./build/linux-headless-release/bin/redstone --elf --target x86_64-linux program.real program
./build/linux-headless-release/bin/redstone --elf --target aarch64-linux program.real program-a64
qemu-aarch64 ./program-a64
./build/linux-headless-release/bin/redstone --elf --target riscv64-linux program.real program-rv
qemu-riscv64 ./program-rv
./build/linux-headless-release/bin/redstone --elf --target x86_64-windows-win64 program.real program.exe
wine ./program.exe
./build/linux-headless-release/bin/redstone --elf --target aarch64-windows-win64 program.real program-arm64.exe

# Compile a manifest project (loads manifest files in listed order and keeps
# project-file root resolution).
./build/linux-headless-release/bin/redstone --elf --project /path/to/world world-bin
./build/linux-headless-release/bin/redstone --elf --target x86_64-linux --project /path/to/world world-bin
./build/linux-headless-release/bin/redstone --asm --project /path/to/world world.s
./build/linux-headless-release/bin/redstone --project /path/to/world

# Assemble existing assembly text into an ELF64 executable.
./build/linux-headless-release/bin/redstone --assemble program.s program

# Compile directly into a runnable bundle: the payload is wrapped as RFEP and
# the matching prebuilt platform host (x11, sdl3, win32 or headless) is copied
# beside it as platform-host instead of platform/renderer code being embedded
# in the payload. The host is auto-detected from the Red Stone Forge binary's
# directory / conventional build trees, or supplied with --host <path> or
# REDEN_PLATFORM_HOST.
./build/linux-headless-release/bin/redstone --elf --backend headless \
    program.real bundle-headless/
./build/linux-x11/bin/redstone --elf --backend x11 \
    program.real bundle-x11/
./build/linux-headless-release/bin/redstone --elf \
    --target x86_64-windows-win64 --backend win32 \
    --host build/windows-wine/bin/platform-host.exe \
    program.real bundle-win64/
./build/linux-headless-release/bin/redstone --elf --backend headless \
    --project /path/to/world bundle-world/
# Run a compiled bundle from its directory:
(cd bundle-headless && ./platform-host)

# Wrap a payload in the versioned RFEP envelope, inspect it, or hash a file.
./build/linux-headless-release/bin/redstone --wrap-payload x86_64-linux program program.rfep
./build/linux-headless-release/bin/redstone --inspect-payload program.rfep
./build/linux-headless-release/bin/redstone --sha256 program

# Package a payload envelope with its matching grey-box platform host and
# manifest.real (target triple, ABI range, capabilities, sizes, SHA-256).
# CMake builds the separate host artifact (no C interpreter seed linked) and
# a structured metadata manifest next to it:
#   build/linux-headless-release/bin/platform-host
#   build/linux-headless-release/platform-host.meta.real
./build/linux-headless-release/bin/platform-host --host-info
./build/linux-headless-release/bin/redstone --package x86_64-linux \
    build/linux-headless-release/bin/platform-host 0.1.0 program bundle/
./build/linux-headless-release/bin/redstone --inspect-payload bundle/payload.rfep

chmod +x program
./program arg1 arg2
```

Payload envelopes are integrity-checked, not signed: each `RFEP` header stores
the payload format version, compatible host ABI range, target triple,
capability bits, payload length, header SHA-256, payload SHA-256 and an optional
SHA-256 of the matching platform-host artifact. The legacy C interpreter
bootstrap/oracle is a build-time development seed; the shipped grey-box
platform host (`platform_host` target) does not link it and is copied next to
the payload by packaging. CMake exposes its version, target triple, backend
(SDL/X11/WIN32/HEADLESS), ABI, capability mask, size and SHA-256 in
`platform-host.meta.real` (override the version with
`-DREDEN_PLATFORM_HOST_VERSION=...`). `redstone --elf --backend <backend>`
creates the bundle directly and validates the copied host's target/backend
against its metadata when present. Run the REAL test suite with
`ctest --test-dir build/linux-headless-release -R 'Rsfrg(Targets|Package)Test'`.

`--elf` means **Executable and Linkable Format**: the output is a native Linux
x86-64 executable that runs headlessly from the command line using Linux
syscalls directly. Such programs have `(args)`/`(arg-count)`, `(exit ...)`,
`file-read`/`file-write`/`file-exists?`/`file-write-bytes`, and the rsfrg native
runtime builtins. Set `-DREDEN_BUILD_REDSTONE=ON` to include `redstone` in
normal builds, or run `--target redstone-test` to verify the CLI. The target
requires Linux x86-64; other platforms currently skip it. The legacy
`tests/rsfrg_stage1_program.real` bootstrap entry now uses the same canonical
`compiler/redstoneforge/redstone.real` program.

Inside the graphical window, F1 → **Red Stone Forge** opens an inverse-parser
CLI for the same compiler without a terminal. Choose words such as `Compile` /
`Source` / `Assembly (.s)` (or `Project`, `Summarize`, `Assemble`) and confirm
to run the REAL compiler in-process; the panel shows generated output paths
and a log, with Backspace/F5/F6/Up/Down/Enter and mouse selection support.

### Stable dispatch/global cells

Native Red Stone Forge programs emit a stable global cell table and named
dispatch metadata for hot reload and future dynamically loaded modules:

- `rsfrg_global_cells` — contiguous 8-byte global cells (`rsfrg_global_0`, ...),
  still the storage used by compiled top-level variable/function references.
- `rsfrg_dispatch_entries` — 32-byte metadata records in `.rodata`
  (`name pointer`, `name length`, `flags`, `cell index`); bit 0 of `flags`
  marks `define-persistent` globals.
- `.quad <label>` absolute 64-bit data relocations are supported by the
  internal assembler/ELF writer for tables such as dispatch metadata.

Native runtime helpers for the latch/REPL:

```lisp
(dispatch-count)        ; number of top-level dispatch cells
(dispatch-name i)       ; string name for cell index i
(dispatch-flags i)      ; flags fixnum (1 = persistent)
(dispatch-ref i)        ; current tagged value in cell i
(dispatch-set! i value) ; atomically store value (aligned 64-bit cell), returns value
(dispatch-find "name")  ; cell index or nil
```

Compiled code reads top-level globals through the stable cells, so hot-swapping
a cell updates subsequent calls without rewriting old code. Persistent cells
are identified in metadata so reload transactions can leave them untouched.

### Native GC safepoints

Native rsfrg programs allocate from the mmap-backed heap with a bounds-checked
bump/free-list allocator (all chunks are 16-byte aligned and at least 32 bytes)
and collect only at explicit `(gc-collect)` safe points:

```lisp
(gc-collect)     ; run non-moving mark-sweep, return last live bytes
(gc-count)       ; completed collections
(heap-live)      ; live object bytes from the last collection
(heap-used)      ; bump high-water bytes (unchanged meaning)
(heap-allocated) ; cumulative bytes requested from the allocator
```

The collector marks globals, symbol-intern entries, active closure/handler
state, and conservative stack/register candidates that lie on the heap, are
16-byte aligned, and are present in an object-start bitmap. Dead chunks are
zero-headed, coalesced, and linked into a sorted free list for reuse. The mark
worklist holds 262,144 object pointers (2 MiB); symbol intern entries remain
permanent roots. Collection is not automatic or allocation-triggered yet.

### Stage-1 pure-REAL evaluator (Regeneration Latch)

`compiler/redstoneforge/eval.real` provides a tree-walking REAL AST evaluator
that compiles through rsfrg into a freestanding native ELF (zero C
interpreter):

```lisp
(rsfrg-eval-text-result text file) ; (#t value) or (#f message)
(rsfrg-eval-file-result path)      ; read/expand/load + atomic latch
(rsfrg-eval-repl-result text)      ; headless REPL expression form
(rsfrg-latch-reload-file path)     ; alias for file reload
```

The evaluator consumes expanded syntax from `reader.real`/`expand.real` and
supports the kernel forms `quote`, `if`, `begin`, `define`,
`define-persistent`, fixed-arity `lambda`, `let`, `set!`, literals and calls
(derived forms from `expand.real` work when they lower to the kernel), plus a
validated subset of native builtins (`car`/`cdr`/lists/arithmetic/string/print/
`apply`/`map`/`filter`). Every public eval/reload cycle ends with an explicit
`(gc-collect)` safe point. Each batch stages definitions in evaluator-local cells,
evaluates all forms, then commits atomically: non-persistent values are latched
into `rsfrg_dispatch_entries` cells via `dispatch-set!`; static cells marked
`define-persistent` are never overwritten on reload (their initializers are not
evaluated), and dynamic persistent names keep their established value. Any
read/expand/eval error returns `(#f message)` and leaves previous definitions
latched. Precompiled native code can call latched interpreted functions through
fixed-arity native bridge closures (arities 0–8). Evaluator closures use a
heap record plus lexical mutable cells built from compiled closures; native
`gc-collect` at reload/REPL cycle boundaries reclaims replaced AST/closure
state. Current limits: top-level side effects during staging are not rollbackable,
variadic/optional/destructuring lambdas and TCO are deferred, and dynamic REPL
globals are not visible to precompiled native code. Expander/macro `gensym`
temporaries are uninterned and GC-reclaimable, so repeated reloads using
`and`/`or`/`cond`/macros keep `symbol-count` and `heap-live` flat; source
symbols interned via `string->symbol`/reader remain permanent intern-table
roots up to the 65536-entry cap.

### Red Stone Forge parity harness

The rsfrg compiler source lives under `compiler/redstoneforge/`. Because Red
Stone Forge is written in REAL and emits its own
native ELF, the long-term goal is a fully REAL-owned interpreter/compiler path
that can read and compile REAL code headlessly without C runtime dependencies.

`tests/redstone_parity_test.sh` compares output from the C-hosted reference
interpreter against a native Red Stone Forge ELF for the same REAL fixtures:

```sh
cmake --build --preset linux-headless-release --target redstone-parity
```

- `tests/fixtures/redstone-parity/cases/*.real` must match on both paths.
- `tests/fixtures/redstone-parity/gaps/*.real` records known parity gaps. The
  harness reports open gaps and flags `GAP-CLOSED` when a fixture starts
  matching so it can be moved into `cases/`.

Compiled-project interactive parity is covered by
`CompiledProjectParityTest`/`CompiledProjectManifestTest` (interpreted vs
compiled RVM headless output), `RealBuildProjectTest` (compiled hook and input
dispatch bridge checks) and `RuntimeHostLoopSdlTest` (SDL dummy REAL host loop
with default-selection/legacy-fallback checks and live interpreted and compiled
project reloads through the file watcher).

Current tracked gaps include `&optional`/`&rest`/destructuring parameters,
modules, multiple values, full `catch`, and `eval`/`load-data`; procedural
macros and nested quasiquote now pass on both paths. Native data support covers `write-data` and
`read-data-file` (including the passive-data serialization fixture), and the
native runtime now matches the UTF-8 length/first/take/drop helpers and
deterministic `random-u32` sequence fixtures. The first parity batch
fixed native `print` display via `write-to-string` formatting (strings/lists/
symbols/booleans), `letrec*` expansion, and explicit `(quasiquote ...)` /
`(unquote ...)` forms. The stable dispatch/global-cell metadata above is the
first prerequisite for the two-stage Red Energy Regeneration Latch.

The compiler supports a growing subset of REAL: functions, recursion,
`&optional` defaults, destructuring/`&rest` parameters, `let`/`let*`/`letrec`/
`letrec*`, closures/cells,
strings/lists, multiple values (`values`/`call-with-values`/`let-values`),
conditions (`catch`/`catch-result`/`throw`), `try-eval`, standard prelude and
macro definitions in compiled projects, `map`/`filter`,
quasiquote, procedural macros, hygienic `syntax-rules` macros, full
direct/indirect tail-call lowering, persistent world hook execution and
artifact hot reload (`rb-start-world-file`/`rb-reload-world-file`), full
compiled engine-bootstrap worlds with stamped bytecode cache and manifest
project launch/reload plus interpreter fallback (`examples/lib/compiled_runtime.real`),
source-mapped bytecode and runtime
error/debug locations, constant truth/comparison/division folding and jump
threading, host-call bindings (`declare-host`/`host-call`) with lazy
host-environment auto-discovery and opaque entity values, recursive top-level
`load-file`/`require` loading, bytecode artifact build/load helpers
(`compiler/real_build.real`/`compiler/real_world_build.real`), multi-file and
manifest project compilation
(`rxc-compile-files`, `rxc-compile-project`), configurable globals up to 1024
cells (`rxc-set-max-globals`), `&optional` parameter defaults with saved
argument counts (`getargc`), compile-time source locations,
and a BEAL dialect adapter proof of concept (`compiler/beal.real`) that
compiles BlueFountainEngine `.beal` projects through the same front end and
VM bytecode with BEAL's bootstrap macros and source-root-relative loads,
constant folding, dead-write elimination, register allocation with spilling,
and register move coalescing.

Self-hosting is verified in tests:

- `tests/real_selfhost_test.real` compiles the compiler with itself and tests
  compiled programs plus the compiled assembler
- `tests/real_selfhost_stage2_test.real` compiles the full compiler source with
  the stage-1 compiler and checks that stage-2 bytecode equals stage-1 bytecode
  (fixed point)

Example VM assembly lives in `examples/asm/`; see
[docs/REAL_VM.md](docs/REAL_VM.md) for the bytecode format, instruction set,
compiler behavior, and current limitations. Manifest projects launched by the
engine prefer a cached full compiled engine-bootstrap world (bootstrap,
engine libraries, events and project compiled together), then a project-only
compiled world, then the source interpreter fallback. The native runtime runs
compiled RVM bytecode through its REAL-owned VM
(`compiler/redstoneforge/rvm_runtime.real`) and can compile manifest projects
through the native evaluator when requested. Set `REDEN_BUILD_ENGINE_WORLD=1`
once to build/refresh the source-stamped cache under the platform cache
directory (`REDEN_CACHE_DIR` overrides it); the cache key includes
compiler/engine/project source mtimes and sizes. Single-file engine projects
still run through the source evaluator, and engine/API coverage is still
growing.

## Build pipeline (CMake)

CMake is the single build pipeline. `CMakePresets.json` is the only tracked
JSON file; there are no `build.sh`/`Makefile` scripts. SDL3 and SDL3_ttf are
fetched at pinned versions with CMake FetchContent when not found locally.

Requirements: CMake 3.21+, a C17 compiler, and (for graphical builds) SDL3
3.2+ / SDL3_ttf 3.2+ or network access for FetchContent. Headless builds need
no SDL. On Linux, a FetchContent SDL build needs SDL's usual windowing
development packages (X11/Wayland/OpenGL; see SDL's `README-linux.md`), while
a distro SDL3/SDL3_ttf package avoids that build step. CMake uses a local
SDL3/SDL3_ttf install when available and falls back to the pinned FetchContent
versions otherwise.

### Linux build and run

```sh
# Graphical debug build and test
cmake --preset linux-debug
cmake --build --preset linux-debug --parallel
ctest --test-dir build/linux-debug --output-on-failure
./build/linux-debug/game

# Graphical release build
cmake --preset linux-release
cmake --build --preset linux-release --parallel
ctest --test-dir build/linux-release --output-on-failure
./build/linux-release/game

# Lightweight headless build without SDL
cmake --preset linux-headless
cmake --build --preset linux-headless --parallel
./build/linux-headless/game --headless --ticks 1 tests/real_language_test.real

# X11 + software-renderer backend (loads libX11 at runtime)
cmake --preset linux-x11
cmake --build --preset linux-x11 --parallel
./build/linux-x11/game
```

Build the native Red Stone Forge compiler in a Linux build with
`-DREDEN_BUILD_REDSTONE=ON` (for example
`cmake --preset linux-headless-release -DREDEN_BUILD_REDSTONE=ON`); it is
emitted as `build/<preset>/bin/redstone`.

### Windows build and run

Open a Visual Studio 2022 **x64 Native Tools / Developer Command Prompt** and
use the `windows-msvc` preset (Visual Studio 17 2022, x64):

```bat
cmake --preset windows-msvc
cmake --build --preset windows-msvc --config Release --parallel
ctest --preset windows-msvc -C Release --output-on-failure
build\windows-msvc\Release\game.exe
```

The `windows-wine` preset builds the Win32 x86-64 `game.exe` and grey-box
`platform-host.exe` from Linux with Clang + lld and Wine's Win32 headers/import
libraries. It is intended for cross-building and validating the Windows host
under Wine; see [Windows x86-64 host via Wine](#windows-x86-64-host-via-wine-cross-build-from-linux).

To use locally installed SDL instead of FetchContent, set
`CMAKE_PREFIX_PATH` or pass `-DSDL3_DIR=... -DSDL3_ttf_DIR=...` at configure
time. Other presets: `linux-aarch64`, `linux-riscv64`, `macos-debug`,
`macos-release`, `web`.

Platform/windowing backends are pluggable at compile time:
`REDEN_PLATFORM_BACKEND=SDL` (default), `X11`, `WIN32` or `HEADLESS`. Only the selected
backend is compiled; `linux-headless`/`linux-headless-release` use the headless
backend without SDL. `REDEN_WITH_SDL=OFF` remains an alias for `HEADLESS`.
`PlatformDriver` owns the window, event loop, neutral input translation,
clipboard/text-input mode and platform services; `RenderDriver` renders into
the attached platform window through the generic draw command buffer.

The custom `X11` backend does not depend on SDL or Xlib development headers: it
loads `libX11.so.6` at runtime and pairs with the built-in CPU/software
`RenderDriver` (RGBA framebuffer, antialiased DejaVu Sans bitmap font,
textures, text, gradient atlas, clip and affine-transform stacks). The
`linux-x11` window uses the Red Fountain logo as its X11 `_NET_WM_ICON`. The
`linux-x11` preset
builds and tests this stack. X11 clipboard selection, cursor shapes and
UTF-8/XIM text input are supported; ordinary windowing, keyboard/mouse input
and rendering work.

### AArch64 and RISC-V 64 cross-builds (headless + QEMU)

Path 1 cross-compiles the portable C host/headless backend for Linux
`aarch64` and `riscv64`; graphical backends need a target sysroot with SDL/X11
libraries. Install the cross compiler and user-mode emulator (Ubuntu/Mint):

```sh
sudo apt-get update
sudo apt-get install -y gcc-aarch64-linux-gnu gcc-riscv64-linux-gnu qemu-user
```

Then configure, build and run the cross test suites:

```sh
cmake --preset linux-aarch64
cmake --build --preset linux-aarch64 --parallel
ctest --test-dir build/linux-aarch64 --output-on-failure

cmake --preset linux-riscv64
cmake --build --preset linux-riscv64 --parallel
ctest --test-dir build/linux-riscv64 --output-on-failure
```

`cmake/toolchains/linux-aarch64.cmake` and
`cmake/toolchains/linux-riscv64.cmake` select the cross compiler and run tests
through `qemu-aarch64 -L /usr/aarch64-linux-gnu` or
`qemu-riscv64 -L /usr/riscv64-linux-gnu`. Override with `AARCH64_CC`,
`AARCH64_QEMU`, `AARCH64_SYSROOT` (or the matching `RISCV64_*` variables) when
tools live in a non-system location. Red Stone Forge also has native AArch64,
RISC-V 64 and experimental x86-64/ARM64 Windows PE32+ backends
(`--target aarch64-linux` / `--target riscv64-linux` /
`--target x86_64-windows-win64` / `--target aarch64-windows-win64`):
they emit freestanding ELF executables directly through
`compiler/redstoneforge/aarch64_asm.real`/`aarch64.real` and
`riscv_asm.real`/`riscv64.real`, and run under `qemu-aarch64`/`qemu-riscv64`.
Both cover core values, integer and boxed binary64 arithmetic/comparisons,
closures/boxes/globals, tail calls, pair/list and string primitives,
printing/serialization, file/directory/argv/env/entity primitives, dispatch
metadata and the native host-call ABI, and compile/run
`arbiter/real/runtime_native.real` headless under QEMU. Their runtimes include
a reclaiming mark-sweep GC with free-list reuse, and the grey-box platform host
can load/verify packaged `payload.rfep` bundles (headless cross-hosts verified
under QEMU). Windowed AArch64/RISC-V hosts still need a target SDL/X11 sysroot.
The experimental x86-64 Windows backend emits PE32+ executables importing
`kernel32.dll` and runs headless CLI/projects under Wine; it also compiles and
runs `runtime_native.real` under Wine. The experimental ARM64 Windows target
reuses the AArch64 backend with a kernel32 translation shim and emits PE32+
ARM64 executables with `.idata`; it is runtime-tested under `qemu-aarch64`
through `tests/winarm64_pe_loader.c` (including `runtime_native.real`).
### Windows x86-64 host via Wine (cross-build from Linux)

The `windows-wine` preset builds with Clang + lld and Wine's Win32
headers/import libraries (`clang`/`ld.lld` and Wine development files are
required; override locations with `CLANG=` and `WINE_DEV_DIR=`). The Win32
x86-64 platform host launches verified RFEP payload PE files under Wine for
headless bundle execution. Its CTest surface (`PlatformHostArtifactTest` and
`PlatformHostBundleTest`) runs the metadata/checksum and RFEP bundle/tamper
checks under Wine:

```sh
# Optional: build a host redstone binary first so the bundle test can compile
# a payload PE; otherwise it is auto-detected from a Linux build tree, or pass
# -DREDEN_HOST_REDSTONE=/path/to/redstone to configure.
cmake --preset linux-headless-release -DREDEN_BUILD_REDSTONE=ON
cmake --build --preset linux-headless-release --parallel

cmake --preset windows-wine
cmake --build --preset windows-wine --parallel
ctest --preset windows-wine -R PlatformHost --output-on-failure
```

In-process windowed Win32 host-call bridging and true ARM64 Windows/Wine host
execution remain pending.

## Running

```sh
./build/linux-debug/game                              # REAL project launcher
./build/linux-debug/game examples/game/ui_showcase.real
./build/linux-debug/game examples/game/html_ui_demo.real
./build/linux-debug/game examples/game/turn_rpg.real
./build/linux-debug/game character-editor/main.real
./build/linux-debug/game examples/game/image_demo.real
./build/linux-debug/game --headless --seed 42 --ticks 10 examples/game/main.real
```

On Linux x86-64 desktop interactive builds the **native REAL runtime** is now
the default: `--native-runtime` (implied when no mode flag is given) loads the
compiled native REAL runtime in-process with a thin C platform/render/input/
file-watch host bridge (no C Lisp environment), runs the REAL-owned bootstrap
and interactive host loop, supports window drawing, palette textures, vessel
saves, optional host arguments, compiled RVM project/engine-world hooks and
live reload. The compiled bytecode VM is implemented in REAL
(`compiler/redstoneforge/rvm_runtime.real`), and variadic/optional host
bindings live in `arbiter/real/runtime_native_shims.real`. Manifest projects
compile through the native evaluator when requested (`REDEN_FORCE_PROJECT_COMPILE=1`,
`REDEN_BUILD_ENGINE_WORLD=1`, cached artifacts or `REDEN_ENGINE_WORLD_ARTIFACT`).

The C interpreter is now an explicit opt-in compatibility/oracle path:
`--real-runtime` / `--real-host-loop` select the C-hosted REAL bootstrap and
`arbiter/real/runtime_host.real` loop, while `--c-host-loop` /
`--legacy-host-loop` retain the old C-driven loop with
`red_fountain_pull.real`. Headless `--headless`, CLI/`--arc` and C-oracle
parity tests still build and use the C interpreter. Its sources and C host
bindings live under `archive/c-interpreter/` (see
`archive/c-interpreter/README.md`) and are compiled explicitly for those
opt-in/oracle paths; interactive use is gated behind the flags above.
Headless runs still use the C-driven
`red_fountain_pull.real` bootstrap by default. On Linux x86-64
builds CMake also builds `bin/real-runtime-native`, a freestanding x86-64 ELF
that loads `arbiter/real/runtime.real` via the pure-REAL evaluator and runs the
same headless bootstrap without the C interpreter. The native runtime includes
headless host services for environment lookup, directory listing, file
read/write/delete, config/cache paths, manifest world discovery, passive-data
discovery, isolated project-test execution, source forms/spans and F1 source
viewer line reads, so the launcher/world workbench can run headlessly. The
parity tests compare the legacy C path, `--real-runtime`, and the native seed
on the same REAL bootstrap and launcher fixtures, including passing and failing
world tests with structured error node/span diagnostics. `NativeRuntimeSdlTest`
runs the default/native windowed probe through the SDL dummy backend and checks
native render/input host calls, palette textures, manifest vessel saves, the
character-editor render surface, compiled project/engine-world hooks and live
reload.

F1 opens the global command overlay in the launcher and any project. Escape
closes the overlay; Escape with it closed quits. The overlay includes an
in-window **Red Stone Forge** CLI built from inverse-parser choices:
summarize/compile a REAL source file or manifest project to x86-64 assembly or
an ELF executable, and assemble generated `.s` files. Outputs are written to
the engine cache folder and the panel shows the output path and log. **F4** (or
F1 → **REPL**) toggles the engine-wide REAL REPL in the launcher and any
project: Enter evaluates the current form with `load-string-global` in the live
global environment (project functions, entities and persistent state are
available immediately), Backspace edits, Esc closes, and session history is
kept in the overlay.
Interactive projects are event-driven: the host polls input and file changes
and calls REAL hooks; it does not schedule simulation ticks. Headless mode
calls `update` once per `--ticks` (or for `--duration-us`), using deterministic
`simulation-time-us` and `random-u32`. See `REAL_REFERENCE.md` for the REAL
language and APIs.

Run from the engine repository root so engine-relative `load-file` paths and
`fonts/DejaVuSans.ttf` resolve.

### Arbiter Reden Command (`--cli`)

The **Arbiter Reden Command** is the terminal frontend for REAL projects. Use
`--cli` (or the `--arc` alias) to load a project/REAL file normally and invoke
its top-level `(console-main)` hook once:

```sh
./build/linux-headless/game --cli --project /path/to/world
printf 'look\ngo north\n' | ./build/linux-headless/game --cli path/to/project.real
```

```lisp
(define (console-main)
  (console-write "What is your name? ")
  (let ((name (console-read-line)))
    (if (null? name)
        #t
        (console-write (string-append "Hello, " name "!\n")))))
```

The two host primitives are `(console-write text)` (raw stdout text, flushed)
and `(console-read-line)` / `(console-read-line prompt)` (one stdin line with
CR/LF stripped, or `nil` on EOF). Engine boot/reload diagnostics go to stderr
in console mode so stdout belongs to the project. Console mode skips SDL and
file watching, returns 0 when `console-main` returns, reports a nonzero error
when the hook is missing, and rejects `--headless`/simulation options. It is a
basic line-oriented interface: no ANSI/TUI, raw mode or live reload while the
loop is running. `--headless` remains the deterministic tick runner.

For numbered menus and inverse-parser commands, load
`arbiter/real/cli_menu.real` (it loads `inverse_parser.real` and
`interactive-fiction/core.real`). It provides formatted `(id label [alias ...])`
menus, numbers (including multi-digit), ID/label/alias prefixes, optional
`(case-insensitive #f)`, help (`?`/`help`), `@back`/`@execute`/`@cancel`,
validation re-prompting, dynamic stale-option refresh
(`cli-menu-select-refresh-config`), and a controller loop:

```lisp
(load-file "arbiter/real/cli_menu.real")
(define (console-main)
  (cli-menu-controller-config controller
    (list (list 'prompt "> "))))
```

## Worlds and manifests

External worlds are discovered from the launcher's **Worlds folder** setting.
Press **F3** or click the folder bar in the RFW workbench to change it; the
chosen folder is saved per user as `worlds.real` in the platform config folder
(`REDEN_CONFIG_DIR` overrides that folder for portable/test runs). If no
folder has been saved yet, the launcher falls back to the `REDEN_WORLDS_DIR`
environment variable, a colon-separated list on Linux/macOS (`;` on Windows).
Each world is a folder containing `manifest.real`:

```lisp
(project
  (id "my-world")
  (title "My World")
  (version "0.1.0")
  (entry "main.real")
  (files ("lib.real" "main.real"))
  (save (schema 1)))
```

- `id` is a safe identifier (`A-Z`, `a-z`, `0-9`, `-`, `_`) used for saves.
- `files` lists project-relative source files in load order.
- Engine files keep engine-root-relative paths, e.g.
  `(load-file "arbiter/real/ui.real")`.
- Project-local data and assets resolve relative to the project folder:
  `(project-file "areas.real")`, `(project-file "assets/hero.png")`.
- Launch a world from the launcher after choosing its parent folder with
  **F3/click**, or run `./build/linux-debug/game --project /path/to/world` (a
  directory or `manifest.real` path). The default launcher lists discovered
  RFW worlds (`World Workbench`), with declarative inverse-parser actions to
  Open/Launch the selected world, run a headless test (with inline pass/fail
  and error source-node/span reporting), or open a passive `.real` data editor
  for sections such as themes/links/zones. Press F2 to switch to built-in
  engine examples; F1 keeps the global command overlay.
- Tests discovered under a world's `tests/*.real` are selectable in the
  launcher and run through the same project/test semantics as the CLI. The
  CLI remains the automation interface:
  `./build/linux-debug/game --headless --ticks 1 --project /path/to/world /path/to/world/tests/test.real`.

The native runtime watches every `.real` file read through the bootstrap and
project loader — the manifest, listed project files, engine libraries and
dynamically loaded modules — not just the manifest file list. Saving a watched
file reloads its project/bootstrap in place (engine library changes trigger a
bootstrap + project reload). Treat `.real` like a Lisp image: keep the native
game running while editing, use F4 / Debug REPL/Reload for incremental checks,
and rely on `define-persistent` for state that must survive reloads; ordinary
top-level forms re-run on reload. Rebuild/relaunch only for native
C/platform/compiler-runtime changes. The engine repository never contains world
content or private names; use external folders such as a local
`RedFountainWorlds` directory and initialize a git repo per world when wanted.
Agents creating a new world should confirm the worlds folder location and ask
whether to create a git repo before creating project files (see `AGENTS.md`).

## Saves and `.resvsl`

Saves use encrypted, authenticated binary **Red Energy Soul Vessels**
(`.resvsl`). The C engine layer exposes them to REAL:

```lisp
(vessel-save "slot" (write-to-string save-data)) ; #t / #f
(vessel-load "slot")                             ; string or nil
(vessel-exists? "slot")
(vessel-delete "slot")
(vessel-path "slot")
(vessel-directory)                               ; validated project save dir
(vessel-list)
```

C owns the encrypted binary container, key material, entropy, atomic
owner-only writes, and platform save-directory resolution (`vessel-save`,
`vessel-load`, `vessel-path`, `vessel-directory`). The slot wrappers
`vessel-exists?`, `vessel-delete`, `vessel-list` live in REAL
(`arbiter/real/vessel.real`), and higher-level payload policy lives in
`examples/lib/save.real`.

Format: `RESVSL1` magic, version, manifest schema, project id, salt, nonce,
ciphertext length, XChaCha20-Poly1305 ciphertext/tag (Monocypher) with BLAKE2b
key derivation from obfuscated application key material and the project id.
The header is authenticated; tampering, corruption, wrong project id or wrong
schema fail cleanly. Writes are atomic (`*.tmp` + rename) with owner-only
permissions where supported.

This is a portable **keylock** against casual text editing, not DRM: the key
exists in the public binary and memory editing is always possible. There is no
OS keychain dependency.

Default save location is the platform user data folder under
`RedFountainVessels/<project-id>/<slot>.resvsl` (via `SDL_GetPrefPath`, with
XDG/HOME/APPDATA fallbacks for headless builds). Set `REDEN_SAVE_DIR` to
override the base folder for tests or portable saves. Browser builds are
player-focused; their virtual filesystem is temporary, and portable
`.resvsl` files are the intended save transport.

## WebAssembly (player-focused)

Browser builds are for playing worlds, not authoring them. Emscripten builds
preload only public engine content, plus optionally one external world folder:

```sh
# Activate emsdk first, then from the engine root:
cmake -S . -B build/web-worlds/my-world \
  -DCMAKE_TOOLCHAIN_FILE="$EMSDK/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DREDEN_WEB_WORLD="/path/to/RedFountainWorlds/my-world"
cmake --build build/web-worlds/my-world --parallel
python3 tools/serve_web.py build/web-worlds/my-world
```

The output is a standalone per-world page/bundle (`index.html` plus `.js`,
`.wasm`, `.data` sidecars) — not a single base64-inlined HTML file. Omit
`REDEN_WEB_WORLD` to build the general launcher instead (`cmake --preset web`
uses `build/web`). `play-web.sh` / `play-web.bat` serve a local build with
Python 3. Browsers cannot scan arbitrary local folders or run untrusted
uploaded `.real` projects; bundle selected worlds at build time.

## Mobile

Mobile is a future player-first target, like WebAssembly: worlds are authored
on desktop and played through touch-friendly builds with bounded content and
import/export saves. Keep core logic and input abstractions portable; do not
add desktop-only features to project runtime code.

## Character editor and images

The character appearance editor (`character-editor/main.real`) edits layered
looks, palette colour swaps, imported image layers, transforms, zoom/pan and
the inverse-parser command panel. Looks and models are passive `.real` data;
the PNG kit sheets in `character-editor/assets/` are intentional public
engine assets. Image paths are references, not embedded pixels. `mila.real`,
`mila2.real`, `leon.real` and `lady.real` are example character looks. The
procedural colour-picker
gradient atlas is generated at runtime by C and cached as a texture; no
gradient PNG is required.

REAL can load and draw PNGs via the renderer texture API. REAL emits
renderer-neutral draw commands (`draw-clear`, `draw-rect`, `draw-line`,
`draw-text`, `draw-texture`, `draw-texture-region`) into a C-side command
buffer; an SDL3 driver adapter executes them, while legacy `renderer-*` names
remain compatibility aliases. A recording/headless driver provides
deterministic command-list tests without SDL. The image demo uses the Red
Fountain logo (`redenfountaininteractivelogo.png`); keep image/license details
in `REAL_REFERENCE.md` and `docs/RENDERER.md`.

## REALITY and REAL source workflow

REALITY is the REAL-on-REAL development workflow, not a separate C
application. `examples/lib/source.real` provides format-preserving span edits
and the structural source tree; `arbiter/real/reality.real` provides a REAL
document model (open, save, validate, select, replace/insert/delete, undo/redo,
reload, evaluate) and scratch REPL; `arbiter/real/syntax.real` and
`examples/lib/syntax_rules.real` provide syntax metadata, macros and modules;
`examples/lib/format_migrate.real` handles versioned data migrations.
`examples/lib/data_editor.real` implements the passive `.real` data editor
(themes/links/zones and generic sections) with validator-backed edits and
source-span writes; `examples/lib/vertical_slice_ui.real` supplies the shared
purple/blue panel/map shell used by vertical-slice worlds;
`examples/lib/piece_editor.real` provides the reusable in-game text-piece
editor (names/descriptions saved to a project passive file); and
`examples/lib/world_workbench.real` defines RFW
discovery, declarative `(id label predicate handler)` actions, headless-test
execution and error-node reporting. Inline C is retired: C supplies platform
primitives; REAL owns application behavior.

## Interactive fiction controller

`interactive-fiction/core.real` is a reusable inverse-parser action controller.
Worlds provide actions/targets/world state and build on engine libraries such
as `arbiter/real/inverse_parser.real`, `links.real`, `zones.real`,
`colours.real`, `autonomy.real`, `devices.real`, `dreams.real`, `grids.real`
and `themes.real`. See `interactive-fiction/README.md`.

## Platform notes and accessibility

- **Linux:** primary tested desktop/headless platform; headless
  `linux-aarch64` and `linux-riscv64` are cross-built and tested under QEMU
  user-mode emulation. Red Stone Forge's native AArch64 and RISC-V 64
  backends are ready (full core/float/file/system/entity runtime, reclaiming
  GC, compile/run the native runtime seed headless and load verified RFEP
  bundles through their platform hosts under QEMU). x86-64 is the default
  native backend.
- **macOS:** CMake presets and file-time support are present; CI/verification
  on a Mac is planned and should be reported as untested until exercised.
- **Windows:** native MSVC preset is provided with portable platform helpers;
  Red Stone Forge’s experimental `x86_64-windows-win64` target emits runnable
  PE32+ console executables (kernel32 imports, CLI/project compile, file/dir/
  args/env/GC runtime and `runtime_native.real`) verified under Wine, plus
  experimental ARM64 Windows PE/COFF emission (`aarch64-windows-win64`) using
  the AArch64 backend and kernel32 shim, runtime-tested under `qemu-aarch64`
  with a minimal AArch64 Linux PE loader harness (`tests/winarm64_pe_loader.c`,
  including `runtime_native.real`). Win32 platform-host RFEP bundle execution
  is verified under Wine for x86-64. In-process windowed Win32 host bridging,
  actual ARM64 Windows/Wine host execution and WSL2/WSLg remain pending or
  untested; report surfaces honestly.
- **Web:** experimental Emscripten player; canvas input/accessibility remains
  limited and browser storage is temporary.
- **Fonts:** `REDEN_GAME_FONT` selects a desktop font file;
  `REDEN_UI_FONT` selects an editor/UI font. Private fonts belong in ignored
  `fonts/local/`.

## Assets and licenses

Engine code is MIT licensed (`LICENSE`). DejaVu Sans is separately licensed
(`fonts/DejaVu-LICENSE.txt`). Monocypher is dual BSD-2-Clause/CC0
(`third_party/monocypher/LICENCE.md`). The Red Fountain logo and
`character-editor/assets/` artwork are original project assets included with
the engine; confirm terms before redistributing them separately.

See `REAL_REFERENCE.md` for the language/API reference, `AGENTS.md` for
contributor and AI-agent workflows, and [`TODO.md`](TODO.md) for the public
roadmap (including REAL-first testing with the C host as matchup and the
remaining Win32 host/ARM64 execution validation milestones). Third-party licenses are retained with their
respective files.
