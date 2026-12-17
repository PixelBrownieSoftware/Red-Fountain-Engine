#ifndef REAL_VM_H
#define REAL_VM_H

#include "lisp.h"

/*
 * Minimal REAL register VM (bootstrap stage 0).
 * Executes bytecode produced by compiler/rvasm.real.
 */
void real_vm_bindings_register(lisp_env *env);

#endif
