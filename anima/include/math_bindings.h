#ifndef MATH_BINDINGS_H
#define MATH_BINDINGS_H

#include "lisp.h"

/*
 * MATH_BINDINGS.H
 *
 * Math builtins exposed to REAL. Pure functions, no backend state —
 * registered directly into the Lisp environment (not via PlatformModule,
 * since there's no C state to own).
 *
 * sin, cos, tan, atan2, sqrt, pow
 */

lisp_value *lisp_load_file_into_env(lisp_env *env, const char *path);
void math_bindings_register(lisp_env *env);

#endif // MATH_BINDINGS_H
