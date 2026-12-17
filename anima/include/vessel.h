#ifndef VESSEL_H
#define VESSEL_H

#include "lisp.h"

/*
 * Red Energy Soul Vessel saves: encrypted, authenticated .resvsl containers.
 * The application key is embedded (portable/casual keylock, not DRM).
 */
void vessel_bindings_register(lisp_env *env);

#endif
