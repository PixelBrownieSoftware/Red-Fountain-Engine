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

## Target, payload and grey-box host packaging

- [x] Target triple registry + host ABI/capability compatibility contract
      (`compiler/redstoneforge/targets.real`).
- [x] REAL SHA-256, `RFEP` payload envelope (magic, payload format version,
      host ABI range, target triple, capability bits, payload length, header and
      payload checksums, optional host checksum), inspect/verify tools and
      grey-box platform-host bundle packaging (`compiler/redstoneforge/package.real`,
      `redstone --wrap-payload/--inspect-payload/--package/--sha256`).
- [x] Cross-build headless C host for `aarch64` and `riscv64` under QEMU;
      `REDEN_BUILD_REDSTONE` native compiler currently x86-64 only.
- [x] Split the C bootstrap seed from the shipped per-target platform host:
      `platform_host` builds the grey-box `bin/platform-host` without linking
      `arbiter`/the legacy interpreter, embeds version/target/backend/ABI/
      capability metadata (`--host-info`) and writes `platform-host.meta.real`
      with size and SHA-256; `PlatformHostArtifactTest` checks the artifact
      metadata. `redstone --elf --backend <x11|sdl3|win32|headless>` compiles
      REAL into an RFEP bundle and copies the matching prebuilt `platform-host`
      beside `payload.rfep` instead of embedding platform/renderer code in the
      payload. The developer/oracle `game` executable and headless tests still
      link the archived C interpreter seed for build-time comparison.
- [x] AArch64 native backend foundation: direct AArch64 assembler/image
      builder (`aarch64_asm.real`), ELF64 AArch64 fixups (`a64_b/bl/bcond/cbz/
      cbnz/adrp/add_lo12`), CLOSURE-IR codegen and freestanding runtime
      (`aarch64.real`: integer/float arithmetic and comparisons, closures/boxes/
      globals, TCO, pair/list/string/UTF-8 primitives, print/write-to-string/
      serialization, args/env/file/dir/mkdir/delete/entity/dispatch/host-call
      helpers, mmap heap/exit), `--target aarch64-linux`,
      `RsfrgAarch64Test` and optional QEMU `RedstoneAarch64CliTest`.
- [x] Compile and run `arbiter/real/runtime_native.real` headless for AArch64
      under QEMU with float parsing, large-stack-frame handling, full system
      helper slice and entity/dispatch runtime.
- [x] Finish AArch64 readiness: reclaiming mark-sweep GC with free-list reuse
      and root scanning, AArch64 C host trampoline (`reden_native_call`), RFEP
      payload envelope loading/verification (header + payload SHA-256, target
      and capability checks), executable host packaging (`file-chmod`), QEMU
      bundle execution test, and mark `aarch64-linux-aapcs64` ready. A windowed
      AArch64 host still requires a target SDL/X11 sysroot.
- [x] RISC-V 64 native backend (RV64IMFD assembler/ELF64 e_flags=4/fixups,
      codegen, runtime helpers/syscalls), reclaiming GC, C host trampoline,
      RFEP payload bundle execution under QEMU, tests and target status ready.
- [x] Generalize ELF64 ABI flags for RISC-V LP64D.
- [x] x86-64 Windows PE32+ backend: `pe64.real` PE/COFF writer (headers,
      sections, kernel32 import directory/ILT/IAT, RVA/VA fixups),
      `x86_asm` Windows syscall-to-shim rewrite, Win64 kernel32 API translation
      runtime (console I/O, files, mkdir/unlink/chmod, directory listing,
      argv/environment, VirtualAlloc heap/GC), CLI/project compilation and
      `runtime_native.real` execution under Wine, with `RsfrgPe64Test` and
      `<REDEN_WINE>`-gated `RedstoneWindowsCliTest`.
- [x] ARM64 Windows PE32+ backend emission: AArch64 Windows syscall-shim mode
      (`aarch64_asm`/`aarch64.real`), PE64 ARM64 machine/header/fixup support
      and `.idata` import directory, CLI target dispatch and
      `RsfrgWindowsArm64Test` static validation.
- [x] Win32 x86-64 platform-host build and RFEP bundle validation:
      `windows-wine` Clang/lld build links a freestanding PE `platform-host.exe`
      with Win32 entry/CRT boundary; the Windows host verifies RFEP headers/
      checksums/target/capabilities and executes the payload PE under Wine
      (`platform_host_bundle_test.sh` with Wine emulator argument). It
      launches the payload as a child process for headless bundle execution.
      The `windows-wine` build and test preset now run
      `PlatformHostArtifactTest` and `PlatformHostBundleTest` under Wine using
      a host-built Red Stone Forge redstone (auto-detected or supplied via
      `REDEN_HOST_REDSTONE`).
- [x] ARM64 Windows runtime validation harness under `qemu-aarch64`:
      `tests/winarm64_pe_loader.c` maps generated ARM64 PE images, resolves
      kernel32 imports to POSIX-backed stubs, and runs CLI/project/GC/large-
      frame payloads (`tests/redstone_windows_arm64_cli_test.sh`) plus
      `runtime_native.real` without requiring an ARM64 Windows/Wine host.
- [ ] Windows hosts remaining: in-process windowed host-call bridging on
      Win32, true ARM64 Windows/Wine host packaging/execution (ARM64 host or
      Windows ARM64 VM), sidecar packaging and broader Wine test-suite
      coverage.
- [ ] macOS/WASM targets after the Windows hosts.

## RISC-V path 2: native REAL backend (completed)

Path 1 (cross-build the headless C engine for `riscv64` and run under QEMU)
and Path 2 (native Red Stone Forge RISC-V backend + C host trampoline) are in
place; the items below are retained as the implementation record:

- [x] Add target registry and architecture dispatch foundation to Red Stone
      Forge (`compiler/redstoneforge/targets.real`, `--target <triple>` for
      `--elf`/`--project`, canonical aliases, clean `TARGETERR` for planned
      targets). Keep the shared reader/expander/core/resolve/IR/optimize/
      closure pipeline architecture-neutral.
- [x] Add RV64 code generation/codegen dispatch and backend to Red Stone Forge
      while keeping x86-64 as the default
      (`compiler/redstoneforge/riscv_asm.real` + `riscv64.real`,
      `--target riscv64-linux`).
- [x] Implement RV64 code generation from closure-converted IR and the
      portable ABI: calling convention, stack frames, tagged values, closures,
      tail calls, boxed floats and runtime-helper calls.
- [x] Port the freestanding native runtime helpers and Linux RISC-V syscall
      layer (`ecall`, generic RISC-V syscall numbers, argv capture from the
      initial stack, mmap heap/GC, file/string/list/entity/float builtins,
      handler stack).
- [x] Implement the RISC-V assembler/encoder (`compiler/redstoneforge/riscv_asm.real`):
  - [x] RV64 32-bit instruction encoding for the subset emitted by the backend
        and runtime (fixed-width 32-bit words, no compressed RVC instructions).
  - [x] Virtual-register/ABI macro layer (`movz`/`movk`/`addi`/shifts/loads/
        stores/branches/`auipc`+`jalr` far jumps/float helpers/syscalls).
  - [x] Labels, little-endian section emission (`.text`/`.data`/`.rodata`/
        `.bss`), alignment and fixups for `auipc`/`addi`/`jalr` pairs.
- [x] Implement RISC-V ELF64 layout/emission:
  - [x] ELF64 header with `e_machine = EM_RISCV (243)`, LP64D `e_flags = 4`,
        `ET_EXEC` and entry `_start`.
  - [x] Program-header layout and alignment for text/rodata/data/bss,
        including the zero-filled `.bss` memory tail and page alignment.
  - [x] Apply RISC-V fixups while keeping x86-64/AArch64 ELF bytes unchanged.
- [x] Add REAL RISC-V tests (`tests/rsfrg_riscv64_test.real`) for instruction
      encodings, fixups, ELF header/e_flags bytes, FP compare encoding, helper
      maps and external arity errors.
- [x] Add QEMU-backed end-to-end tests
      (`tests/redstone_riscv64_cli_test.sh`) covering CLI/project compile,
      float comparisons, large stack frames, GC/root scanning and output parity.
- [x] Wire the RISC-V backend into the `linux-riscv64` preset/docs and C host
      trampoline/RFEP bundle execution while preserving `RISCV64_CC`,
      `RISCV64_QEMU` and `RISCV64_SYSROOT` overrides.
