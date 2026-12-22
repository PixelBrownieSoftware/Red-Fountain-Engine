#ifndef REAL_VM_H
#define REAL_VM_H

#include "lisp.h"

/*
 * Minimal REAL register VM (bootstrap stage 0).
 * Executes bytecode produced by compiler/rvasm.real.
 */
void real_vm_bindings_register(lisp_env *env);
bool real_vm_world_active(void);
bool real_vm_world_has_label(const char *name);
bool real_vm_world_call_hook(lisp_env *env, const char *name, lisp_value **result);
void real_vm_world_stop(void);

#endif
