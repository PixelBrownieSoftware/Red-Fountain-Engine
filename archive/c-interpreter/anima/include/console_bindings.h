#pragma once
#ifndef CONSOLE_BINDINGS_H
#define CONSOLE_BINDINGS_H

/*
 * CONSOLE_BINDINGS.H
 *
 * Minimal line-oriented terminal primitives exposed to REAL as builtins.
 * C owns only stdin/stdout byte I/O; projects own reading loops, prompts,
 * command parsing and terminal policy.
 */

#include "lisp.h"

/* Register console-write and console-read-line in env. */
void console_bindings_register(lisp_env *env);

#endif // CONSOLE_BINDINGS_H
