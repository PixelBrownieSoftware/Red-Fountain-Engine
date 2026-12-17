#ifndef INPUT_BINDINGS_H
#define INPUT_BINDINGS_H

#include "lisp.h"

/*
 * INPUT_BINDINGS.H
 *
 * REAL builtins for raw input. C owns the SDL3 polling; REAL owns what to do
 * with it. These are stateless queries — no C backend state, registered
 * directly into the Lisp environment (like math_bindings).
 *
 * Key codes match anima/include/input_manager.h KeyCode enum:
 *   1=A, 2=B, ... 26=Z, 27=0, 28=1, ... 36=9,
 *   37=SPACE, 38=ENTER, 39=ESCAPE, 40=BACKSPACE, 41=TAB,
 *   42=LSHIFT, 43=RSHIFT, 44=LCTRL, 45=RCTRL, 46=LALT, 47=RALT,
 *   48=LEFT, 49=RIGHT, 50=UP, 51=DOWN,
 *   52=F1, 53=F2, 54=F3, 55=F4, 56=F5, 57=F6
 *
 * Mouse buttons: 0=LEFT, 1=MIDDLE, 2=RIGHT
 * Gamepad buttons: 0=A, 1=B, 2=X, 3=Y, 4=LB, 5=RB, 6=BACK, 7=START,
 *                  8=LTHUMB, 9=RTHUMB
 * Gamepad axes: 0=LX, 1=LY, 2=RX, 3=RY, 4=LT, 5=RT
 */

void input_bindings_register(lisp_env *env);

#endif // INPUT_BINDINGS_H
