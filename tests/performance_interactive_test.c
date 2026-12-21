#define main performance_game_main
#include "../anima/src/main.c"
#undef main
#include <SDL3/SDL.h>
#include "renderer_2d.h"
#include "render_driver.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Interactive profile check failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static int check_list_builtin(lisp_env *env, const char *name, const char *arguments,
                              const double *expected, size_t count) {
    lisp_value *fn = lisp_env_lookup(env, name);
    lisp_value *args = lisp_read(arguments);
    CHECK(fn && fn->type == LISP_BUILTIN && args);
    size_t baseline = lisp_gc_live_objects();
    for (int i = 0; i < 10; i++) {
        lisp_value *result = lisp_apply(env, fn, args);
        CHECK(!lisp_error_occurred());
        lisp_value *item = result;
        for (size_t j = 0; j < count; j++) {
            CHECK(item->type == LISP_CONS && item->data.cons.car->type == LISP_NUMBER);
            CHECK(item->data.cons.car->data.number == expected[j]);
            item = item->data.cons.cdr;
        }
        CHECK(item->type == LISP_NIL);
        lisp_release(&result);
        CHECK(lisp_gc_live_objects() == baseline);
    }
    lisp_release(&args);
    return 0;
}

static int check_utf8_errors(lisp_env *env) {
    const char *names[] = {"string-utf8-length", "string-utf8-take", "string-utf8-drop",
                           "string-utf8-codepoints"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        lisp_value *bad = lisp_string("a\xc0\xaf");
        lisp_value *count = lisp_number(1);
        lisp_value *tail = i == 1 || i == 2 ? lisp_cons(count, lisp_nil()) : lisp_nil();
        lisp_value *args = lisp_cons(bad, tail);
        lisp_release(&bad);
        lisp_release(&count);
        lisp_release(&tail);
        size_t baseline = lisp_gc_live_objects();
        lisp_value *result = lisp_apply(env, lisp_env_lookup(env, names[i]), args);
        CHECK(lisp_error_occurred() && result->type == LISP_NIL);
        lisp_release(&result);
        CHECK(lisp_gc_live_objects() == baseline);
        lisp_release(&args);
    }
    lisp_clear_error();
    const char *invalid[] = {"(\"abc\" -1)", "(\"abc\" 1.5)", "(3 1)"};
    for (size_t op = 1; op <= 2; op++) {
        for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
            lisp_value *args = lisp_read(invalid[i]);
            lisp_value *result = lisp_apply(env, lisp_env_lookup(env, names[op]), args);
            CHECK(lisp_error_occurred() && result->type == LISP_NIL);
            lisp_release(&result);
            lisp_release(&args);
        }
    }
    lisp_clear_error();
    return 0;
}

static lisp_value *replace_hook_with_cycle(lisp_env *env, lisp_value *args) {
    (void)args;
    lisp_env_define(env, "performance-self-replacing-hook", lisp_nil());
    lisp_value *cycle = lisp_cons(lisp_nil(), lisp_nil());
    cycle->data.cons.cdr = lisp_retain(cycle);
    return cycle;
}

static int check_hook_collection(GameContext *game) {
    lisp_value *hook = lisp_builtin(replace_hook_with_cycle, "performance-self-replacing-hook");
    lisp_env_define(game->game_env, "performance-self-replacing-hook", hook);
    lisp_release(&hook);
    lisp_gc_profile before = lisp_gc_profile_current();
    CHECK(game_call_real(game, "performance-self-replacing-hook"));
    lisp_gc_profile profile = lisp_gc_profile_current();
    CHECK(profile.collections - before.collections == 0);
    CHECK(lisp_env_lookup(game->game_env, "performance-self-replacing-hook")->type == LISP_NIL);
    lisp_gc_collect_now();
    profile = lisp_gc_profile_current();
    CHECK(profile.collections - before.collections == 1);
    CHECK(profile.reclaimed - before.reclaimed == 1);
    before = profile;
    CHECK(game_run_update(game, false));
    profile = lisp_gc_profile_current();
    CHECK(profile.collections - before.collections == 0);
    before = profile;
    game_render(game);
    profile = lisp_gc_profile_current();
    CHECK(profile.collections - before.collections == 0);
    return 0;
}

int main(void) {
    CHECK(performance_open() && performance_log.file);
    GameContext *game = game_create("examples/game/ui_controls_gallery.real", NULL, false, false, 1, 0);
    CHECK(game);
    performance_sample("startup");
    CHECK(check_hook_collection(game) == 0);
    game_render(game);

    RenderDevice *renderer = platform_module_backend_by_name(game, "renderer");
    CHECK(renderer);
    float width, height;
    CHECK(render_device_measure_text(renderer, "Hello", 1, &width, &height));
    double measured[] = {width, height};
    int x, y;
    CHECK(render_device_mouse_pos(renderer, &x, &y));
    double mouse[] = {x, y};
    int w, h;
    render_device_get_size(renderer, &w, &h);
    double dimensions[] = {w, h};
    double image_dimensions[] = {123, 192};
    uint8_t rgba[4];
    CHECK(renderer_2d_image_pixel("character-editor/assets/legs.png", 0, 0, rgba));
    double pixel[] = {rgba[0], rgba[1], rgba[2], rgba[3]};
    double codepoints[] = {65, 233, 128512};
    CHECK(check_list_builtin(game->game_env, "measure-text", "(\"Hello\" 1)", measured, 2) == 0);
    CHECK(check_list_builtin(game->game_env, "renderer-mouse-pos", "()", mouse, 2) == 0);
    CHECK(check_list_builtin(game->game_env, "renderer-size", "()", dimensions, 2) == 0);
    CHECK(check_list_builtin(game->game_env, "renderer-image-size",
                             "(\"character-editor/assets/legs.png\")", image_dimensions, 2) == 0);
    CHECK(check_list_builtin(game->game_env, "renderer-image-pixel",
                             "(\"character-editor/assets/legs.png\" 0 0)", pixel, 4) == 0);
    CHECK(check_list_builtin(game->game_env, "string-utf8-codepoints",
                             "(\"Aé😀\")", codepoints, 3) == 0);
    CHECK(check_utf8_errors(game->game_env) == 0);

    bool activity = platform_poll_events(game->platform, &game->input);
    if (activity) game_update(game, true);
    performance_sample("ready");

    SDL_Event event = {0};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = 456;
    event.motion.y = 321;
    CHECK(SDL_PushEvent(&event));
    event = (SDL_Event){0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_A;
    CHECK(SDL_PushEvent(&event));
    event = (SDL_Event){0};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = "private-profile-input";
    CHECK(SDL_PushEvent(&event));

    uint32_t previous = game->input.event_count;
    CHECK(platform_poll_events(game->platform, &game->input));
    performance_input(&game->input, previous);
    CHECK(game_update(game, true));
    game_render(game);
    performance_input_presented();
    CHECK(performance_log.input_to_present_count == 1);
    CHECK(performance_log.events >= 3 && performance_log.mouse_events >= 1);
    CHECK(performance_log.keyboard_events >= 2 && performance_log.renders == 1);
    CHECK(performance_log.render_allocated > 0 && performance_log.update_allocated > 0);
    CHECK(performance_log.render_real_ns <= performance_log.render_ns);
    performance_log.sample_ns = performance_now_ns() - UINT64_C(1000000000);
    performance_maybe_sample();
    CHECK(performance_log.input_to_present_count == 0 && performance_log.renders == 0);
    performance_close();
    game_destroy(game);
    return 0;
}
