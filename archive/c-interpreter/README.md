# Legacy C interpreter (opt-in oracle)

This folder contains the C-hosted REAL interpreter, its lisp runtime, the
stage-0 RVM compatibility VM and the C host-binding modules that still back
the explicit compatibility/oracle paths.

- Desktop interactive default: native REAL runtime (`bin/real-runtime-native`
  loaded by `anima/src/native_runtime_host.c`), not this interpreter.
- Opt-in interactive C-hosted paths: `--real-runtime`, `--real-host-loop`,
  `--c-host-loop`, `--legacy-host-loop`.
- Headless `--headless`, CLI/`--arc`, and C-vs-native differential oracle
  tests still build and use these files.

The CMake build includes these sources explicitly so the opt-in paths and
oracle tests continue to work; new runtime behavior, UI policy and compilers
belong in REAL under `arbiter/real`, `examples/lib`, or `compiler/`, not here.
