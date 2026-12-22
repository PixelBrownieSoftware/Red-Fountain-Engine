# RedFountainEngine TODO and direction

## Shrink the C host/interpreter

- Move runtime behavior, UI/game policy, compilers, tools and tests into REAL
  over time. The C host/interpreter is a bootstrap/runtime compatibility layer,
  not the desired long-term home for engine logic.
- Keep C limited to platform drivers, render drivers, OS/file/process
  primitives, memory-safety boundaries and low-level bindings that REAL calls.
- Prefer extending REAL modules, the REAL VM/compiler and Red Stone Forge over
  adding policy to `anima/src` or `archive/c-interpreter/arbiter/src`.
- Treat the C-hosted interpreter as a compatibility oracle and migration
  scaffold: as REAL implementations mature, the C path should become smaller
  and less required for normal apps.

## REAL runtime bootstrap progress

- [x] REAL-owned runtime bootstrap entry (`arbiter/real/runtime.real`) that
      reads `examples/config/engine.real`, loads keybindings/global commands
      and `red_fountain_pull.real`, and calls `engine-start`.
- [x] C host `--real-runtime` switch plus REAL parity fixture/tests against
      the existing C-driven launch path.
- [x] Headless native runtime seed (`arbiter/real/runtime_native.real`, built as
      `bin/real-runtime-native` via Red Stone Forge) that runs the same
      bootstrap through `compiler/redstoneforge/eval.real` without the C
      interpreter; the REAL evaluator loader now handles procedural macros and
      the host shims cover headless startup.
- [x] Native headless launcher/world-workbench parity: REAL host services for
      env/dirs/files/config/cache, manifest world discovery, passive data
      discovery, action menus, F1 command state and launcher parity tests
      (C legacy, C `--real-runtime`, and native seed).
- [x] Native headless project-test runner isolation, failing-test structured
      error node/span diagnostics (`source-forms`/`source-spans`), and F1 source
      viewer coverage.
- [x] Runtime evaluator procedural macro support (`defmacro`/`define-macro`),
      `&rest`/`&optional`/destructuring parameters, `macroexpand`, `eval`,
      nested quasiquote, multiple values/`call-with-values`/`let-values`,
      `define-module` exports/nested re-exports, local expression-scoped macros,
      evaluator TCO, and REAL macro/language parity tests against the C oracle.
- [x] Native Red Stone Forge compile-time procedural macro expansion in
      `expand.real` (top-level `defmacro`/`define-macro`, helper function
      lookup, `gensym`, iterative datum conversion for large programs);
      procedural-macro and nested-quasiquote parity gaps closed.
- [x] Windowed host bridge and REAL-owned interactive loop
      (`arbiter/real/runtime_host.real`, `--real-host-loop`): thin C `host-*`
      platform/render/file-watch/frame primitives, REAL-owned event loop,
      redraw/update dispatch, project reload, bootstrap reload and pending
      compiled-launch processing; shim and SDL dummy integration tests.
- [x] Evaluator language parity builtins: `catch`/`catch-result`/`throw`
      (works with `guard`/`restart-case`), structured `try-eval` results,
      `load-string` syntax/runtime locations, `macro?`, `bindings`,
      `special-form?`/`special-form-info`, `value-location`, dotted `read-data`
      and bounded recursion-limit diagnostics; quasiquote nested-quote template
      handling fixed; macro/language parity fixture extended against the C
      oracle.
- [x] Compiled-project interactive equivalence checks: headless interpreted
      vs compiled RVM output parity, compiled hook/input-event dispatch through
      the engine bridge, and live compiled project reload under the REAL host
      loop with the SDL dummy backend.
- [x] `syntax-rules` definition-site hygiene in the REAL expander and
      evaluator: free template identifiers are aliased at the macro definition
      point (top-level alias definitions plus local lambda bindings for
      internal `define-syntax`), covering helper/operator/lexical shadowing,
      local `define-syntax`, literal patterns, introduced-binder hygiene and
      `macroexpand` on both C and native runtime paths.
- [x] Promoted the REAL-owned bootstrap and host loop to the desktop
      interactive default (`--real-host-loop` still forces it; added
      `--c-host-loop`/`--legacy-host-loop` compatibility fallback for the old
      C loop). The REAL loop dispatches compiled engine worlds
      (`engine-update`/`engine-render`/`engine-reload-project`) through
      `engine-compiled-hook`; SDL dummy tests cover default selection, legacy
      fallback, interpreted/compiled reload and quit.
- [x] Windowed native runtime backend: `anima/src/native_runtime_host.c` maps
      the Red Stone Forge native runtime image in-process, supplies thin
      SDL/platform renderer/input/file-watch host primitives through a single
      host-call ABI, and runs `arbiter/real/runtime_native.real` in host mode
      on the REAL-owned `runtime-host-loop`. Added `--native-runtime`,
      native host shims for drawing/texture/input/clipboard/window loop, and
      `NativeRuntimeSdlTest` (SDL dummy probe, live reload, no C interpreter
      bootstrap). Verified launcher/image-render projects run on this path.
- [x] Native runtime manifest-project loading and broader binding parity:
      `rsfrg-eval-project-result`/manifest file-order loading, `project-id`
      context, palette texture swap loading, encrypted `.resvsl` vessel
      save/load/path/directory through shared C vessel container functions,
      and `NativeRuntimeSdlTest` coverage for palette textures, vessel
      round-tripping/tamper rejection and the character-editor renderer.
- [x] Optional-argument native host shim parity
      (`arbiter/real/runtime_native_shims.real`) and compiled RVM/project/
      engine-world execution on the native runtime:
      `compiler/redstoneforge/rvm_runtime.real` implements the RVM bytecode
      world runner in REAL, manifest projects compile/launch through the
      native evaluator with `REDEN_FORCE_PROJECT_COMPILE=1`/cache/artifact
      support, and compiled engine-update/render labels dispatch through the
      REAL host loop. Full engine-bootstrap world builds compile natively into
      the runtime image (`compiler/real_world_build.real` +
      `real_expr_compiler.real`/`rvasm.real`) with a source-stamped cache,
      automatic reuse, and `REDEN_BUILD_ENGINE_WORLD=1` refresh support.
      `NativeRuntimeSdlTest` and the native engine-world test cover compiled
      project and engine-label execution.
- [x] Promoted the native REAL runtime to the desktop interactive default;
      the C interpreter is now opt-in via `--real-runtime`/`--real-host-loop`
      (C-hosted REAL loop) and `--c-host-loop`/`--legacy-host-loop` (legacy C
      loop/bootstrap). The C interpreter/lisp/VM sources (formerly
      `arbiter/src` and `arbiter/include`) and legacy C host bindings
      (`*_bindings.c`, `project.c` and headers) now live under
      `archive/c-interpreter/`; CMake explicitly compiles them for the
      opt-in/headless/CLI/oracle paths.
- [x] Full automatic engine-bootstrap world builds under the native runtime:
      `compiler/real_world_build.real` is compiled natively with the RVM
      compiler modules, the evaluator gained `syntax-alias` /
      `current-environment` parity builtins for engine bootstrap sources, and
      engine-world cache freshness is checked by the native runtime. The
      Red Stone Forge GC heap cap was raised to ~2 GiB (signed-32-bit-safe
      mmap size, with a 16 MiB GC object-start bitmap) so the combined native
      runtime image compiles. Also fixed native RVM runtime issues exposed by
      the full world (`callable?` for RVM closures, opcode-handler statuses
      and the run-loop stop condition).

## Testing policy: REAL tests first, C as matchup

- Future REAL language, runtime, compiler, UI and library tests should be
  written in REAL and run on the REAL path (interpreted, RVVM bytecode, and
  native Red Stone Forge backends where supported).
- Use the C-hosted interpreter as a **differential oracle/matchup**, not as the
  only or primary test implementation. Compare both outputs where practical.
- Add new expectations to REAL test files (for example under `tests/*.real`)
  and keep the C harness only to run/cross-check them or to test C-only
  surfaces.
- Reserve C tests for C platform/render drivers, OS bindings, memory safety and
  host integration. Avoid new tests whose only purpose is asserting C-hosted
  interpreter behavior without a REAL counterpart.
- When fixing a REAL/compiler/runtime bug, add or extend a REAL regression test
  first and use the C path as the reference matchup when available.

## RISC-V path 2: native REAL backend TODO

Path 1 (cross-build the headless C engine for `riscv64` and run under QEMU) is
in place. The native compiler path still needs:

- [ ] Add RISC-V target selection to Red Stone Forge (`--target riscv64` /
      architecture dispatch) while keeping x86-64 as the default. Keep the
      shared reader/expander/core/resolve/IR/optimize/closure pipeline
      architecture-neutral.
- [ ] Implement RV64 code generation from closure-converted IR and the
      portable ABI: calling convention, stack frames, tagged values, closures,
      tail calls, boxed floats and runtime-helper calls.
- [ ] Port the freestanding native runtime helpers and Linux RISC-V syscall
      layer (`ecall`, generic RISC-V syscall numbers, argv capture from the
      initial stack, mmap heap/GC, file/string/list/entity/float builtins,
      handler stack).
- [ ] Implement a RISC-V assembler/encoder (`compiler/redstoneforge/riscv_asm.real`
      or equivalent):
  - [ ] RV64 32-bit instruction encoding for the subset emitted by the backend
        and runtime (start without compressed RVC instructions).
  - [ ] Register/ABI names and pseudo-instructions (`li`, `la`, `mv`, `call`,
        `ret`, branches, loads/stores).
  - [ ] Labels, local labels and directives (`.text`, `.data`, `.rodata`,
        `.bss`, `.byte`, `.quad`, `.align`, `.skip`), little-endian emission.
  - [ ] Fixups for branch/JAL, PC-relative `auipc`/`addi` hi/lo pairs,
        call/jump sequences and absolute 64-bit data pointers; handle branch
        range limits with explicit long-branch sequences or trampolines.
- [ ] Implement RISC-V ELF64 layout/emission:
  - [ ] ELF64 header with `e_machine = EM_RISCV (243)`, RISC-V `e_flags`
        (e.g. LP64D double-float ABI when the D extension is used), `ET_EXEC`
        and entry `_start`.
  - [ ] Program-header layout and alignment for text/rodata/data/bss,
        including the zero-filled `.bss` memory tail and page alignment.
  - [ ] Apply RISC-V relocations/fixups (JAL/branch immediates, U-type/I-type
        hi/lo pairs, absolute 64-bit data relocations for dispatch tables).
  - [ ] Generalize `compiler/redstoneforge/elf64.real` cleanly where practical
        and keep x86-64 ELF bytes unchanged (golden tests).
- [ ] Add REAL RISC-V tests such as `tests/rsfrg_riscv64_test.real` for
      instruction encodings, fixups and ELF header/section layout bytes; use
      the C-hosted interpreter as the output matchup.
- [ ] Add QEMU-backed end-to-end tests that compile REAL to a RISC-V ELF with
      Red Stone Forge, run it under `qemu-riscv64`, and compare program output
      with the C-hosted/REAL oracle.
- [ ] Wire the RISC-V backend into the `linux-riscv64` preset and docs while
      preserving `RISCV64_CC`, `RISCV64_QEMU` and `RISCV64_SYSROOT` overrides.
