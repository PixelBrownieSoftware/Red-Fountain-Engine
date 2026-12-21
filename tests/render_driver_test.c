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


typedef struct {
    int calls;
    int width;
    int height;
    uint8_t first[4];
} PresenterCapture;

static void capture_presenter(void *user, const uint8_t *pixels,
                              int width, int height) {
    PresenterCapture *capture = user;
    capture->calls++;
    capture->width = width;
    capture->height = height;
    if (pixels) memcpy(capture->first, pixels, 4);
}

static int check_software(void) {
    RenderDevice *device = render_device_create_software(64, 64);
    CHECK(device != NULL);
    CHECK(strcmp(render_device_driver_name(device), "software") == 0);
    CHECK(render_device_is_software(device));
    CHECK(render_device_available(device));
    PresenterCapture capture = {0};
    render_device_software_set_presenter(device, capture_presenter, &capture);
    render_device_software_set_mouse(device, 17, 23);
    int mx = 0, my = 0;
    CHECK(render_device_mouse_pos(device, &mx, &my));
    CHECK(mx == 17 && my == 23);
    CHECK(render_device_set_cursor(device, 3));

    float measured_w = 0, measured_h = 0;
    CHECK(render_device_measure_text(device, "AB", 2.0f,
                                     &measured_w, &measured_h));
    CHECK(measured_w == 32.0f && measured_h == 16.0f);

    CHECK(render_device_begin_frame(device));
    CHECK(render_device_clear(device, 10, 20, 30, 255));
    CHECK(render_device_draw_rect(device, 2, 2, 4, 4, 200, 100, 50, 255, true));
    CHECK(render_device_draw_rect(device, 10, 10, 5, 5, 7, 8, 9, 255, false));
    CHECK(render_device_draw_line(device, 20, 20, 30, 20, 1, 1, 2, 3, 255));
    CHECK(render_device_draw_text(device, "A", 40, 40, 255, 255, 255, 255, 1.0f));
    CHECK(render_device_draw_rect(device, 0, 50, 2, 2, 255, 0, 0, 128, true));
    uint32_t atlas = render_device_gradient_atlas(device);
    CHECK(atlas == 1);
    int tex_w = 0, tex_h = 0;
    CHECK(render_device_texture_size(device, atlas, &tex_w, &tex_h));
    CHECK(tex_w == 256 && tex_h == 259);
    CHECK(render_device_draw_texture_region(device, atlas,
                                            255, 256, 1, 1,
                                            50, 30, 1, 1,
                                            false, false, 0));
    CHECK(render_device_end_frame(device));
    CHECK(render_device_submit_count(device) == 1);

    uint8_t px[4] = {0};
    CHECK(render_device_software_pixel(device, 0, 0, px));
    CHECK(px[0] == 10 && px[1] == 20 && px[2] == 30 && px[3] == 255);
    CHECK(render_device_software_pixel(device, 2, 2, px));
    CHECK(px[0] == 200 && px[1] == 100 && px[2] == 50 && px[3] == 255);
    CHECK(render_device_software_pixel(device, 5, 5, px));
    CHECK(px[0] == 200 && px[1] == 100);
    CHECK(render_device_software_pixel(device, 6, 6, px));
    CHECK(px[0] == 10 && px[1] == 20 && px[2] == 30);
    CHECK(render_device_software_pixel(device, 10, 10, px));
    CHECK(px[0] == 7 && px[1] == 8 && px[2] == 9);
    CHECK(render_device_software_pixel(device, 12, 12, px));
    CHECK(px[0] == 10 && px[1] == 20 && px[2] == 30);
    CHECK(render_device_software_pixel(device, 25, 20, px));
    CHECK(px[0] == 1 && px[1] == 2 && px[2] == 3);
    CHECK(render_device_software_pixel(device, 41, 42, px));
    CHECK(px[0] == 255 && px[1] == 255 && px[2] == 255);
    CHECK(render_device_software_pixel(device, 40, 40, px));
    CHECK(px[0] == 10 && px[1] == 20 && px[2] == 30);
    CHECK(render_device_software_pixel(device, 0, 50, px));
    CHECK(px[0] == 133 && px[1] == 10 && px[2] == 15 && px[3] == 255);
    CHECK(render_device_software_pixel(device, 50, 30, px));
    CHECK(px[0] == 255 && px[1] == 0 && px[2] == 0 && px[3] == 255);
    CHECK(!render_device_software_pixel(device, -1, 0, px));
    CHECK(!render_device_software_pixel(device, 64, 0, px));

    CHECK(render_device_present(device));
    CHECK(capture.calls == 1 && capture.width == 64 && capture.height == 64);
    CHECK(capture.first[0] == 10 && capture.first[1] == 20 &&
          capture.first[2] == 30 && capture.first[3] == 255);

    /* Clip stack: pushes intersect and pop restores. */
    CHECK(render_device_begin_frame(device));
    CHECK(render_device_clear(device, 0, 0, 0, 255));
    CHECK(render_device_push_clip(device, 10, 10, 10, 10));
    CHECK(render_device_draw_rect(device, 0, 0, 64, 64, 255, 0, 0, 255, true));
    CHECK(render_device_pop_clip(device));
    CHECK(render_device_draw_rect(device, 30, 30, 2, 2, 0, 255, 0, 255, true));
    CHECK(render_device_end_frame(device));
    CHECK(render_device_software_pixel(device, 9, 9, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 10, 10, px));
    CHECK(px[0] == 255 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 19, 19, px));
    CHECK(px[0] == 255 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 20, 20, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 31, 31, px));
    CHECK(px[0] == 0 && px[1] == 255 && px[2] == 0);

    /* Translate + scale transform stack, nested transforms and rotation. */
    CHECK(render_device_begin_frame(device));
    CHECK(render_device_clear(device, 0, 0, 0, 255));
    CHECK(render_device_push_transform(device, 10, 20, 0, 2, 1));
    CHECK(render_device_draw_rect(device, 1, 1, 3, 2, 10, 20, 30, 255, true));
    CHECK(render_device_pop_transform(device));
    CHECK(render_device_push_transform(device, 32, 32, 1.5707963f, 1, 1));
    CHECK(render_device_draw_rect(device, -4, -1, 8, 2, 200, 0, 0, 255, true));
    CHECK(render_device_pop_transform(device));
    CHECK(render_device_end_frame(device));
    CHECK(render_device_software_pixel(device, 12, 21, px));
    CHECK(px[0] == 10 && px[1] == 20 && px[2] == 30);
    CHECK(render_device_software_pixel(device, 17, 22, px));
    CHECK(px[0] == 10 && px[1] == 20 && px[2] == 30);
    CHECK(render_device_software_pixel(device, 18, 21, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 12, 23, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 31, 28, px));
    CHECK(px[0] == 200 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 32, 35, px));
    CHECK(px[0] == 200 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 30, 32, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);

    /* Clip under transform + transformed texture blit. */
    CHECK(render_device_begin_frame(device));
    CHECK(render_device_clear(device, 0, 0, 0, 255));
    CHECK(render_device_push_transform(device, 10, 10, 0, 2, 2));
    CHECK(render_device_push_clip(device, 0, 0, 2, 2));
    CHECK(render_device_draw_rect(device, 0, 0, 10, 10, 0, 0, 255, 255, true));
    CHECK(render_device_pop_clip(device));
    CHECK(render_device_draw_texture_region(device, atlas,
                                            255, 256, 1, 1,
                                            3, 3, 2, 2,
                                            false, false, 0));
    CHECK(render_device_pop_transform(device));
    CHECK(render_device_end_frame(device));
    CHECK(render_device_software_pixel(device, 10, 10, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 255);
    CHECK(render_device_software_pixel(device, 13, 13, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 255);
    CHECK(render_device_software_pixel(device, 14, 14, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 16, 16, px));
    CHECK(px[0] == 255 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 19, 19, px));
    CHECK(px[0] == 255 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 20, 16, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);

    int width = 0, height = 0;
    CHECK(render_device_set_size(device, 32, 16));
    render_device_get_size(device, &width, &height);
    CHECK(width == 32 && height == 16);
    CHECK(render_device_begin_frame(device));
    CHECK(render_device_clear(device, 1, 2, 3, 255));
    CHECK(render_device_draw_texture_region(device, atlas,
                                            255, 256, 1, 1,
                                            31, 15, 1, 1,
                                            false, false, 0));
    CHECK(render_device_end_frame(device));
    CHECK(render_device_software_pixel(device, 31, 15, px));
    CHECK(px[0] == 255 && px[1] == 0 && px[2] == 0);

    render_device_free_texture(device, atlas);
    CHECK(!render_device_texture_valid(device, atlas));
    CHECK(render_device_begin_frame(device));
    CHECK(render_device_draw_texture_region(device, atlas,
                                            0, 0, 1, 1, 0, 0, 1, 1,
                                            false, false, 0));
    CHECK(!render_device_end_frame(device));
    render_device_shutdown(device);
    CHECK(!render_device_available(device));
    render_device_destroy(&device);
    CHECK(device == NULL);
    return 0;
}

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

    CHECK(check_software() == 0);
    return 0;
}
