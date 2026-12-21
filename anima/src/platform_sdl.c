#include "platform_driver.h"
#include "input_manager.h"
#include "renderer_2d.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * PLATFORM_SDL.C
 *
 * Compile-time SDL3 platform backend. Owns the SDL window, event pump,
 * neutral input translation, gamepads, clipboard/text-input mode, random
 * bytes, preference paths and attached SDL RenderDevice creation.
 *
 * No SDL types leave this translation unit.
 */

typedef struct {
    bool initialized;
    SDL_Window *window;
    int width;
    int height;
    char title[256];
    SDL_Gamepad *gamepads[4];
    SDL_JoystickID gamepad_ids[4];
} SdlPlatformState;

static void sdl_platform_shutdown(void *raw);

static void *sdl_platform_create_state(void) {
    return calloc(1, sizeof(SdlPlatformState));
}

static void sdl_platform_destroy_state(void *raw) {
    SdlPlatformState *state = raw;
    if (!state) return;
    sdl_platform_shutdown(state);
    free(state);
}

static bool sdl_platform_available(void *raw) {
    (void)raw;
    return true;
}

static void sdl_platform_shutdown(void *raw) {
    SdlPlatformState *state = raw;
    if (!state) return;
    for (int i = 0; i < 4; i++) {
        if (state->gamepads[i]) SDL_CloseGamepad(state->gamepads[i]);
        state->gamepads[i] = NULL;
        state->gamepad_ids[i] = 0;
    }
    if (state->window) {
        SDL_DestroyWindow(state->window);
        state->window = NULL;
    }
    if (state->initialized) {
        SDL_Quit();
        state->initialized = false;
    }
}

static bool sdl_platform_init(void *raw, int width, int height, const char *title) {
    SdlPlatformState *state = raw;
    if (!state) return false;
    if (state->initialized) return true;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "[PLATFORM] SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    state->window = SDL_CreateWindow(title ? title : "RedFountainEngine",
                                     width, height, SDL_WINDOW_RESIZABLE);
    if (!state->window) {
        fprintf(stderr, "[PLATFORM] SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return false;
    }
    renderer_2d_set_window_icon(state->window);
    state->width = width;
    state->height = height;
    snprintf(state->title, sizeof(state->title), "%s",
             title ? title : "RedFountainEngine");
    state->initialized = true;
    printf("[PLATFORM] SDL3 window backend initialized: %dx%d %s\n",
           width, height, state->title);
    return true;
}

static KeyCode sdl_key_to_neutral(SDL_Keycode key) {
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

static MouseButton sdl_mouse_to_neutral(Uint8 button) {
    if (button == SDL_BUTTON_LEFT) return BUTTON_LEFT;
    if (button == SDL_BUTTON_MIDDLE) return BUTTON_MIDDLE;
    if (button == SDL_BUTTON_RIGHT) return BUTTON_RIGHT;
    return BUTTON_COUNT;
}

static const SDL_GamepadButton sdl_gamepad_buttons[GAMEPAD_BUTTON_COUNT] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
};

static const SDL_GamepadAxis sdl_gamepad_axes[GAMEPAD_AXIS_COUNT] = {
    SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY,
    SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY,
    SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
};

static void sdl_platform_poll_gamepads(SdlPlatformState *state, InputState *input) {
    if (!state || !state->initialized) return;
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (int i = 0; i < 4; i++) {
        SDL_JoystickID id = i < count ? ids[i] : 0;
        if (id != state->gamepad_ids[i]) {
            if (state->gamepads[i]) SDL_CloseGamepad(state->gamepads[i]);
            state->gamepads[i] = id ? SDL_OpenGamepad(id) : NULL;
            state->gamepad_ids[i] = id;
        }
        bool connected = state->gamepads[i] != NULL;
        input_handle_gamepad_connected(input, (uint32_t)i, connected);
        if (!connected) continue;
        for (int b = 0; b < GAMEPAD_BUTTON_COUNT; b++) {
            bool pressed = SDL_GetGamepadButton(state->gamepads[i],
                                                sdl_gamepad_buttons[b]);
            input_handle_gamepad_button(input, (uint32_t)i,
                                        (GamepadButton)b, pressed);
        }
        for (int a = 0; a < GAMEPAD_AXIS_COUNT; a++) {
            Sint16 value = SDL_GetGamepadAxis(state->gamepads[i],
                                              sdl_gamepad_axes[a]);
            input_handle_gamepad_axis(input, (uint32_t)i,
                                      (GamepadAxis)a,
                                      (float)value / 32767.0f);
        }
    }
    SDL_free(ids);
}

static void sdl_platform_apply_event(SdlPlatformState *state, InputState *input,
                                     const SDL_Event *event) {
    (void)state;
    if (event->type == SDL_EVENT_KEY_DOWN) {
        KeyCode key = sdl_key_to_neutral(event->key.key);
        if (key != KEY_UNKNOWN)
            input_handle_key(input, key, true, event->key.repeat);
    } else if (event->type == SDL_EVENT_TEXT_INPUT) {
        input_handle_text(input, event->text.text);
    } else if (event->type == SDL_EVENT_KEY_UP) {
        KeyCode key = sdl_key_to_neutral(event->key.key);
        if (key != KEY_UNKNOWN)
            input_handle_key(input, key, false, false);
    } else if (event->type == SDL_EVENT_MOUSE_MOTION) {
#ifdef __EMSCRIPTEN__
        SDL_Window *window = SDL_GetWindowFromID(event->motion.windowID);
        SDL_Renderer *renderer = window ? SDL_GetRenderer(window) : NULL;
        float x = event->motion.x, y = event->motion.y;
        if (!renderer || !SDL_RenderCoordinatesFromWindow(renderer, x, y, &x, &y)) {
            fprintf(stderr, "[PLATFORM] Could not convert mouse position: %s\n",
                    SDL_GetError());
            return;
        }
        input_handle_mouse_move(input, (int32_t)x, (int32_t)y);
#else
        input_handle_mouse_move(input, (int32_t)event->motion.x,
                                (int32_t)event->motion.y);
#endif
    } else if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        MouseButton button = sdl_mouse_to_neutral(event->button.button);
        input_handle_mouse_button(input, button, true,
                                  (int32_t)event->button.x,
                                  (int32_t)event->button.y);
    } else if (event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        MouseButton button = sdl_mouse_to_neutral(event->button.button);
        input_handle_mouse_button(input, button, false,
                                  (int32_t)event->button.x,
                                  (int32_t)event->button.y);
    } else if (event->type == SDL_EVENT_MOUSE_WHEEL) {
        input_handle_mouse_wheel(input, (int32_t)event->wheel.x,
                                 (int32_t)event->wheel.y);
    } else if (event->type == SDL_EVENT_WINDOW_RESIZED) {
        input_handle_window_resized(input, event->window.data1,
                                    event->window.data2);
    } else if (event->type == SDL_EVENT_WINDOW_EXPOSED) {
        input_handle_window_exposed(input);
    } else if (event->type == SDL_EVENT_QUIT) {
        input_handle_quit(input);
    }
}

static bool sdl_platform_poll_events(void *raw, InputState *input) {
    SdlPlatformState *state = raw;
    if (!input) return false;
    input_begin_frame(input);
    if (state && state->initialized) {
        SDL_Event event;
        while (SDL_PollEvent(&event))
            sdl_platform_apply_event(state, input, &event);
        sdl_platform_poll_gamepads(state, input);
    }
    return input_end_frame(input);
}

static bool sdl_platform_wait_events(void *raw, InputState *input,
                                     uint32_t timeout_ms) {
    SdlPlatformState *state = raw;
    if (!input) return false;
    input_begin_frame(input);
    if (state && state->initialized) {
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, (int)timeout_ms))
            sdl_platform_apply_event(state, input, &event);
        while (SDL_PollEvent(&event))
            sdl_platform_apply_event(state, input, &event);
        sdl_platform_poll_gamepads(state, input);
    }
    return input_end_frame(input);
}

static bool sdl_platform_set_text_input_mode(void *raw, bool enabled) {
    SdlPlatformState *state = raw;
    if (!state || !state->initialized || !state->window) return false;
    SDL_Window *window = SDL_GetKeyboardFocus();
    if (!window) window = state->window;
    if (SDL_TextInputActive(window) == enabled) return true;
    return enabled ? SDL_StartTextInput(window) : SDL_StopTextInput(window);
}

static char *sdl_platform_clipboard_get(void *raw) {
    SdlPlatformState *state = raw;
    if (!state || !state->initialized) return NULL;
    char *text = SDL_GetClipboardText();
    if (!text) return NULL;
    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (copy) memcpy(copy, text, length);
    SDL_free(text);
    return copy;
}

static void sdl_platform_clipboard_free(void *raw, char *text) {
    (void)raw;
    free(text);
}

static bool sdl_platform_clipboard_set(void *raw, const char *text) {
    SdlPlatformState *state = raw;
    if (!state || !state->initialized || !text) return false;
    return SDL_SetClipboardText(text);
}

static bool sdl_platform_random_bytes(void *raw, uint8_t *out, size_t count) {
    (void)raw;
    if (!out && count) return false;
    size_t offset = 0;
    while (offset < count) {
        uint32_t bits = SDL_rand_bits();
        for (int i = 0; i < 4 && offset < count; i++)
            out[offset++] = (uint8_t)(bits >> (i * 8));
    }
    return true;
}

static bool sdl_platform_pref_path(void *raw, const char *org, const char *app,
                                   char *out, size_t capacity) {
    SdlPlatformState *state = raw;
    if (!state || !state->initialized || !out || capacity == 0) return false;
    char *pref = SDL_GetPrefPath(org ? org : "RedFountain",
                                 app ? app : "App");
    if (!pref) return false;
    int written = snprintf(out, capacity, "%s", pref);
    SDL_free(pref);
    return written > 0 && (size_t)written < capacity;
}

static RenderDevice *sdl_platform_create_render_device(void *raw) {
    SdlPlatformState *state = raw;
    if (!state || !state->initialized || !state->window) return NULL;
    return render_device_create_sdl_attached(state->window, state->width,
                                             state->height, state->title);
}

static const PlatformDriver platform_driver_sdl = {
    .name = "sdl",
    .create_state = sdl_platform_create_state,
    .destroy_state = sdl_platform_destroy_state,
    .available = sdl_platform_available,
    .init = sdl_platform_init,
    .shutdown = sdl_platform_shutdown,
    .poll_events = sdl_platform_poll_events,
    .wait_events = sdl_platform_wait_events,
    .set_text_input_mode = sdl_platform_set_text_input_mode,
    .clipboard_get = sdl_platform_clipboard_get,
    .clipboard_free = sdl_platform_clipboard_free,
    .clipboard_set = sdl_platform_clipboard_set,
    .random_bytes = sdl_platform_random_bytes,
    .pref_path = sdl_platform_pref_path,
    .create_render_device = sdl_platform_create_render_device,
};

const PlatformDriver *platform_backend_driver(void) {
    return &platform_driver_sdl;
}
