#ifndef PLATFORM_DRIVER_H
#define PLATFORM_DRIVER_H

#include "input_manager.h"
#include "render_driver.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * PLATFORM_DRIVER.H
 *
 * Compile-time pluggable windowing/event/input/platform backend.
 *
 * PlatformDriver owns the native window, event loop, neutral input
 * translation, clipboard/text-input mode and platform services (randomness,
 * preference paths). RenderDriver remains responsible for turn-by-turn draw
 * command execution and is created attached to the platform's window.
 *
 * Backends are selected at CMake configure time
 * (REDEN_PLATFORM_BACKEND=SDL|HEADLESS). Only the selected backend's adapter
 * is compiled into Anima; REAL code and the renderer command buffer see only
 * this neutral interface.
 */

typedef struct Platform Platform;
typedef struct PlatformDriver PlatformDriver;

struct PlatformDriver {
    const char *name;

    void *(*create_state)(void);
    void (*destroy_state)(void *state);
    bool (*available)(void *state);

    /* Create the platform window. width/height/title come from engine config. */
    bool (*init)(void *state, int width, int height, const char *title);
    void (*shutdown)(void *state);

    /* Pump neutral input events into InputState. Return true if events queued. */
    bool (*poll_events)(void *state, InputState *input);
    bool (*wait_events)(void *state, InputState *input, uint32_t timeout_ms);

    /* Platform services used by REAL builtins. */
    bool (*set_text_input_mode)(void *state, bool enabled);
    char *(*clipboard_get)(void *state);
    void (*clipboard_free)(void *state, char *text);
    bool (*clipboard_set)(void *state, const char *text);
    bool (*random_bytes)(void *state, uint8_t *out, size_t count);
    bool (*pref_path)(void *state, const char *org, const char *app,
                      char *out, size_t capacity);

    /* Create the renderer attached to this platform (already initialized). */
    RenderDevice *(*create_render_device)(void *state);
};

Platform *platform_create_default(void);
void platform_destroy(Platform **platform);

const char *platform_driver_name(const Platform *platform);
bool platform_available(const Platform *platform);
bool platform_initialized(const Platform *platform);
bool platform_init(Platform *platform, int width, int height, const char *title);
void platform_shutdown(Platform *platform);

bool platform_poll_events(Platform *platform, InputState *input);
bool platform_wait_events(Platform *platform, InputState *input,
                          uint32_t timeout_ms);
bool platform_set_text_input_mode(Platform *platform, bool enabled);
char *platform_clipboard_get(Platform *platform);
void platform_clipboard_free(Platform *platform, char *text);
bool platform_clipboard_set(Platform *platform, const char *text);
bool platform_random_bytes(Platform *platform, uint8_t *out, size_t count);
bool platform_pref_path(Platform *platform, const char *org, const char *app,
                        char *out, size_t capacity);
RenderDevice *platform_create_render_device(Platform *platform);

#endif // PLATFORM_DRIVER_H
