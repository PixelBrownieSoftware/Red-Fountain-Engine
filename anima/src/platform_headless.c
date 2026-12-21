#include "platform_driver.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * PLATFORM_HEADLESS.C
 *
 * Compile-time headless/no-window backend. It has no window, event source,
 * clipboard or render device. Headless and console modes skip platform init;
 * this backend keeps platform-neutral bindings and source compilation working
 * without SDL compiled into the binary.
 */

typedef struct {
    int width;
    int height;
} HeadlessPlatformState;

static void *headless_create_state(void) {
    return calloc(1, sizeof(HeadlessPlatformState));
}

static void headless_destroy_state(void *raw) {
    free(raw);
}

static bool headless_available(void *raw) {
    (void)raw;
    return false;
}

static bool headless_init(void *raw, int width, int height, const char *title) {
    (void)raw;
    (void)width;
    (void)height;
    (void)title;
    fprintf(stderr, "[PLATFORM] Headless backend has no window; "
                    "build with REDEN_PLATFORM_BACKEND=SDL for a graphical window\n");
    return false;
}

static void headless_shutdown(void *raw) {
    (void)raw;
}

static bool headless_poll_events(void *raw, InputState *input) {
    (void)raw;
    input_begin_frame(input);
    return input_end_frame(input);
}

static bool headless_wait_events(void *raw, InputState *input, uint32_t timeout_ms) {
    (void)raw;
    (void)timeout_ms;
    input_begin_frame(input);
    return input_end_frame(input);
}

static bool headless_set_text_input_mode(void *raw, bool enabled) {
    (void)raw;
    (void)enabled;
    return false;
}

static char *headless_clipboard_get(void *raw) {
    (void)raw;
    return NULL;
}

static void headless_clipboard_free(void *raw, char *text) {
    (void)raw;
    free(text);
}

static bool headless_clipboard_set(void *raw, const char *text) {
    (void)raw;
    (void)text;
    return false;
}

static bool headless_random_bytes(void *raw, uint8_t *out, size_t count) {
    (void)raw;
    (void)out;
    (void)count;
    return false;
}

static bool headless_pref_path(void *raw, const char *org, const char *app,
                               char *out, size_t capacity) {
    (void)raw;
    (void)org;
    (void)app;
    (void)out;
    (void)capacity;
    return false;
}

static RenderDevice *headless_create_render_device(void *raw) {
    (void)raw;
    return NULL;
}

static const PlatformDriver platform_driver_headless = {
    .name = "headless",
    .create_state = headless_create_state,
    .destroy_state = headless_destroy_state,
    .available = headless_available,
    .init = headless_init,
    .shutdown = headless_shutdown,
    .poll_events = headless_poll_events,
    .wait_events = headless_wait_events,
    .set_text_input_mode = headless_set_text_input_mode,
    .clipboard_get = headless_clipboard_get,
    .clipboard_free = headless_clipboard_free,
    .clipboard_set = headless_clipboard_set,
    .random_bytes = headless_random_bytes,
    .pref_path = headless_pref_path,
    .create_render_device = headless_create_render_device,
};

const PlatformDriver *platform_backend_driver(void) {
    return &platform_driver_headless;
}
