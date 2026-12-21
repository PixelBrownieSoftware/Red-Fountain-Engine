#ifndef HOST_BINDINGS_H
#define HOST_BINDINGS_H

#include "lisp.h"

/* Thin C host bridge primitives used by the REAL-owned runtime loop. These
 * expose only platform/render/OS driver operations; event-loop, reload and
 * project policy live in arbiter/real/runtime_host.real. */
void host_bindings_register(lisp_env *env);

struct GameContext;
void game_process_pending_launch(struct GameContext *ctx);

#endif // HOST_BINDINGS_H
