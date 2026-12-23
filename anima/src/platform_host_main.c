#include "native_runtime_host.h"
#include <stdio.h>
#include <string.h>

#ifndef REDEN_PLATFORM_HOST_VERSION
#define REDEN_PLATFORM_HOST_VERSION "0.0.0-dev"
#endif
#ifndef REDEN_PLATFORM_HOST_TARGET
#define REDEN_PLATFORM_HOST_TARGET "unknown-target"
#endif
#ifndef REDEN_PLATFORM_HOST_BACKEND
#define REDEN_PLATFORM_HOST_BACKEND "unknown"
#endif
#ifndef REDEN_PLATFORM_HOST_ABI
#define REDEN_PLATFORM_HOST_ABI 1
#endif
#ifndef REDEN_PLATFORM_HOST_CAPABILITIES
#define REDEN_PLATFORM_HOST_CAPABILITIES 0
#endif

static void host_usage(const char *argv0) {
    printf("Red Fountain platform host %s (%s)\n",
           REDEN_PLATFORM_HOST_VERSION, REDEN_PLATFORM_HOST_TARGET);
    printf("Usage: %s [--project DIR|manifest.real] [game.real]\n", argv0);
}

int main(int argc, char **argv) {
    const char *game_file = "examples/launcher.real";
    const char *project_manifest = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            host_usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "--host-info") == 0) {
            printf("id=red-fountain-platform-host\n");
            printf("version=%s\n", REDEN_PLATFORM_HOST_VERSION);
            printf("target=%s\n", REDEN_PLATFORM_HOST_TARGET);
            printf("backend=%s\n", REDEN_PLATFORM_HOST_BACKEND);
            printf("abi=%d\n", REDEN_PLATFORM_HOST_ABI);
            printf("capabilities=%d\n", REDEN_PLATFORM_HOST_CAPABILITIES);
            return 0;
        }
        if (strcmp(argv[i], "--project") == 0 && i + 1 < argc) {
            project_manifest = argv[++i];
            continue;
        }
        if (argv[i][0] != '-') game_file = argv[i];
    }
    if (!native_runtime_supported()) {
        fprintf(stderr, "[HOST] Native REAL runtime is not supported by this platform host\n");
        return 1;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    return native_runtime_host_run(game_file, project_manifest, argv[0]) ? 0 : 1;
}
