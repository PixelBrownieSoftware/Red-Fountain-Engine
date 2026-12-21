#define _POSIX_C_SOURCE 200809L
#include "platform_driver.h"
#include "render_driver.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "x11 platform test failed at line %d: %s\n", \
                __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static int clipboard_child(void) {
    Platform *platform = platform_create_default();
    if (!platform || !platform_init(platform, 32, 32, "X11 Clipboard Child")) {
        platform_destroy(&platform);
        return 2;
    }
    char *text = platform_clipboard_get(platform);
    int ok = text && strcmp(text, "Cross-process clipboard") == 0;
    if (text) platform_clipboard_free(platform, text);
    platform_destroy(&platform);
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--clipboard-child") == 0)
        return clipboard_child();

    Platform *platform = platform_create_default();
    CHECK(platform != NULL);
    CHECK(strcmp(platform_driver_name(platform), "x11") == 0);
    if (!platform_available(platform) ||
        !platform_init(platform, 96, 64, "X11 Test")) {
        fprintf(stderr, "x11 platform test skipped: no available X11 display\n");
        platform_destroy(&platform);
        return 0;
    }
    CHECK(platform_initialized(platform));

    RenderDevice *device = platform_create_render_device(platform);
    CHECK(device != NULL);
    CHECK(strcmp(render_device_driver_name(device), "software") == 0);
    CHECK(render_device_is_software(device));
    CHECK(render_device_available(device));

    CHECK(render_device_begin_frame(device));
    CHECK(render_device_clear(device, 12, 34, 56, 255));
    CHECK(render_device_draw_rect(device, 4, 4, 8, 8, 200, 100, 50, 255, true));
    CHECK(render_device_draw_text(device, "X11", 20, 20, 255, 255, 255, 255, 1.0f));
    CHECK(render_device_end_frame(device));
    CHECK(render_device_present(device));

    uint8_t px[4] = {0};
    CHECK(render_device_software_pixel(device, 0, 0, px));
    CHECK(px[0] == 12 && px[1] == 34 && px[2] == 56);
    CHECK(render_device_software_pixel(device, 5, 5, px));
    CHECK(px[0] == 200 && px[1] == 100 && px[2] == 50);
    CHECK(render_device_software_pixel(device, 21, 22, px));
    CHECK(px[0] == 255 && px[1] == 255 && px[2] == 255);

    CHECK(render_device_set_cursor(device, 3));
    CHECK(!render_device_set_cursor(device, 99));

    InputState input;
    input_init(&input);
    CHECK(!platform_poll_events(platform, &input));
    CHECK(!platform_wait_events(platform, &input, 1));
    CHECK(platform_set_text_input_mode(platform, true));
    CHECK(platform_set_text_input_mode(platform, false));
    CHECK(platform_clipboard_set(platform, "RedFountain X11 clipboard"));
    char *clipboard = platform_clipboard_get(platform);
    CHECK(clipboard != NULL);
    CHECK(strcmp(clipboard, "RedFountain X11 clipboard") == 0);
    platform_clipboard_free(platform, clipboard);

    /* Cross-process selection request: the child requests UTF8_STRING while
       this process must keep pumping its event loop to answer SelectionRequest. */
    CHECK(platform_clipboard_set(platform, "Cross-process clipboard"));
    pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        execl("/proc/self/exe", "x11_platform_test", "--clipboard-child", NULL);
        _exit(127);
    }
    int child_status = -1;
    bool child_done = false;
    for (int i = 0; i < 200; i++) {
        platform_poll_events(platform, &input);
        pid_t waited = waitpid(child, &child_status, WNOHANG);
        if (waited == child) {
            child_done = true;
            break;
        }
        struct timespec pause = {0, 10 * 1000 * 1000};
        nanosleep(&pause, NULL);
    }
    if (!child_done) {
        kill(child, SIGKILL);
        waitpid(child, &child_status, 0);
    }
    CHECK(child_done);
    CHECK(WIFEXITED(child_status) && WEXITSTATUS(child_status) == 0);
    char pref[128];
    CHECK(platform_pref_path(platform, "RedFountainTest", "App", pref, sizeof(pref)));
    CHECK(strstr(pref, "RedFountainTest/App") != NULL);
    uint8_t random_bytes[8] = {0};
    CHECK(platform_random_bytes(platform, random_bytes, sizeof(random_bytes)));

    /* The renderer is owned by the renderer module in the normal engine; this
       standalone test destroys it before tearing down the platform. */
    render_device_destroy(&device);
    CHECK(device == NULL);
    platform_shutdown(platform);
    CHECK(!platform_initialized(platform));
    platform_destroy(&platform);
    CHECK(platform == NULL);
    return 0;
}
