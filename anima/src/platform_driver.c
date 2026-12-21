#include "platform_driver.h"
#include <stdlib.h>
#include <string.h>

/*
 * PLATFORM_DRIVER.C
 *
 * Neutral Platform wrapper and dispatch. The selected compile-time backend
 * implements platform_backend_driver() in platform_sdl.c or
 * platform_headless.c; no SDL headers or types appear here.
 */

struct Platform {
    const PlatformDriver *driver;
    void *state;
    bool initialized;
};

/* Implemented by the single compile-time selected backend translation unit. */
const PlatformDriver *platform_backend_driver(void);

Platform *platform_create_default(void) {
    const PlatformDriver *driver = platform_backend_driver();
    if (!driver || !driver->create_state || !driver->destroy_state) return NULL;
    Platform *platform = calloc(1, sizeof(*platform));
    if (!platform) return NULL;
    platform->state = driver->create_state();
    if (!platform->state) {
        free(platform);
        return NULL;
    }
    platform->driver = driver;
    platform->initialized = false;
    return platform;
}

void platform_destroy(Platform **platform) {
    if (!platform || !*platform) return;
    Platform *self = *platform;
    if (self->driver) {
        if (self->initialized && self->driver->shutdown)
            self->driver->shutdown(self->state);
        self->driver->destroy_state(self->state);
    }
    free(self);
    *platform = NULL;
}

const char *platform_driver_name(const Platform *platform) {
    if (!platform || !platform->driver || !platform->driver->name) return "";
    return platform->driver->name;
}

bool platform_available(const Platform *platform) {
    if (!platform || !platform->driver) return false;
    if (!platform->driver->available) return true;
    return platform->driver->available(platform->state);
}

bool platform_initialized(const Platform *platform) {
    return platform && platform->initialized;
}

bool platform_init(Platform *platform, int width, int height, const char *title) {
    if (!platform || !platform->driver || !platform->driver->init) return false;
    if (platform->initialized) return true;
    if (!platform->driver->init(platform->state, width, height, title))
        return false;
    platform->initialized = true;
    return true;
}

void platform_shutdown(Platform *platform) {
    if (!platform || !platform->driver) return;
    if (platform->initialized && platform->driver->shutdown)
        platform->driver->shutdown(platform->state);
    platform->initialized = false;
}

bool platform_poll_events(Platform *platform, InputState *input) {
    if (!platform || !platform->driver) return false;
    if (!platform->initialized) {
        input_begin_frame(input);
        return input_end_frame(input);
    }
    if (!platform->driver->poll_events) return false;
    return platform->driver->poll_events(platform->state, input);
}

bool platform_wait_events(Platform *platform, InputState *input,
                          uint32_t timeout_ms) {
    if (!platform || !platform->driver) return false;
    if (!platform->initialized) {
        input_begin_frame(input);
        return input_end_frame(input);
    }
    if (!platform->driver->wait_events) {
        if (platform->driver->poll_events)
            return platform->driver->poll_events(platform->state, input);
        input_begin_frame(input);
        return input_end_frame(input);
    }
    return platform->driver->wait_events(platform->state, input, timeout_ms);
}

bool platform_set_text_input_mode(Platform *platform, bool enabled) {
    if (!platform || !platform->driver || !platform->initialized ||
        !platform->driver->set_text_input_mode)
        return false;
    return platform->driver->set_text_input_mode(platform->state, enabled);
}

char *platform_clipboard_get(Platform *platform) {
    if (!platform || !platform->driver || !platform->initialized ||
        !platform->driver->clipboard_get)
        return NULL;
    return platform->driver->clipboard_get(platform->state);
}

void platform_clipboard_free(Platform *platform, char *text) {
    if (!text) return;
    if (!platform || !platform->driver || !platform->driver->clipboard_free) {
        free(text);
        return;
    }
    platform->driver->clipboard_free(platform->state, text);
}

bool platform_clipboard_set(Platform *platform, const char *text) {
    if (!platform || !platform->driver || !platform->initialized ||
        !platform->driver->clipboard_set || !text)
        return false;
    return platform->driver->clipboard_set(platform->state, text);
}

bool platform_random_bytes(Platform *platform, uint8_t *out, size_t count) {
    if (!platform || !platform->driver || !platform->driver->random_bytes ||
        (!out && count))
        return false;
    return platform->driver->random_bytes(platform->state, out, count);
}

bool platform_pref_path(Platform *platform, const char *org, const char *app,
                        char *out, size_t capacity) {
    if (!platform || !platform->driver || !platform->initialized ||
        !platform->driver->pref_path || !out || capacity == 0)
        return false;
    return platform->driver->pref_path(platform->state, org, app,
                                       out, capacity);
}

RenderDevice *platform_create_render_device(Platform *platform) {
    if (!platform || !platform->driver || !platform->initialized ||
        !platform->driver->create_render_device)
        return NULL;
    return platform->driver->create_render_device(platform->state);
}
