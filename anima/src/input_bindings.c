#include "input_bindings.h"
#include "input_manager.h"
#include "game_context.h"
#include "lisp.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef REDEN_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

/*
 * INPUT_BINDINGS.C
 *
 * Stateless input builtins for REAL. C owns the SDL3 polling (input_manager.c);
 * REAL owns the action mapping. These are pure queries against InputState,
 * no backend state required.
 */

static InputState *input_from_env(lisp_env *env) {
    if (!env) return NULL;
    GameContext *ctx = lisp_env_host_data(env);
    return ctx ? &ctx->input : NULL;
}

/* ============================ KEYBOARD ============================ */

static lisp_value *builtin_key_held(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("key-held?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("key-held? expects exactly one key-code number");
        return lisp_nil();
    }
    return lisp_bool(input_key_held(input, (KeyCode)args->data.cons.car->data.number));
}

static lisp_value *builtin_key_pressed(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("key-pressed?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("key-pressed?: expects exactly one key-code number");
        return lisp_nil();
    }
    return lisp_bool(input_key_pressed(input, (KeyCode)args->data.cons.car->data.number));
}

static lisp_value *builtin_key_released(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("key-released?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("key-released?: expects exactly one key-code number");
        return lisp_nil();
    }
    return lisp_bool(input_key_released(input, (KeyCode)args->data.cons.car->data.number));
}

static lisp_value *builtin_key_repeated(lisp_env *env, lisp_value *args) {
    InputState *input = input_from_env(env);
    if (!input || args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("key-repeated? expects one key code and an input state");
        return lisp_nil();
    }
    double code = args->data.cons.car->data.number;
    if (!isfinite(code) || code < 0 || code >= KEY_COUNT || code != (int)code) {
        lisp_transaction_error("key-repeated?: invalid key code");
        return lisp_nil();
    }
    return lisp_bool(input->keys_repeated[(int)code]);
}

static lisp_value *builtin_text_input(lisp_env *env, lisp_value *args) {
    InputState *input = input_from_env(env);
    if (!input || args->type != LISP_NIL) {
        lisp_transaction_error("input-text expects no arguments and an input state");
        return lisp_nil();
    }
    if (input->text_input_overflow) {
        lisp_transaction_error("input-text: text input exceeded the per-frame limit");
        return lisp_nil();
    }
    return lisp_string(input->text_input);
}

static lisp_value *builtin_text_input_mode(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_BOOL ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("input-text-mode expects one boolean");
        return lisp_nil();
    }
#ifdef REDEN_HAVE_SDL3
    SDL_Window *window = SDL_GetKeyboardFocus();
    if (!window) {
        lisp_transaction_error("input-text-mode: no focused window");
        return lisp_nil();
    }
    bool enabled = args->data.cons.car->data.boolean;
    if (SDL_TextInputActive(window) != enabled &&
        !(enabled ? SDL_StartTextInput(window) : SDL_StopTextInput(window))) {
        lisp_transaction_error("input-text-mode: SDL could not change text input");
        return lisp_nil();
    }
    return lisp_bool(true);
#else
    lisp_transaction_error("input-text-mode: SDL3 is not available");
    return lisp_nil();
#endif
}

/* ============================ MOUSE ============================ */

static lisp_value *builtin_mouse_button_held(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("mouse-button-held?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("mouse-button-held?: expects exactly one button number");
        return lisp_nil();
    }
    return lisp_bool(input_mouse_button_held(input, (MouseButton)args->data.cons.car->data.number));
}

static lisp_value *builtin_mouse_button_pressed(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("mouse-button-pressed?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("mouse-button-pressed?: expects exactly one button number");
        return lisp_nil();
    }
    return lisp_bool(input_mouse_button_pressed(input, (MouseButton)args->data.cons.car->data.number));
}

static lisp_value *builtin_mouse_button_released(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("mouse-button-released?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("mouse-button-released?: expects exactly one button number");
        return lisp_nil();
    }
    return lisp_bool(input_mouse_button_released(input, (MouseButton)args->data.cons.car->data.number));
}

static lisp_value *builtin_mouse_x(lisp_env *env, lisp_value *args) {
    (void)env; (void)args;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("mouse-x: no input state"); return lisp_nil(); }
    return lisp_number((double)input_mouse_x(input));
}

static lisp_value *builtin_mouse_y(lisp_env *env, lisp_value *args) {
    (void)env; (void)args;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("mouse-y: no input state"); return lisp_nil(); }
    return lisp_number((double)input_mouse_y(input));
}

static lisp_value *builtin_mouse_pos(lisp_env *env, lisp_value *args) {
    (void)args;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("mouse-pos: no input state"); return lisp_nil(); }
    return lisp_cons(lisp_number((double)input_mouse_x(input)),
                     lisp_cons(lisp_number((double)input_mouse_y(input)), lisp_nil()));
}

static lisp_value *builtin_mouse_wheel_y(lisp_env *env, lisp_value *args) {
    InputState *input = input_from_env(env);
    if (!input) {
        lisp_transaction_error("mouse-wheel-y: no input state");
        return lisp_nil();
    }
    if (args->type != LISP_NIL) {
        lisp_transaction_error("mouse-wheel-y expects no arguments");
        return lisp_nil();
    }
    return lisp_number((double)input->mouse.wheel_y);
}

static lisp_value *input_event_cons(lisp_value *head, lisp_value *tail) {
    lisp_value *result = lisp_cons(head, tail);
    lisp_release(&head);
    lisp_release(&tail);
    return result;
}

static lisp_value *input_event_value(const InputEvent *event) {
    const char *name = NULL;
    int32_t values[3] = {0, 0, 0};
    size_t value_count = 0;
    const char *text = NULL;

    switch (event->type) {
        case INPUT_EVENT_KEY_PRESSED:
            name = "key-pressed"; values[0] = event->a; value_count = 1; break;
        case INPUT_EVENT_KEY_RELEASED:
            name = "key-released"; values[0] = event->a; value_count = 1; break;
        case INPUT_EVENT_TEXT_INPUT:
            name = "text-input"; text = event->text; break;
        case INPUT_EVENT_MOUSE_MOVED:
            name = "mouse-move"; values[0] = event->a; values[1] = event->b;
            value_count = 2; break;
        case INPUT_EVENT_MOUSE_BUTTON_PRESSED:
            name = "mouse-button-pressed"; values[0] = event->a;
            values[1] = event->b; values[2] = event->c; value_count = 3; break;
        case INPUT_EVENT_MOUSE_BUTTON_RELEASED:
            name = "mouse-button-released"; values[0] = event->a;
            values[1] = event->b; values[2] = event->c; value_count = 3; break;
        case INPUT_EVENT_MOUSE_WHEEL:
            name = "mouse-wheel"; values[0] = event->a; values[1] = event->b;
            value_count = 2; break;
        case INPUT_EVENT_WINDOW_RESIZED:
            name = "window-resized"; values[0] = event->a; values[1] = event->b;
            value_count = 2; break;
        case INPUT_EVENT_WINDOW_EXPOSED:
            name = "window-exposed"; break;
        case INPUT_EVENT_GAMEPAD_CONNECTED:
            name = "gamepad-connected"; values[0] = event->a; value_count = 1; break;
        case INPUT_EVENT_GAMEPAD_DISCONNECTED:
            name = "gamepad-disconnected"; values[0] = event->a; value_count = 1; break;
        case INPUT_EVENT_GAMEPAD_BUTTON_PRESSED:
            name = "gamepad-button-pressed"; values[0] = event->a;
            values[1] = event->b; value_count = 2; break;
        case INPUT_EVENT_GAMEPAD_BUTTON_RELEASED:
            name = "gamepad-button-released"; values[0] = event->a;
            values[1] = event->b; value_count = 2; break;
        case INPUT_EVENT_GAMEPAD_AXIS_CHANGED:
            name = "gamepad-axis-changed"; values[0] = event->a;
            values[1] = event->b; values[2] = event->c; value_count = 3; break;
        case INPUT_EVENT_QUIT:
            name = "quit"; break;
    }

    lisp_value *result = lisp_nil();
    if (text) result = input_event_cons(lisp_string(text), result);
    for (size_t i = value_count; i > 0; i--)
        result = input_event_cons(lisp_number((double)values[i - 1]), result);
    return input_event_cons(lisp_string(name ? name : "unknown"), result);
}

static lisp_value *builtin_input_events(lisp_env *env, lisp_value *args) {
    InputState *input = input_from_env(env);
    if (!input) {
        lisp_transaction_error("input-events: no input state");
        return lisp_nil();
    }
    if (args->type != LISP_NIL) {
        lisp_transaction_error("input-events expects no arguments");
        return lisp_nil();
    }

    InputEvent events[INPUT_EVENT_CAPACITY];
    uint32_t count = input_take_events(input, events, INPUT_EVENT_CAPACITY);
    lisp_value *result = lisp_nil();
    while (count > 0) {
        lisp_value *event = input_event_value(&events[--count]);
        result = input_event_cons(event, result);
    }
    return result;
}

/* ============================ GAMEPAD ============================ */

static lisp_value *builtin_gamepad_connected(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("gamepad-connected?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_NUMBER ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("gamepad-connected?: expects exactly one pad-index number");
        return lisp_nil();
    }
    return lisp_bool(input_gamepad_connected(input, (uint32_t)args->data.cons.car->data.number));
}

static lisp_value *builtin_gamepad_button_held(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("gamepad-button-held?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("gamepad-button-held?: expects (pad-index button)");
        return lisp_nil();
    }
    lisp_value *pad_val = args->data.cons.car;
    lisp_value *btn_val = args->data.cons.cdr->data.cons.car;
    if (pad_val->type != LISP_NUMBER || btn_val->type != LISP_NUMBER) {
        lisp_transaction_error("gamepad-button-held?: both arguments must be numbers");
        return lisp_nil();
    }
    return lisp_bool(input_gamepad_button_held(input,
        (uint32_t)pad_val->data.number, (GamepadButton)btn_val->data.number));
}

static lisp_value *builtin_gamepad_button_pressed(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("gamepad-button-pressed?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("gamepad-button-pressed?: expects (pad-index button)");
        return lisp_nil();
    }
    lisp_value *pad_val = args->data.cons.car;
    lisp_value *btn_val = args->data.cons.cdr->data.cons.car;
    if (pad_val->type != LISP_NUMBER || btn_val->type != LISP_NUMBER) {
        lisp_transaction_error("gamepad-button-pressed?: both arguments must be numbers");
        return lisp_nil();
    }
    return lisp_bool(input_gamepad_button_pressed(input,
        (uint32_t)pad_val->data.number, (GamepadButton)btn_val->data.number));
}

static lisp_value *builtin_gamepad_button_released(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("gamepad-button-released?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("gamepad-button-released?: expects (pad-index button)");
        return lisp_nil();
    }
    lisp_value *pad_val = args->data.cons.car;
    lisp_value *btn_val = args->data.cons.cdr->data.cons.car;
    if (pad_val->type != LISP_NUMBER || btn_val->type != LISP_NUMBER) {
        lisp_transaction_error("gamepad-button-released?: both arguments must be numbers");
        return lisp_nil();
    }
    return lisp_bool(input_gamepad_button_released(input,
        (uint32_t)pad_val->data.number, (GamepadButton)btn_val->data.number));
}

static lisp_value *builtin_gamepad_axis(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("gamepad-axis: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("gamepad-axis: expects (pad-index axis)");
        return lisp_nil();
    }
    lisp_value *pad_val = args->data.cons.car;
    lisp_value *axis_val = args->data.cons.cdr->data.cons.car;
    if (pad_val->type != LISP_NUMBER || axis_val->type != LISP_NUMBER) {
        lisp_transaction_error("gamepad-axis: both arguments must be numbers");
        return lisp_nil();
    }
    return lisp_number(input_gamepad_axis(input,
        (uint32_t)pad_val->data.number, (GamepadAxis)axis_val->data.number));
}

static lisp_value *builtin_gamepad_trigger_active(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("gamepad-trigger-active?: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("gamepad-trigger-active?: expects (pad-index trigger)");
        return lisp_nil();
    }
    lisp_value *pad_val = args->data.cons.car;
    lisp_value *trig_val = args->data.cons.cdr->data.cons.car;
    if (pad_val->type != LISP_NUMBER || trig_val->type != LISP_NUMBER) {
        lisp_transaction_error("gamepad-trigger-active?: both arguments must be numbers");
        return lisp_nil();
    }
    return lisp_bool(input_gamepad_trigger_active(input,
        (uint32_t)pad_val->data.number, (GamepadAxis)trig_val->data.number));
}

static lisp_value *builtin_gamepad_trigger_value(lisp_env *env, lisp_value *args) {
    (void)env;
    InputState *input = input_from_env(env);
    if (!input) { lisp_transaction_error("gamepad-trigger-value: no input state"); return lisp_nil(); }
    if (args->type != LISP_CONS || args->data.cons.cdr->type != LISP_CONS) {
        lisp_transaction_error("gamepad-trigger-value: expects (pad-index trigger)");
        return lisp_nil();
    }
    lisp_value *pad_val = args->data.cons.car;
    lisp_value *trig_val = args->data.cons.cdr->data.cons.car;
    if (pad_val->type != LISP_NUMBER || trig_val->type != LISP_NUMBER) {
        lisp_transaction_error("gamepad-trigger-value: both arguments must be numbers");
        return lisp_nil();
    }
    return lisp_number(input_gamepad_trigger_value(input,
        (uint32_t)pad_val->data.number, (GamepadAxis)trig_val->data.number));
}

/* ============================ REGISTRATION ============================ */

/* ============================ CLIPBOARD ============================ */

static lisp_value *builtin_clipboard_get_text(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_NIL) {
        lisp_transaction_error("clipboard-get-text expects no arguments");
        return lisp_nil();
    }
#ifdef REDEN_HAVE_SDL3
    char *text = SDL_GetClipboardText();
    if (!text) {
        lisp_transaction_error("clipboard-get-text: no clipboard text");
        return lisp_nil();
    }
    lisp_value *result = lisp_string(text);
    SDL_free(text);
    return result;
#else
    lisp_transaction_error("clipboard-get-text: SDL3 is not available");
    return lisp_nil();
#endif
}

static lisp_value *builtin_clipboard_set_text(lisp_env *env, lisp_value *args) {
    (void)env;
    if (args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("clipboard-set-text expects one string");
        return lisp_nil();
    }
#ifdef REDEN_HAVE_SDL3
    if (!SDL_SetClipboardText(args->data.cons.car->data.string)) {
        lisp_transaction_error("clipboard-set-text failed");
        return lisp_nil();
    }
    return lisp_bool(true);
#else
    lisp_transaction_error("clipboard-set-text: SDL3 is not available");
    return lisp_nil();
#endif
}

void input_bindings_register(lisp_env *env) {
    if (!env) return;

    /* Keyboard */
    lisp_env_define(env, "key-held?", lisp_builtin(builtin_key_held, "key-held?"));
    lisp_env_define(env, "key-pressed?", lisp_builtin(builtin_key_pressed, "key-pressed?"));
    lisp_env_define(env, "key-released?", lisp_builtin(builtin_key_released, "key-released?"));
    lisp_env_define(env, "key-repeated?", lisp_builtin(builtin_key_repeated, "key-repeated?"));
    lisp_env_define(env, "input-text", lisp_builtin(builtin_text_input, "input-text"));
    lisp_env_define(env, "input-text-mode", lisp_builtin(builtin_text_input_mode, "input-text-mode"));

    /* Mouse */
    lisp_env_define(env, "mouse-button-held?", lisp_builtin(builtin_mouse_button_held, "mouse-button-held?"));
    lisp_env_define(env, "mouse-button-pressed?", lisp_builtin(builtin_mouse_button_pressed, "mouse-button-pressed?"));
    lisp_env_define(env, "mouse-button-released?", lisp_builtin(builtin_mouse_button_released, "mouse-button-released?"));
    lisp_env_define(env, "mouse-x", lisp_builtin(builtin_mouse_x, "mouse-x"));
    lisp_env_define(env, "mouse-y", lisp_builtin(builtin_mouse_y, "mouse-y"));
    lisp_env_define(env, "mouse-pos", lisp_builtin(builtin_mouse_pos, "mouse-pos"));
    lisp_env_define(env, "mouse-wheel-y",
                    lisp_builtin(builtin_mouse_wheel_y, "mouse-wheel-y"));
    lisp_env_define(env, "input-events",
                    lisp_builtin(builtin_input_events, "input-events"));

    /* Gamepad */
    lisp_env_define(env, "gamepad-connected?", lisp_builtin(builtin_gamepad_connected, "gamepad-connected?"));
    lisp_env_define(env, "gamepad-button-held?", lisp_builtin(builtin_gamepad_button_held, "gamepad-button-held?"));
    lisp_env_define(env, "gamepad-button-pressed?", lisp_builtin(builtin_gamepad_button_pressed, "gamepad-button-pressed?"));
    lisp_env_define(env, "gamepad-button-released?", lisp_builtin(builtin_gamepad_button_released, "gamepad-button-released?"));
    lisp_env_define(env, "gamepad-axis", lisp_builtin(builtin_gamepad_axis, "gamepad-axis"));
    lisp_env_define(env, "gamepad-trigger-active?", lisp_builtin(builtin_gamepad_trigger_active, "gamepad-trigger-active?"));
    lisp_env_define(env, "gamepad-trigger-value", lisp_builtin(builtin_gamepad_trigger_value, "gamepad-trigger-value"));

    /* Clipboard */
    lisp_env_define(env, "clipboard-get-text", lisp_builtin(builtin_clipboard_get_text, "clipboard-get-text"));
    lisp_env_define(env, "clipboard-set-text", lisp_builtin(builtin_clipboard_set_text, "clipboard-set-text"));
}
