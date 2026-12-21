#pragma once
#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

/*
 * INPUT_MANAGER.H
 * 
 * Input abstraction layer for keyboard, mouse, gamepad.
 * Improves on ManEngine's approach:
 *  - Cleaner action binding (map raw input → game action)
 *  - Multi-controller support (up to 4 gamepads)
 *  - Dead zone & trigger handling
 *  - Configurable via YAML
 *  - SDL event queue normalized to REAL event records
 * 
 * Philosophy: Minimize Anima layer.
 * Raw input is captured and exposed; Arbiter (REAL) decides what to do.
 */

typedef enum {
    KEY_UNKNOWN = 0,
    KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J,
    KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T,
    KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
    
    KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9,
    
    KEY_SPACE, KEY_ENTER, KEY_ESCAPE, KEY_BACKSPACE, KEY_TAB,
    KEY_LSHIFT, KEY_RSHIFT, KEY_LCTRL, KEY_RCTRL, KEY_LALT, KEY_RALT,
    
    KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN,
    KEY_HOME, KEY_END, KEY_DELETE,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6,
    KEY_LGUI, KEY_RGUI,
    
    KEY_COUNT
} KeyCode;

typedef enum {
    BUTTON_LEFT,
    BUTTON_MIDDLE,
    BUTTON_RIGHT,
    BUTTON_COUNT
} MouseButton;

typedef enum {
    GAMEPAD_BUTTON_A,
    GAMEPAD_BUTTON_B,
    GAMEPAD_BUTTON_X,
    GAMEPAD_BUTTON_Y,
    GAMEPAD_BUTTON_LB,
    GAMEPAD_BUTTON_RB,
    GAMEPAD_BUTTON_BACK,
    GAMEPAD_BUTTON_START,
    GAMEPAD_BUTTON_LTHUMB,
    GAMEPAD_BUTTON_RTHUMB,
    GAMEPAD_BUTTON_COUNT
} GamepadButton;

typedef enum {
    GAMEPAD_AXIS_LX,
    GAMEPAD_AXIS_LY,
    GAMEPAD_AXIS_RX,
    GAMEPAD_AXIS_RY,
    GAMEPAD_AXIS_LT,
    GAMEPAD_AXIS_RT,
    GAMEPAD_AXIS_COUNT
} GamepadAxis;

typedef struct {
    int32_t x, y;
    int32_t wheel_x, wheel_y;
    bool buttons[BUTTON_COUNT];
    bool buttons_previous[BUTTON_COUNT];
    bool buttons_pressed[BUTTON_COUNT];
    bool buttons_released[BUTTON_COUNT];
} MouseState;

typedef struct {
    bool buttons[GAMEPAD_BUTTON_COUNT];
    bool buttons_previous[GAMEPAD_BUTTON_COUNT];
    bool buttons_pressed[GAMEPAD_BUTTON_COUNT];
    bool buttons_released[GAMEPAD_BUTTON_COUNT];
    
    float axes[GAMEPAD_AXIS_COUNT];  // -1.0 to 1.0
    
    bool connected;
} GamepadState;

#define INPUT_EVENT_CAPACITY 256

typedef enum {
    INPUT_EVENT_KEY_PRESSED,
    INPUT_EVENT_KEY_RELEASED,
    INPUT_EVENT_TEXT_INPUT,
    INPUT_EVENT_MOUSE_MOVED,
    INPUT_EVENT_MOUSE_BUTTON_PRESSED,
    INPUT_EVENT_MOUSE_BUTTON_RELEASED,
    INPUT_EVENT_MOUSE_WHEEL,
    INPUT_EVENT_WINDOW_RESIZED,
    INPUT_EVENT_WINDOW_EXPOSED,
    INPUT_EVENT_GAMEPAD_CONNECTED,
    INPUT_EVENT_GAMEPAD_DISCONNECTED,
    INPUT_EVENT_GAMEPAD_BUTTON_PRESSED,
    INPUT_EVENT_GAMEPAD_BUTTON_RELEASED,
    INPUT_EVENT_GAMEPAD_AXIS_CHANGED,
    INPUT_EVENT_QUIT
} InputEventType;

typedef struct {
    InputEventType type;
    int32_t a;
    int32_t b;
    int32_t c;
    char text[32];
} InputEvent;

typedef struct {
    bool keys[KEY_COUNT];
    bool keys_previous[KEY_COUNT];
    bool keys_pressed[KEY_COUNT];
    bool keys_released[KEY_COUNT];
    bool keys_repeated[KEY_COUNT];
    char text_input[4096];
    bool text_input_overflow;
    
    MouseState mouse;
    GamepadState gamepads[4];  // Up to 4 controllers
    InputEvent events[INPUT_EVENT_CAPACITY];
    uint32_t event_count;
    bool event_overflowed;
    
    float deadzone_stick;      // Threshold for analog stick (0.15 default)
    float deadzone_trigger;    // Threshold for triggers (0.1 default)
} InputState;

/*
 * Lifecycle
 */
void input_init(InputState* input);
void input_shutdown(InputState* input);

/*
 * Platform-neutral event capture.
 * Platform drivers call input_begin_frame(), then platform-neutral
 * input_handle_* helpers for each event, then input_end_frame() to derive
 * pressed/released latches. The input manager never knows about SDL or any
 * other windowing backend.
 */
void input_begin_frame(InputState *input);
bool input_end_frame(InputState *input);
void input_handle_key(InputState *input, KeyCode key, bool down, bool repeat);
void input_handle_text(InputState *input, const char *text);
void input_handle_mouse_move(InputState *input, int32_t x, int32_t y);
void input_handle_mouse_button(InputState *input, MouseButton button,
                               bool down, int32_t x, int32_t y);
void input_handle_mouse_wheel(InputState *input, int32_t x, int32_t y);
void input_handle_window_resized(InputState *input, int32_t width, int32_t height);
void input_handle_window_exposed(InputState *input);
void input_handle_quit(InputState *input);
void input_handle_gamepad_connected(InputState *input, uint32_t pad_index,
                                    bool connected);
void input_handle_gamepad_button(InputState *input, uint32_t pad_index,
                                 GamepadButton button, bool down);
void input_handle_gamepad_axis(InputState *input, uint32_t pad_index,
                               GamepadAxis axis, float value);
/* Drain queued events consumed by REAL's (input-events). */
uint32_t input_take_events(InputState *input, InputEvent *events,
                           uint32_t capacity);

/*
 * Keyboard Queries
 */
bool input_key_held(InputState* input, KeyCode key);
bool input_key_pressed(InputState* input, KeyCode key);
bool input_key_released(InputState* input, KeyCode key);

/*
 * Mouse Queries
 */
bool input_mouse_button_held(InputState* input, MouseButton btn);
bool input_mouse_button_pressed(InputState* input, MouseButton btn);
bool input_mouse_button_released(InputState* input, MouseButton btn);
int32_t input_mouse_x(InputState* input);
int32_t input_mouse_y(InputState* input);

/*
 * Gamepad Queries
 */
bool input_gamepad_connected(InputState* input, uint32_t pad_index);
bool input_gamepad_button_held(InputState* input, uint32_t pad_index, GamepadButton btn);
bool input_gamepad_button_pressed(InputState* input, uint32_t pad_index, GamepadButton btn);
bool input_gamepad_button_released(InputState* input, uint32_t pad_index, GamepadButton btn);
float input_gamepad_axis(InputState* input, uint32_t pad_index, GamepadAxis axis);

/*
 * Deadzone-aware helpers
 */
bool input_gamepad_trigger_active(InputState* input, uint32_t pad_index, GamepadAxis trigger);
float input_gamepad_trigger_value(InputState* input, uint32_t pad_index, GamepadAxis trigger);

#endif // INPUT_MANAGER_H
