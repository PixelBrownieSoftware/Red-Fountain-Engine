#include "render_driver.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "render driver test failed at line %d: %s\n", \
                __LINE__, #condition); \
        return 1; \
    } \
} while (0)

int main(void) {
    RenderDevice *device = render_device_create_recording(320, 200);
    CHECK(device != NULL);
    CHECK(strcmp(render_device_driver_name(device), "recording") == 0);
    CHECK(render_device_available(device));
    size_t submit_count = render_device_submit_count(device);
    CHECK(submit_count == 0);

    int width = 0, height = 0;
    render_device_get_size(device, &width, &height);
    CHECK(width == 320 && height == 200);
    CHECK(render_device_set_size(device, 640, 360));
    render_device_get_size(device, &width, &height);
    CHECK(width == 640 && height == 360);

    CHECK(render_device_begin_frame(device));
    CHECK(render_device_commands(device) != NULL);
    CHECK(render_device_commands(device)->count == 0);

    CHECK(render_device_clear(device, 1, 2, 3, 4));
    CHECK(render_device_draw_rect(device, 10, 20, 30, 40, 5, 6, 7, 8, true));
    CHECK(render_device_draw_line(device, 1, 2, 3, 4, 5, 6, 7, 8, 9));
    CHECK(render_device_draw_text(device, "hello world", 11, 12,
                                  13, 14, 15, 16, 1.5f));
    uint32_t texture = render_device_load_texture(device, "sprite.png");
    CHECK(texture == 1);
    CHECK(render_device_texture_valid(device, texture));
    CHECK(!render_device_texture_valid(device, 999));
    CHECK(render_device_draw_texture(device, texture,
                                     20, 21, 22, 23, 0.25f, 1.0f, 2.0f));
    CHECK(render_device_draw_texture_region(device, texture,
                                            1, 2, 3, 4, 5, 6, 7, 8,
                                            true, false, 0.5f));

    for (int i = 0; i < 5000; i++) {
        CHECK(render_device_draw_rect(device, (float)i, 0, 1, 1,
                                      255, 255, 255, 255, true));
    }

    const RenderCommandBuffer *commands = render_device_commands(device);
    CHECK(commands->count == 5006);
    CHECK(commands->commands[0].kind == RENDER_COMMAND_CLEAR);
    CHECK(commands->commands[0].data.clear.red == 1);
    CHECK(commands->commands[0].data.clear.alpha == 4);
    CHECK(commands->commands[1].kind == RENDER_COMMAND_RECT);
    CHECK(commands->commands[1].data.rect.x == 10.0f);
    CHECK(commands->commands[1].data.rect.filled);
    CHECK(commands->commands[2].kind == RENDER_COMMAND_LINE);
    CHECK(commands->commands[2].data.line.thickness == 5.0f);
    CHECK(commands->commands[3].kind == RENDER_COMMAND_TEXT);
    CHECK(commands->commands[3].data.text.scale == 1.5f);
    CHECK(commands->commands[3].data.text.text_length == 11);
    const char *text = render_command_text(commands, &commands->commands[3]);
    CHECK(text != NULL);
    CHECK(strcmp(text, "hello world") == 0);
    CHECK(commands->commands[4].kind == RENDER_COMMAND_TEXTURE);
    CHECK(commands->commands[4].data.texture.texture == 1);
    CHECK(commands->commands[5].kind == RENDER_COMMAND_TEXTURE_REGION);
    CHECK(commands->commands[5].data.texture_region.flip_x);
    CHECK(commands->commands[5].data.texture_region.rotation == 0.5f);

    CHECK(render_device_end_frame(device));
    CHECK(render_device_submit_count(device) == 1);
    CHECK(render_device_present(device));

    float measured_width = 0, measured_height = 0;
    CHECK(render_device_measure_text(device, "abcd", 2.0f,
                                     &measured_width, &measured_height));
    CHECK(fabsf(measured_width - 64.0f) < 0.001f);
    CHECK(fabsf(measured_height - 16.0f) < 0.001f);
    int mx = -1, my = -1;
    CHECK(render_device_mouse_pos(device, &mx, &my));
    CHECK(mx == 0 && my == 0);
    CHECK(render_device_set_cursor(device, 4));
    CHECK(!render_device_set_cursor(device, 99));
    CHECK(render_device_gradient_atlas(device) == 2);
    CHECK(!render_device_texture_valid(device, 0));

    CHECK(render_device_begin_frame(device));
    CHECK(render_device_commands(device)->count == 0);
    CHECK(render_device_end_frame(device));
    CHECK(render_device_submit_count(device) == 2);

    render_device_shutdown(device);
    CHECK(!render_device_available(device));
    render_device_destroy(&device);
    CHECK(device == NULL);

    RenderDevice *sdl = render_device_create_sdl();
    CHECK(sdl != NULL);
    render_device_destroy(&sdl);
    CHECK(sdl == NULL);

    return 0;
}
