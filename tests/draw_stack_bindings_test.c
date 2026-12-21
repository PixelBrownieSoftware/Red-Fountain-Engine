#include "lisp.h"
#include "game_context.h"
#include "platform_module.h"
#include "render_driver.h"
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "draw stack bindings test failed at line %d: %s\n", \
                __LINE__, #condition); \
        return 1; \
    } \
} while (0)

extern void renderer_bindings_register(lisp_env *env);

static int apply_draw(lisp_env *env, const char *name, const char *arguments) {
    lisp_value *fn = lisp_env_lookup(env, name);
    CHECK(fn != NULL);
    lisp_value *args = lisp_read(arguments);
    CHECK(args != NULL);
    lisp_value *result = lisp_apply(env, fn, args);
    CHECK(result != NULL);
    CHECK(!lisp_error_occurred());
    lisp_release(&result);
    lisp_release(&args);
    return 0;
}

int main(void) {
    RenderDevice *device = render_device_create_software(64, 64);
    CHECK(device != NULL);

    GameContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    static const PlatformModule renderer_module = { .name = "renderer" };
    ctx.modules[0].backend = device;
    ctx.modules[0].module = &renderer_module;
    ctx.module_count = 1;

    lisp_env *env = lisp_env_create(NULL);
    CHECK(env != NULL);
    lisp_env_set_host_data(env, &ctx);
    renderer_bindings_register(env);

    CHECK(render_device_begin_frame(device));
    CHECK(apply_draw(env, "draw-clear", "(0 0 0 255)") == 0);
    CHECK(apply_draw(env, "draw-push-clip", "(10 10 10 10)") == 0);
    CHECK(apply_draw(env, "draw-rect", "(0 0 64 64 255 0 0 255 1)") == 0);
    CHECK(apply_draw(env, "draw-pop-clip", "()") == 0);
    CHECK(apply_draw(env, "draw-push-transform", "(20 20 0 2 2)") == 0);
    CHECK(apply_draw(env, "draw-rect", "(1 1 2 2 0 255 0 255 1)") == 0);
    CHECK(apply_draw(env, "draw-pop-transform", "()") == 0);
    CHECK(apply_draw(env, "draw-push-transform", "(30 30)") == 0);
    CHECK(apply_draw(env, "draw-rect", "(0 0 2 2 0 0 255 255 1)") == 0);
    CHECK(apply_draw(env, "draw-pop-transform", "()") == 0);
    CHECK(render_device_end_frame(device));

    uint8_t px[4] = {0};
    CHECK(render_device_software_pixel(device, 10, 10, px));
    CHECK(px[0] == 255 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 9, 9, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 22, 22, px));
    CHECK(px[0] == 0 && px[1] == 255 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 25, 25, px));
    CHECK(px[0] == 0 && px[1] == 255 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 26, 26, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);
    CHECK(render_device_software_pixel(device, 30, 30, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 255);
    CHECK(render_device_software_pixel(device, 31, 31, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 255);
    CHECK(render_device_software_pixel(device, 32, 32, px));
    CHECK(px[0] == 0 && px[1] == 0 && px[2] == 0);

    lisp_env_release(&env);
    render_device_destroy(&device);
    CHECK(device == NULL);
    return 0;
}
