#include "input_manager.h"
#include <stdio.h>
#include <string.h>

/*
 * INPUT_MANAGER.C
 *
 * Platform-neutral input state. Window/platform drivers translate native
 * events into input_handle_* calls; this file owns held/edge state, the
 * per-frame event queue and query helpers. No backend headers are included.
 */

void input_init(InputState* input) {
    memset(input, 0, sizeof(InputState));
}

void input_shutdown(InputState* input) {
    if (!input) return;
    memset(input, 0, sizeof(InputState));
}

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

void input_begin_frame(InputState *input) {
    if (!input) return;
    /* Clear per-frame edge latches before draining platform events. A down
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
}

bool input_end_frame(InputState *input) {
    if (!input) return false;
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
    return input->event_count > 0;
}

void input_handle_key(InputState *input, KeyCode key, bool down, bool repeat) {
    if (!input || (unsigned)key >= KEY_COUNT) return;
    if (down) {
        if (!input->keys[key]) {
            input->keys_pressed[key] = true;
            input_queue_event(input, INPUT_EVENT_KEY_PRESSED, key, 0, 0, NULL);
        }
        if (repeat) input->keys_repeated[key] = true;
        input->keys[key] = true;
    } else {
        if (input->keys[key])
            input_queue_event(input, INPUT_EVENT_KEY_RELEASED, key, 0, 0, NULL);
        input->keys[key] = false;
        input->keys_released[key] = true;
    }
}

void input_handle_text(InputState *input, const char *text) {
    if (!input || !text) return;
    size_t used = strlen(input->text_input);
    size_t length = strlen(text);
    if (length >= sizeof(input->text_input) - used) {
        input->text_input_overflow = true;
        fprintf(stderr, "[INPUT] Text input exceeds the per-frame limit\n");
        return;
    }
    memcpy(input->text_input + used, text, length + 1);
    input_queue_event(input, INPUT_EVENT_TEXT_INPUT, 0, 0, 0, text);
}

void input_handle_mouse_move(InputState *input, int32_t x, int32_t y) {
    if (!input) return;
    int32_t old_x = input->mouse.x;
    int32_t old_y = input->mouse.y;
    input->mouse.x = x;
    input->mouse.y = y;
    if (x != old_x || y != old_y) {
        /* Coalesce consecutive motion events within a frame. Consumers only
         * need the latest pointer position per frame; keeping every X11
         * motion event causes redundant hover/drag work and buffer pressure. */
        if (input->event_count > 0 &&
            input->events[input->event_count - 1].type == INPUT_EVENT_MOUSE_MOVED) {
            InputEvent *last = &input->events[input->event_count - 1];
            last->a = x;
            last->b = y;
        } else {
            input_queue_event(input, INPUT_EVENT_MOUSE_MOVED, x, y, 0, NULL);
        }
    }
}

void input_handle_mouse_button(InputState *input, MouseButton button,
                               bool down, int32_t x, int32_t y) {
    if (!input || (unsigned)button >= BUTTON_COUNT) return;
    if (down) {
        if (!input->mouse.buttons[button]) {
            input->mouse.buttons_pressed[button] = true;
            input_queue_event(input, INPUT_EVENT_MOUSE_BUTTON_PRESSED,
                              button, x, y, NULL);
        }
        input->mouse.buttons[button] = true;
    } else {
        if (input->mouse.buttons[button])
            input_queue_event(input, INPUT_EVENT_MOUSE_BUTTON_RELEASED,
                              button, x, y, NULL);
        input->mouse.buttons[button] = false;
        input->mouse.buttons_released[button] = true;
    }
}

void input_handle_mouse_wheel(InputState *input, int32_t x, int32_t y) {
    if (!input) return;
    input->mouse.wheel_x = x;
    input->mouse.wheel_y = y;
    if (x || y)
        input_queue_event(input, INPUT_EVENT_MOUSE_WHEEL, x, y, 0, NULL);
}

void input_handle_window_resized(InputState *input, int32_t width, int32_t height) {
    input_queue_event(input, INPUT_EVENT_WINDOW_RESIZED, width, height, 0, NULL);
}

void input_handle_window_exposed(InputState *input) {
    input_queue_event(input, INPUT_EVENT_WINDOW_EXPOSED, 0, 0, 0, NULL);
}

void input_handle_quit(InputState *input) {
    if (!input) return;
    input->keys[KEY_ESCAPE] = true;
    input->keys_pressed[KEY_ESCAPE] = true;
    input_queue_event(input, INPUT_EVENT_QUIT, 0, 0, 0, NULL);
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
    if (input && (unsigned)key < KEY_COUNT) return input->keys[key];
    return false;
}

bool input_key_pressed(InputState* input, KeyCode key) {
    if (input && (unsigned)key < KEY_COUNT) return input->keys_pressed[key];
    return false;
}

bool input_key_released(InputState* input, KeyCode key) {
    if (input && (unsigned)key < KEY_COUNT) return input->keys_released[key];
    return false;
}

bool input_mouse_button_held(InputState* input, MouseButton btn) {
    if (input && (unsigned)btn < BUTTON_COUNT) return input->mouse.buttons[btn];
    return false;
}

bool input_mouse_button_pressed(InputState* input, MouseButton btn) {
    if (input && (unsigned)btn < BUTTON_COUNT) return input->mouse.buttons_pressed[btn];
    return false;
}

bool input_mouse_button_released(InputState* input, MouseButton btn) {
    if (input && (unsigned)btn < BUTTON_COUNT) return input->mouse.buttons_released[btn];
    return false;
}

int32_t input_mouse_x(InputState* input) {
    return input ? input->mouse.x : 0;
}

int32_t input_mouse_y(InputState* input) {
    return input ? input->mouse.y : 0;
}
