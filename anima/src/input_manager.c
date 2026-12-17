#include "input_manager.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#ifdef REDEN_HAVE_SDL3
#include <SDL3/SDL.h>

static SDL_Gamepad *sdl_gamepads[4];
static SDL_JoystickID sdl_gamepad_ids[4];

static void input_queue_event(InputState *input, InputEventType type,
                              int32_t a, int32_t b, int32_t c,
                              const char *text);

static KeyCode key_from_sdl(SDL_Keycode key) {
    switch (key) {
#define MAP(sdl_key, our_key) case sdl_key: return our_key
        MAP(SDLK_A, KEY_A);   MAP(SDLK_B, KEY_B);   MAP(SDLK_C, KEY_C);
        MAP(SDLK_D, KEY_D);   MAP(SDLK_E, KEY_E);   MAP(SDLK_F, KEY_F);
        MAP(SDLK_G, KEY_G);   MAP(SDLK_H, KEY_H);   MAP(SDLK_I, KEY_I);
        MAP(SDLK_J, KEY_J);   MAP(SDLK_K, KEY_K);   MAP(SDLK_L, KEY_L);
        MAP(SDLK_M, KEY_M);   MAP(SDLK_N, KEY_N);   MAP(SDLK_O, KEY_O);
        MAP(SDLK_P, KEY_P);   MAP(SDLK_Q, KEY_Q);   MAP(SDLK_R, KEY_R);
        MAP(SDLK_S, KEY_S);   MAP(SDLK_T, KEY_T);   MAP(SDLK_U, KEY_U);
        MAP(SDLK_V, KEY_V);   MAP(SDLK_W, KEY_W);   MAP(SDLK_X, KEY_X);
        MAP(SDLK_Y, KEY_Y);   MAP(SDLK_Z, KEY_Z);
        MAP(SDLK_0, KEY_0);   MAP(SDLK_1, KEY_1);   MAP(SDLK_2, KEY_2);
        MAP(SDLK_3, KEY_3);   MAP(SDLK_4, KEY_4);   MAP(SDLK_5, KEY_5);
        MAP(SDLK_6, KEY_6);   MAP(SDLK_7, KEY_7);   MAP(SDLK_8, KEY_8);
        MAP(SDLK_9, KEY_9);
        MAP(SDLK_KP_0, KEY_0); MAP(SDLK_KP_1, KEY_1); MAP(SDLK_KP_2, KEY_2);
        MAP(SDLK_KP_3, KEY_3); MAP(SDLK_KP_4, KEY_4); MAP(SDLK_KP_5, KEY_5);
        MAP(SDLK_KP_6, KEY_6); MAP(SDLK_KP_7, KEY_7); MAP(SDLK_KP_8, KEY_8);
        MAP(SDLK_KP_9, KEY_9); MAP(SDLK_KP_ENTER, KEY_ENTER);
        MAP(SDLK_SPACE, KEY_SPACE);       MAP(SDLK_RETURN, KEY_ENTER);
        MAP(SDLK_ESCAPE, KEY_ESCAPE);     MAP(SDLK_BACKSPACE, KEY_BACKSPACE);
        MAP(SDLK_TAB, KEY_TAB);           MAP(SDLK_LSHIFT, KEY_LSHIFT);
        MAP(SDLK_RSHIFT, KEY_RSHIFT);     MAP(SDLK_LCTRL, KEY_LCTRL);
        MAP(SDLK_RCTRL, KEY_RCTRL);       MAP(SDLK_LALT, KEY_LALT);
        MAP(SDLK_RALT, KEY_RALT);         MAP(SDLK_LEFT, KEY_LEFT);
        MAP(SDLK_RIGHT, KEY_RIGHT);       MAP(SDLK_UP, KEY_UP);
        MAP(SDLK_DOWN, KEY_DOWN);         MAP(SDLK_HOME, KEY_HOME);
        MAP(SDLK_END, KEY_END);           MAP(SDLK_DELETE, KEY_DELETE);
        MAP(SDLK_F1, KEY_F1);             MAP(SDLK_F2, KEY_F2);
        MAP(SDLK_F3, KEY_F3);             MAP(SDLK_F4, KEY_F4);
        MAP(SDLK_F5, KEY_F5);             MAP(SDLK_F6, KEY_F6);
        MAP(SDLK_LGUI, KEY_LGUI);         MAP(SDLK_RGUI, KEY_RGUI);
#undef MAP
        default: return KEY_UNKNOWN;
    }
}

static MouseButton mouse_from_sdl(Uint8 button) {
    if (button == SDL_BUTTON_LEFT) return BUTTON_LEFT;
    if (button == SDL_BUTTON_MIDDLE) return BUTTON_MIDDLE;
    if (button == SDL_BUTTON_RIGHT) return BUTTON_RIGHT;
    return BUTTON_COUNT;
}

static const SDL_GamepadButton gamepad_buttons[GAMEPAD_BUTTON_COUNT] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
};

static const SDL_GamepadAxis gamepad_axes[GAMEPAD_AXIS_COUNT] = {
    SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY,
    SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY,
    SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
};

static void poll_gamepads(InputState *input) {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (int i = 0; i < 4; i++) {
        SDL_JoystickID id = i < count ? ids[i] : 0;
        if (id != sdl_gamepad_ids[i]) {
            if (sdl_gamepads[i]) SDL_CloseGamepad(sdl_gamepads[i]);
            sdl_gamepads[i] = id ? SDL_OpenGamepad(id) : NULL;
            sdl_gamepad_ids[i] = id;
        }
        GamepadState *gamepad = &input->gamepads[i];
        bool was_connected = gamepad->connected;
        gamepad->connected = sdl_gamepads[i] != NULL;
        if (!was_connected && gamepad->connected)
            input_queue_event(input, INPUT_EVENT_GAMEPAD_CONNECTED, i, 0, 0, NULL);
        if (was_connected && !gamepad->connected)
            input_queue_event(input, INPUT_EVENT_GAMEPAD_DISCONNECTED, i, 0, 0, NULL);
        if (!gamepad->connected) {
            for (int b = 0; b < GAMEPAD_BUTTON_COUNT; b++) {
                if (gamepad->buttons[b])
                    input_queue_event(input, INPUT_EVENT_GAMEPAD_BUTTON_RELEASED,
                                      i, b, 0, NULL);
            }
            memset(gamepad->buttons, 0, sizeof(gamepad->buttons));
            memset(gamepad->axes, 0, sizeof(gamepad->axes));
            continue;
        }
        for (int b = 0; b < GAMEPAD_BUTTON_COUNT; b++) {
            bool was_pressed = gamepad->buttons[b];
            bool pressed = SDL_GetGamepadButton(sdl_gamepads[i], gamepad_buttons[b]);
            if (pressed != was_pressed)
                input_queue_event(input,
                    pressed ? INPUT_EVENT_GAMEPAD_BUTTON_PRESSED
                            : INPUT_EVENT_GAMEPAD_BUTTON_RELEASED,
                    i, b, 0, NULL);
            gamepad->buttons[b] = pressed;
        }
        for (int a = 0; a < GAMEPAD_AXIS_COUNT; a++) {
            Sint16 value = SDL_GetGamepadAxis(sdl_gamepads[i], gamepad_axes[a]);
            float axis = (float)value / 32767.0f;
            if (fabsf(axis - gamepad->axes[a]) > 0.02f)
                input_queue_event(input, INPUT_EVENT_GAMEPAD_AXIS_CHANGED,
                                  i, a, (int32_t)(axis * 1000.0f), NULL);
            gamepad->axes[a] = axis;
        }
    }
    SDL_free(ids);
}
#endif

/*
 * INPUT_MANAGER.C
 * 
 * Input state management and polling.
 * Abstracts SDL3 input calls.
 * Maintains current/previous frame state for pressed/released detection.
 */

void input_init(InputState* input) {
    memset(input, 0, sizeof(InputState));
    input->deadzone_stick = 0.15f;
    input->deadzone_trigger = 0.1f;
}

void input_shutdown(InputState* input) {
#ifdef REDEN_HAVE_SDL3
    for (int i = 0; i < 4; i++) {
        if (sdl_gamepads[i]) SDL_CloseGamepad(sdl_gamepads[i]);
        sdl_gamepads[i] = NULL;
        sdl_gamepad_ids[i] = 0;
    }
#endif
    memset(input, 0, sizeof(InputState));
}

#ifdef REDEN_HAVE_SDL3
static void input_queue_event(InputState *input, InputEventType type,
                              int32_t a, int32_t b, int32_t c,
                              const char *text) {
    if (!input || input->event_count >= INPUT_EVENT_CAPACITY) {
        if (input) input->event_overflowed = true;
        return;
    }
    InputEvent *event = &input->events[input->event_count++];
    memset(event, 0, sizeof(*event));
    event->type = type;
    event->a = a;
    event->b = b;
    event->c = c;
    if (text) {
        strncpy(event->text, text, sizeof(event->text) - 1);
        event->text[sizeof(event->text) - 1] = '\0';
    }
}

static void input_apply_event(InputState *input, const SDL_Event *event) {
    if (event->type == SDL_EVENT_KEY_DOWN) {
        KeyCode key = key_from_sdl(event->key.key);
        if (key != KEY_UNKNOWN) {
            if (!input->keys[key]) {
                input->keys_pressed[key] = true;
                input_queue_event(input, INPUT_EVENT_KEY_PRESSED, key, 0, 0, NULL);
            }
            if (event->key.repeat) input->keys_repeated[key] = true;
            input->keys[key] = true;
        }
    } else if (event->type == SDL_EVENT_TEXT_INPUT) {
        size_t used = strlen(input->text_input);
        size_t length = strlen(event->text.text);
        if (length >= sizeof(input->text_input) - used) {
            input->text_input_overflow = true;
            fprintf(stderr, "[INPUT] Text input exceeds the per-frame limit\n");
        } else {
            memcpy(input->text_input + used, event->text.text, length + 1);
            input_queue_event(input, INPUT_EVENT_TEXT_INPUT, 0, 0, 0,
                              event->text.text);
        }
    } else if (event->type == SDL_EVENT_KEY_UP) {
        KeyCode key = key_from_sdl(event->key.key);
        if (key != KEY_UNKNOWN) {
            if (input->keys[key])
                input_queue_event(input, INPUT_EVENT_KEY_RELEASED, key, 0, 0, NULL);
            input->keys[key] = false;
            input->keys_released[key] = true;
        }
    } else if (event->type == SDL_EVENT_MOUSE_MOTION) {
        int32_t old_x = input->mouse.x;
        int32_t old_y = input->mouse.y;
#ifdef __EMSCRIPTEN__
        SDL_Window *window = SDL_GetWindowFromID(event->motion.windowID);
        SDL_Renderer *renderer = window ? SDL_GetRenderer(window) : NULL;
        float x = event->motion.x, y = event->motion.y;
        if (!renderer || !SDL_RenderCoordinatesFromWindow(renderer, x, y, &x, &y)) {
            fprintf(stderr, "[INPUT] Could not convert mouse position: %s\n", SDL_GetError());
            return;
        }
        input->mouse.x = (int32_t)x;
        input->mouse.y = (int32_t)y;
#else
        input->mouse.x = (int32_t)event->motion.x;
        input->mouse.y = (int32_t)event->motion.y;
#endif
        if (input->mouse.x != old_x || input->mouse.y != old_y)
            input_queue_event(input, INPUT_EVENT_MOUSE_MOVED,
                              input->mouse.x, input->mouse.y, 0, NULL);
    } else if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        MouseButton button = mouse_from_sdl(event->button.button);
        if (button != BUTTON_COUNT) {
            if (!input->mouse.buttons[button]) {
                input->mouse.buttons_pressed[button] = true;
                input_queue_event(input, INPUT_EVENT_MOUSE_BUTTON_PRESSED,
                                  button, (int32_t)event->button.x,
                                  (int32_t)event->button.y, NULL);
            }
            input->mouse.buttons[button] = true;
        }
    } else if (event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        MouseButton button = mouse_from_sdl(event->button.button);
        if (button != BUTTON_COUNT) {
            if (input->mouse.buttons[button])
                input_queue_event(input, INPUT_EVENT_MOUSE_BUTTON_RELEASED,
                                  button, (int32_t)event->button.x,
                                  (int32_t)event->button.y, NULL);
            input->mouse.buttons[button] = false;
            input->mouse.buttons_released[button] = true;
        }
    } else if (event->type == SDL_EVENT_MOUSE_WHEEL) {
        input->mouse.wheel_x = (int32_t)event->wheel.x;
        input->mouse.wheel_y = (int32_t)event->wheel.y;
        if (input->mouse.wheel_x || input->mouse.wheel_y)
            input_queue_event(input, INPUT_EVENT_MOUSE_WHEEL,
                              input->mouse.wheel_x, input->mouse.wheel_y,
                              0, NULL);
    } else if (event->type == SDL_EVENT_WINDOW_RESIZED) {
        input_queue_event(input, INPUT_EVENT_WINDOW_RESIZED,
                          event->window.data1, event->window.data2, 0, NULL);
    } else if (event->type == SDL_EVENT_WINDOW_EXPOSED) {
        input_queue_event(input, INPUT_EVENT_WINDOW_EXPOSED, 0, 0, 0, NULL);
    } else if (event->type == SDL_EVENT_QUIT) {
        input->keys[KEY_ESCAPE] = true;
        input->keys_pressed[KEY_ESCAPE] = true;
        input_queue_event(input, INPUT_EVENT_QUIT, 0, 0, 0, NULL);
    }
}
#endif

static bool input_update_internal(InputState *input, bool wait, uint32_t timeout_ms) {
    /* Clear per-frame edge latches before draining SDL's event queue. A down
     * and up can both arrive between frames; keep the press edge even if the
     * final held state is already false. */
    memset(input->keys_pressed, 0, sizeof(input->keys_pressed));
    memset(input->keys_released, 0, sizeof(input->keys_released));
    memset(input->keys_repeated, 0, sizeof(input->keys_repeated));
    input->text_input[0] = '\0';
    input->text_input_overflow = false;
    memset(input->mouse.buttons_pressed, 0, sizeof(input->mouse.buttons_pressed));
    memset(input->mouse.buttons_released, 0, sizeof(input->mouse.buttons_released));
    input->mouse.wheel_x = 0;
    input->mouse.wheel_y = 0;
#ifdef REDEN_HAVE_SDL3
    SDL_Event event;
    if (wait && SDL_WaitEventTimeout(&event, (int)timeout_ms)) {
        input_apply_event(input, &event);
    }
    while (SDL_PollEvent(&event)) {
        input_apply_event(input, &event);
    }
    poll_gamepads(input);
#else
    (void)wait;
    (void)timeout_ms;
#endif

    // Derive pressed/released transitions from the polled held state.
    for (int i = 0; i < KEY_COUNT; i++) {
        input->keys_pressed[i] = input->keys_pressed[i] ||
                                 (input->keys[i] && !input->keys_previous[i]);
        input->keys_released[i] = input->keys_released[i] ||
                                  (!input->keys[i] && input->keys_previous[i]);
        input->keys_previous[i] = input->keys[i];
    }

    for (int i = 0; i < BUTTON_COUNT; i++) {
        input->mouse.buttons_pressed[i] = input->mouse.buttons_pressed[i] ||
            (input->mouse.buttons[i] && !input->mouse.buttons_previous[i]);
        input->mouse.buttons_released[i] = input->mouse.buttons_released[i] ||
            (!input->mouse.buttons[i] && input->mouse.buttons_previous[i]);
        input->mouse.buttons_previous[i] = input->mouse.buttons[i];
    }

    for (int p = 0; p < 4; p++) {
        for (int i = 0; i < GAMEPAD_BUTTON_COUNT; i++) {
            input->gamepads[p].buttons_pressed[i] =
                input->gamepads[p].buttons[i] && !input->gamepads[p].buttons_previous[i];
            input->gamepads[p].buttons_released[i] =
                !input->gamepads[p].buttons[i] && input->gamepads[p].buttons_previous[i];
            input->gamepads[p].buttons_previous[i] = input->gamepads[p].buttons[i];
        }
    }
    return input->event_count > 0;
}

void input_update(InputState *input) {
    (void)input_update_internal(input, false, 0);
}

bool input_poll_update(InputState *input) {
    return input_update_internal(input, false, 0);
}

bool input_wait_update(InputState *input, uint32_t timeout_ms) {
    return input_update_internal(input, true, timeout_ms);
}

uint32_t input_take_events(InputState *input, InputEvent *events,
                           uint32_t capacity) {
    if (!input || !events || capacity == 0) return 0;
    uint32_t count = input->event_count < capacity ? input->event_count : capacity;
    if (count) memcpy(events, input->events, count * sizeof(*events));
    if (count < input->event_count) {
        memmove(input->events, input->events + count,
                (input->event_count - count) * sizeof(*events));
    }
    input->event_count -= count;
    input->event_overflowed = false;
    return count;
}

bool input_key_held(InputState* input, KeyCode key) {
    if ((unsigned)key < KEY_COUNT) return input->keys[key];
    return false;
}

bool input_key_pressed(InputState* input, KeyCode key) {
    if ((unsigned)key < KEY_COUNT) return input->keys_pressed[key];
    return false;
}

bool input_key_released(InputState* input, KeyCode key) {
    if ((unsigned)key < KEY_COUNT) return input->keys_released[key];
    return false;
}

bool input_mouse_button_held(InputState* input, MouseButton btn) {
    if ((unsigned)btn < BUTTON_COUNT) return input->mouse.buttons[btn];
    return false;
}

bool input_mouse_button_pressed(InputState* input, MouseButton btn) {
    if ((unsigned)btn < BUTTON_COUNT) return input->mouse.buttons_pressed[btn];
    return false;
}

bool input_mouse_button_released(InputState* input, MouseButton btn) {
    if ((unsigned)btn < BUTTON_COUNT) return input->mouse.buttons_released[btn];
    return false;
}

int32_t input_mouse_x(InputState* input) {
    return input->mouse.x;
}

int32_t input_mouse_y(InputState* input) {
    return input->mouse.y;
}

bool input_gamepad_connected(InputState* input, uint32_t pad_index) {
    if (pad_index >= 4) return false;
    return input->gamepads[pad_index].connected;
}

bool input_gamepad_button_held(InputState* input, uint32_t pad_index, GamepadButton btn) {
    if (pad_index >= 4 || btn >= GAMEPAD_BUTTON_COUNT) return false;
    return input->gamepads[pad_index].buttons[btn];
}

bool input_gamepad_button_pressed(InputState* input, uint32_t pad_index, GamepadButton btn) {
    if (pad_index >= 4 || btn >= GAMEPAD_BUTTON_COUNT) return false;
    return input->gamepads[pad_index].buttons_pressed[btn];
}

bool input_gamepad_button_released(InputState* input, uint32_t pad_index, GamepadButton btn) {
    if (pad_index >= 4 || btn >= GAMEPAD_BUTTON_COUNT) return false;
    return input->gamepads[pad_index].buttons_released[btn];
}

float input_gamepad_axis(InputState* input, uint32_t pad_index, GamepadAxis axis) {
    if (pad_index >= 4 || axis >= GAMEPAD_AXIS_COUNT) return 0.0f;
    
    float val = input->gamepads[pad_index].axes[axis];
    
    // Apply deadzone for analog sticks
    if (axis == GAMEPAD_AXIS_LX || axis == GAMEPAD_AXIS_LY || 
        axis == GAMEPAD_AXIS_RX || axis == GAMEPAD_AXIS_RY) {
        if (val > 0.0f && val < input->deadzone_stick) return 0.0f;
        if (val < 0.0f && val > -input->deadzone_stick) return 0.0f;
    }
    
    return val;
}

bool input_gamepad_trigger_active(InputState* input, uint32_t pad_index, GamepadAxis trigger) {
    if (pad_index >= 4) return false;
    
    float val = input->gamepads[pad_index].axes[trigger];
    return val > input->deadzone_trigger;
}

float input_gamepad_trigger_value(InputState* input, uint32_t pad_index, GamepadAxis trigger) {
    if (pad_index >= 4) return 0.0f;
    
    float val = input->gamepads[pad_index].axes[trigger];
    if (val < input->deadzone_trigger) return 0.0f;
    
    // Normalize to 0.0 - 1.0 after deadzone
    return (val - input->deadzone_trigger) / (1.0f - input->deadzone_trigger);
}
