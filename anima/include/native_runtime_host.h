#ifndef NATIVE_RUNTIME_HOST_H
#define NATIVE_RUNTIME_HOST_H

#include <stdbool.h>

/*
 * Windowed native REAL runtime host.
 *
 * On Linux, loads the freestanding Red Stone Forge native runtime image
 * (`bin/real-runtime-native`/`payload.rfep`) in-process and supplies only the
 * platform, renderer, input and file-watch primitives through a small
 * host-service ABI. On Windows, verifies the RFEP envelope and launches the
 * embedded PE payload process (headless bundle execution). Runtime behavior,
 * event-loop policy, UI and project loading stay in REAL; this layer never
 * creates or evaluates a C-hosted Lisp environment.
 */
bool native_runtime_supported(void);
bool native_runtime_host_run(const char *game_file, const char *project_manifest,
                             const char *argv0);

#endif /* NATIVE_RUNTIME_HOST_H */
