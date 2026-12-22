#include "platform_driver.h"
#include "input_manager.h"
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "platform driver test failed at line %d: %s\n", \
                __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static int check_neutral_input(void) {
    InputState input;
    input_init(&input);
    input_begin_frame(&input);

    input_handle_key(&input, KEY_A, true, false);
    input_handle_text(&input, "hi");
    input_handle_mouse_move(&input, 10, 20);
    input_handle_mouse_button(&input, BUTTON_LEFT, true, 10, 20);
    input_handle_window_resized(&input, 800, 600);
    CHECK(input_end_frame(&input));

    CHECK(input_key_held(&input, KEY_A));
    CHECK(input_key_pressed(&input, KEY_A));
    CHECK(!input_key_released(&input, KEY_A));
    CHECK(strcmp(input.text_input, "hi") == 0);
    CHECK(input_mouse_x(&input) == 10 && input_mouse_y(&input) == 20);
    CHECK(input_mouse_button_held(&input, BUTTON_LEFT));
    CHECK(input_mouse_button_pressed(&input, BUTTON_LEFT));
    CHECK(input.event_count == 5);

    InputEvent events[INPUT_EVENT_CAPACITY];
    uint32_t count = input_take_events(&input, events, INPUT_EVENT_CAPACITY);
    CHECK(count == 5);
    CHECK(events[0].type == INPUT_EVENT_KEY_PRESSED && events[0].a == KEY_A);
    CHECK(events[1].type == INPUT_EVENT_TEXT_INPUT);
    CHECK(events[2].type == INPUT_EVENT_MOUSE_MOVED);
    CHECK(events[3].type == INPUT_EVENT_MOUSE_BUTTON_PRESSED);
    CHECK(events[4].type == INPUT_EVENT_WINDOW_RESIZED);

    input_begin_frame(&input);
    input_handle_key(&input, KEY_A, false, false);
    input_handle_mouse_button(&input, BUTTON_LEFT, false, 10, 20);
    CHECK(input_end_frame(&input));
    CHECK(!input_key_held(&input, KEY_A));
    CHECK(input_key_released(&input, KEY_A));
    CHECK(!input_key_pressed(&input, KEY_A));
    CHECK(input_mouse_button_released(&input, BUTTON_LEFT));

    input_begin_frame(&input);
    input_handle_quit(&input);
    CHECK(input_end_frame(&input));
    CHECK(input_key_held(&input, KEY_ESCAPE));
    input_shutdown(&input);

    /* Consecutive motion events coalesce to the latest position per frame. */
    InputState coalesce;
    input_init(&coalesce);
    input_begin_frame(&coalesce);
    input_handle_mouse_move(&coalesce, 4, 5);
    input_handle_mouse_move(&coalesce, 6, 7);
    input_handle_mouse_move(&coalesce, 8, 9);
    CHECK(input_end_frame(&coalesce));
    CHECK(input_mouse_x(&coalesce) == 8 && input_mouse_y(&coalesce) == 9);
    CHECK(coalesce.event_count == 1);
    uint32_t coalesced_count = input_take_events(
        &coalesce, events, INPUT_EVENT_CAPACITY);
    CHECK(coalesced_count == 1);
    CHECK(events[0].type == INPUT_EVENT_MOUSE_MOVED &&
          events[0].a == 8 && events[0].b == 9);
    input_shutdown(&coalesce);
    return 0;
}

int main(void) {
    CHECK(check_neutral_input() == 0);

    Platform *platform = platform_create_default();
    CHECK(platform != NULL);
    CHECK(!platform_initialized(platform));
#if defined(REDEN_BACKEND_SDL)
    CHECK(strcmp(platform_driver_name(platform), "sdl") == 0);
    CHECK(platform_available(platform));
#elif defined(REDEN_BACKEND_X11)
    CHECK(strcmp(platform_driver_name(platform), "x11") == 0);
#else
    CHECK(strcmp(platform_driver_name(platform), "headless") == 0);
    CHECK(!platform_available(platform));
#endif

    InputState input;
    input_init(&input);
    CHECK(!platform_poll_events(platform, &input));
    CHECK(!platform_wait_events(platform, &input, 1));
    CHECK(!platform_set_text_input_mode(platform, true));
    CHECK(platform_clipboard_get(platform) == NULL);
    CHECK(!platform_clipboard_set(platform, "ignored"));
    char pref[64];
    CHECK(!platform_pref_path(platform, "org", "app", pref, sizeof(pref)));
    RenderDevice *renderer = platform_create_render_device(platform);
    CHECK(renderer == NULL);
#if !defined(REDEN_BACKEND_SDL) && !defined(REDEN_BACKEND_X11)
    CHECK(!platform_init(platform, 320, 200, "test"));
    CHECK(!platform_initialized(platform));
    CHECK(!platform_available(platform));
#endif
    platform_shutdown(platform);
    platform_destroy(&platform);
    CHECK(platform == NULL);
    return 0;
}
