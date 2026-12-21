#define _POSIX_C_SOURCE 200809L
#include "renderer_2d.h"
#include "file_times.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef _WIN32
#define stat _stat64
#endif

#ifdef REDEN_HAVE_SDL3
#include <SDL3/SDL.h>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#ifdef REDEN_HAVE_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif
#endif

/*
 * RENDERER_2D.C
 *
 * Minimal pluggable 2D renderer backend.
 *
 * C owns the graphics API (SDL3). REAL owns the camera — it's just math.
 * When REDEN_HAVE_SDL3 is defined, the SDL3 backend is compiled.
 * Otherwise, a stub backend is used so the engine builds headless without SDL3.
 */

/* ============================ EMBEDDED 8x8 BITMAP FONT ============================ */

#define FONT_FIRST_CHAR 32
#define FONT_LAST_CHAR  126
#define FONT_CHAR_COUNT (FONT_LAST_CHAR - FONT_FIRST_CHAR + 1)
#define FONT_W 8
#define FONT_H 8

/* 8x8 bitmap font for printable ASCII (32-126).
 * Each character is 8 bytes, one byte per row, MSB = leftmost pixel. */
#ifdef REDEN_HAVE_SDL3
static const unsigned char font_8x8[FONT_CHAR_COUNT][FONT_H] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // 32 space
    {0x00,0x00,0x30,0x30,0x00,0x30,0x30,0x00}, // 33 !
    {0x00,0x36,0x36,0x00,0x00,0x00,0x00,0x00}, // 34 "
    {0x00,0x00,0x6C,0xFE,0x6C,0xFE,0x6C,0x00}, // 35 #
    {0x00,0x18,0x3C,0xE7,0xC3,0xC3,0xE7,0x00}, // 36 $
    {0x00,0x00,0xC3,0xE7,0xFF,0xE7,0xC3,0x00}, // 37 %
    {0x00,0x00,0x7E,0xC3,0xC3,0x7E,0x00,0x00}, // 38 &
    {0x00,0x00,0x30,0x30,0x00,0x00,0x00,0x00}, // 39 '
    {0x00,0x00,0xC0,0xE0,0x70,0x38,0x1C,0x00}, // 40 (
    {0x00,0x00,0x07,0x1E,0x3C,0x78,0xF0,0x00}, // 41 )
    {0x00,0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00}, // 42 *
    {0x00,0x00,0x18,0x18,0x7E,0x18,0x18,0x00}, // 43 +
    {0x00,0x00,0x00,0x00,0x00,0x30,0x30,0x00}, // 44 ,
    {0x00,0x00,0x18,0x18,0x18,0x18,0x00,0x00}, // 45 -
    {0x00,0x00,0x00,0x00,0x00,0x60,0x60,0x00}, // 46 .
    {0x00,0x00,0x06,0x0C,0x18,0x30,0x60,0x00}, // 47 /
    {0x00,0x00,0x7E,0xC3,0xDB,0xDB,0xC3,0x7E}, // 48 0
    {0x00,0x00,0x18,0x38,0x18,0x18,0x18,0x00}, // 49 1
    {0x00,0x00,0x7E,0xC3,0x06,0x3C,0xC0,0x7E}, // 50 2
    {0x00,0x00,0x7E,0xC3,0x06,0x0E,0xC3,0x7E}, // 51 3
    {0x00,0x00,0x0E,0x1E,0x3E,0x6E,0xFE,0x06}, // 52 4
    {0x00,0x00,0xFE,0xC0,0xF8,0x06,0xC3,0x7E}, // 53 5
    {0x00,0x00,0x3C,0x60,0xF0,0xDB,0xC3,0x7E}, // 54 6
    {0x00,0x00,0xFE,0x06,0x0C,0x18,0x30,0x00}, // 55 7
    {0x00,0x00,0x7E,0xC3,0xFE,0xC3,0xC3,0x7E}, // 56 8
    {0x00,0x00,0x7E,0xC3,0xF7,0x03,0xC3,0x7E}, // 57 9
    {0x00,0x00,0x00,0x00,0x66,0x66,0x00,0x00}, // 58 :
    {0x00,0x00,0x00,0x00,0x66,0x66,0x00,0x00}, // 59 ;
    {0x00,0x00,0x18,0x3C,0x66,0xC3,0x00,0x00}, // 60 <
    {0x00,0x00,0x3C,0x3C,0x3C,0x3C,0x00,0x00}, // 61 =
    {0x00,0x00,0x00,0x00,0xC3,0x66,0x3C,0x18}, // 62 >
    {0x00,0x00,0x7E,0xC3,0x06,0x0C,0x18,0x00}, // 63 ?
    {0x00,0x00,0x7E,0xC3,0xDB,0xDB,0xFB,0x7E}, // 64 @
    {0x00,0x00,0x7E,0xC3,0xC3,0xFF,0xC3,0x00}, // 65 A
    {0x00,0x00,0xFE,0xC3,0xFE,0xC3,0xFE,0x00}, // 66 B
    {0x00,0x00,0x3C,0x66,0xC0,0x66,0x3C,0x00}, // 67 C
    {0x00,0x00,0xFC,0x66,0xC3,0x66,0xFC,0x00}, // 68 D
    {0x00,0x00,0xFE,0xC0,0xFC,0xC0,0xFE,0x00}, // 69 E
    {0x00,0x00,0xFE,0xC0,0xFC,0xC0,0xC0,0x00}, // 70 F
    {0x00,0x00,0x3C,0x66,0xC0,0xD6,0x66,0x3C}, // 71 G
    {0x00,0x00,0xC3,0xC3,0xFE,0xC3,0xC3,0x00}, // 72 H
    {0x00,0x00,0x7E,0x18,0x18,0x18,0x7E,0x00}, // 73 I
    {0x00,0x00,0x1C,0x30,0x60,0x60,0xFF,0x00}, // 74 J
    {0x00,0x00,0xC3,0xE7,0xFF,0xDB,0xC3,0x00}, // 75 K
    {0x00,0x00,0xC0,0xC0,0xC0,0xC0,0xFE,0x00}, // 76 L
    {0x00,0x00,0xC3,0xDB,0xFF,0xFF,0xC3,0x00}, // 77 M
    {0x00,0x00,0xC3,0xE7,0xFF,0xC3,0xC3,0x00}, // 78 N
    {0x00,0x00,0x7E,0xC3,0xC3,0xC3,0x7E,0x00}, // 79 O
    {0x00,0x00,0xFE,0xC3,0xFE,0xC0,0xC0,0x00}, // 80 P
    {0x00,0x00,0x7E,0xC3,0xC3,0xDB,0x66,0x7E}, // 81 Q
    {0x00,0x00,0xFE,0xC3,0xFE,0xDB,0xC3,0x00}, // 82 R
    {0x00,0x00,0x7E,0xC0,0x7C,0x03,0xC3,0x7E}, // 83 S
    {0x00,0x00,0xFE,0x18,0x18,0x18,0x18,0x00}, // 84 T
    {0x00,0x00,0xC3,0xC3,0xC3,0xC3,0x7E,0x00}, // 85 U
    {0x00,0x00,0xC3,0xC3,0xC3,0x66,0x3C,0x00}, // 86 V
    {0x00,0x00,0xC3,0xC3,0xDB,0xDB,0x7E,0x00}, // 87 W
    {0x00,0x00,0xC3,0x66,0x3C,0x66,0xC3,0x00}, // 88 X
    {0x00,0x00,0xC3,0x66,0x3C,0x18,0x18,0x00}, // 89 Y
    {0x00,0x00,0xFE,0x86,0x0C,0x30,0xFE,0x00}, // 90 Z
    {0x00,0x00,0x7E,0x66,0x66,0x66,0x7E,0x00}, // 91 [
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // 92 backslash
    {0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}, // 93 ]
    {0x00,0x00,0x18,0x0C,0x18,0x30,0x18,0x00}, // 94 ^
    {0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00}, // 95 _
    {0x00,0x00,0x00,0x00,0x06,0x0C,0x00,0x00}, // 96 `
    {0x00,0x00,0x7C,0xC6,0xFE,0x06,0xFE,0x00}, // 97 a
    {0x00,0x00,0xC0,0xC0,0xFC,0xC6,0xFC,0x00}, // 98 b
    {0x00,0x00,0x00,0x00,0x7C,0xC6,0xC6,0x00}, // 99 c
    {0x00,0x00,0x06,0x06,0xFE,0xC6,0xFE,0x00}, // 100 d
    {0x00,0x00,0x00,0x00,0x7C,0xC0,0x7C,0x00}, // 101 e
    {0x00,0x00,0x1C,0x30,0xFC,0x30,0x30,0x00}, // 102 f
    {0x00,0x00,0x06,0x06,0xFE,0x06,0xFE,0x00}, // 103 g
    {0x00,0x00,0xC0,0xC0,0xFE,0xC6,0xFE,0x00}, // 104 h
    {0x00,0x00,0x18,0x00,0x38,0x18,0x18,0x00}, // 105 i
    {0x00,0x00,0x30,0x00,0x30,0x30,0xFC,0x00}, // 106 j
    {0x00,0x00,0xC0,0xC0,0xD6,0xFE,0xC6,0x00}, // 107 k
    {0x00,0x00,0x18,0x18,0x18,0x18,0x18,0x00}, // 108 l
    {0x00,0x00,0x00,0x00,0xFE,0xC6,0xFE,0x00}, // 109 m
    {0x00,0x00,0x00,0x00,0xFE,0xC6,0xFE,0x00}, // 110 n
    {0x00,0x00,0x00,0x00,0x7C,0xC6,0x7C,0x00}, // 111 o
    {0x00,0x00,0x00,0x00,0xFE,0xC6,0xFE,0x00}, // 112 p
    {0x00,0x00,0x00,0x00,0x7C,0xC6,0x7C,0x00}, // 113 q
    {0x00,0x00,0x00,0x00,0xFE,0xC0,0xC0,0x00}, // 114 r
    {0x00,0x00,0x7C,0xC0,0x7C,0x06,0xC6,0x7C}, // 115 s
    {0x00,0x00,0x18,0x30,0xFC,0x30,0x30,0x00}, // 116 t
    {0x00,0x00,0x00,0x00,0xC6,0xC6,0xFE,0x00}, // 117 u
    {0x00,0x00,0x00,0x00,0xC6,0xC6,0x3C,0x00}, // 118 v
    {0x00,0x00,0x00,0x00,0xC6,0xD6,0x7C,0x00}, // 119 w
    {0x00,0x00,0x00,0x00,0xC6,0x6C,0x38,0x00}, // 120 x
    {0x00,0x00,0x00,0x00,0xC6,0x66,0xFC,0x00}, // 121 y
    {0x00,0x00,0xFE,0x86,0x0C,0x18,0xFE,0x00}, // 122 z
    {0x00,0x00,0x38,0x6C,0x66,0x66,0x38,0x00}, // 123 {
    {0x00,0x00,0x18,0x18,0x18,0x18,0x18,0x00}, // 124 |
    {0x00,0x00,0x1C,0x36,0x66,0x66,0x1C,0x00}, // 125 }
    {0x00,0x00,0x38,0x6C,0x0C,0x18,0x30,0x00}, // 126 ~
};
#endif


#define RENDERER2D_MAX_TEXTURES 256
#define RENDERER2D_TEXT_CACHE_SIZE 128

#ifdef REDEN_HAVE_SDL3
typedef struct {
    char *text;
    SDL_Texture *texture;
    int width;
    int height;
    uint64_t last_used;
} RendererTextCacheEntry;
#endif

struct Renderer2D {
    bool available;
    int width;
    int height;
    char title[256];
#ifdef REDEN_HAVE_SDL3
    SDL_Window *window;
    bool owns_window;
    SDL_Renderer *renderer;
    SDL_Texture *textures[RENDERER2D_MAX_TEXTURES];
    uint32_t texture_count;
    Renderer2DTexture font_texture;
    SDL_Cursor *cursors[RENDERER2D_CURSOR_COUNT];
    int active_cursor;
#ifdef REDEN_HAVE_TTF
    TTF_Font *font;
    RendererTextCacheEntry text_cache[RENDERER2D_TEXT_CACHE_SIZE];
    uint64_t text_cache_clock;
#endif
#endif
};

/* ============================ STUB BACKEND ============================ */

#ifndef REDEN_HAVE_SDL3

static Renderer2D *stub_create(void) {
    Renderer2D *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->available = false;
    return r;
}

static void stub_destroy(Renderer2D **r) {
    if (r && *r) { free(*r); *r = NULL; }
}

static bool stub_init(Renderer2D *r, int width, int height, const char *title) {
    (void)r; (void)width; (void)height; (void)title;
    return false;
}

static void stub_shutdown(Renderer2D *r) { (void)r; }

static bool stub_begin_frame(Renderer2D *r) { (void)r; return false; }
static bool stub_end_frame(Renderer2D *r) { (void)r; return false; }
static bool stub_present(Renderer2D *r) { (void)r; return false; }
static bool stub_clear(Renderer2D *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    (void)r; (void)red; (void)green; (void)blue; (void)alpha;
    return false;
}

static Renderer2DTexture stub_load_texture(Renderer2D *r, const char *path) {
    (void)r; (void)path;
    return RENDERER2D_TEXTURE_INVALID;
}

static void stub_free_texture(Renderer2D *r, Renderer2DTexture texture) {
    (void)r; (void)texture;
}

static bool stub_texture_valid(Renderer2D *r, Renderer2DTexture texture) {
    (void)r; (void)texture;
    return false;
}

static bool stub_texture_size(Renderer2D *r, Renderer2DTexture texture,
                              int *width, int *height) {
    (void)r; (void)texture; (void)width; (void)height;
    return false;
}

static bool stub_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                              float x, float y, float w, float h,
                              float rotation, float scale_x, float scale_y) {
    (void)r; (void)texture; (void)x; (void)y; (void)w; (void)h;
    (void)rotation; (void)scale_x; (void)scale_y;
    return false;
}

static bool stub_draw_rect(Renderer2D *r, float x, float y, float w, float h,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           bool filled) {
    (void)r; (void)x; (void)y; (void)w; (void)h;
    (void)red; (void)green; (void)blue; (void)alpha; (void)filled;
    return false;
}

static bool stub_draw_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                           float thickness,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    (void)r; (void)x1; (void)y1; (void)x2; (void)y2;
    (void)thickness; (void)red; (void)green; (void)blue; (void)alpha;
    return false;
}

static bool stub_available(void) { return false; }

static void stub_size(Renderer2D *r, int *width, int *height) {
    if (width) *width = 0;
    if (height) *height = 0;
    (void)r;
}

static bool stub_set_size(Renderer2D *r, int width, int height) {
    (void)r; (void)width; (void)height;
    return false;
}

static Renderer2DTexture stub_font_texture(Renderer2D *r) {
    (void)r;
    return RENDERER2D_TEXTURE_INVALID;
}

static bool stub_draw_text(Renderer2D *r, Renderer2DTexture font,
                           const char *text,
                           float x, float y,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           float scale) {
    (void)r; (void)font; (void)text; (void)x; (void)y;
    (void)red; (void)green; (void)blue; (void)alpha; (void)scale;
    return false;
}

static bool stub_measure_text(Renderer2D *r, const char *text, float scale,
                              float *width, float *height) {
    (void)r; (void)text; (void)scale;
    if (width) *width = 0;
    if (height) *height = 0;
    return false;
}

static bool stub_mouse_pos(Renderer2D *r, int *mx, int *my) {
    (void)r;
    if (mx) *mx = 0;
    if (my) *my = 0;
    return false;
}

static bool stub_set_cursor(Renderer2D *r, Renderer2DCursor cursor) {
    (void)r; (void)cursor;
    return false;
}

/* ============================ SDL3 BACKEND ============================ */

static Renderer2DTexture stub_gradient_atlas(Renderer2D *r) {
    (void)r;
    return RENDERER2D_TEXTURE_INVALID;
}

#else /* REDEN_HAVE_SDL3 */

static const double renderer_pi = 3.14159265358979323846;

static struct {
    char *path;
    stbi_uc *pixels;
    int width;
    int height;
    struct stat file_version;
} image_pixel_cache;

static bool same_image_version(const struct stat *a, const struct stat *b) {
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino &&
           a->st_size == b->st_size &&
           REAL_STAT_MTIME(a).tv_sec == REAL_STAT_MTIME(b).tv_sec &&
           REAL_STAT_MTIME(a).tv_nsec == REAL_STAT_MTIME(b).tv_nsec &&
           REAL_STAT_CTIME(a).tv_sec == REAL_STAT_CTIME(b).tv_sec &&
           REAL_STAT_CTIME(a).tv_nsec == REAL_STAT_CTIME(b).tv_nsec;
}

static void clear_image_pixel_cache(void) {
    free(image_pixel_cache.path);
    stbi_image_free(image_pixel_cache.pixels);
    memset(&image_pixel_cache, 0, sizeof(image_pixel_cache));
}

static Renderer2D *sdl_create(void) {
    Renderer2D *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->available = false;
    r->window = NULL;
    r->renderer = NULL;
    r->texture_count = 0;
    r->active_cursor = -1;
    for (uint32_t i = 0; i < RENDERER2D_MAX_TEXTURES; i++)
        r->textures[i] = NULL;
    return r;
}

static void sdl_shutdown(Renderer2D *r);

static void sdl_destroy(Renderer2D **r) {
    if (!r || !*r) return;
    Renderer2D *self = *r;
    sdl_shutdown(self);
    free(self);
    *r = NULL;
}

/* Load a PNG and set it as the window icon. The file is decoded here (the
 * "metal" image decode); the icon choice stays data in engine.real. */
static void sdl_set_window_icon(SDL_Window *window) {
    if (!window) return;
    const char *candidates[] = {
        "redenfountaininteractivelogo.png",
        "assets/redenfountaininteractivelogo.png",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        int w = 0, h = 0, channels = 0;
        stbi_uc *pixels = stbi_load(candidates[i], &w, &h, &channels, 4);
        if (!pixels) continue;
        SDL_Surface *surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        if (!surface) {
            stbi_image_free(pixels);
            continue;
        }
        memcpy(surface->pixels, pixels, (size_t)w * (size_t)h * 4);
        stbi_image_free(pixels);
        SDL_SetWindowIcon(window, surface);
        SDL_DestroySurface(surface);
        return;
    }
}

static bool sdl_init(Renderer2D *r, int width, int height, const char *title) {
    if (!r) return false;
    if (r->available) return true;

    bool created_window = false;
    if (!r->window) {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            fprintf(stderr, "[RENDERER] SDL_Init failed: %s\n", SDL_GetError());
            return false;
        }
        r->window = SDL_CreateWindow(title, width, height, SDL_WINDOW_RESIZABLE);
        if (!r->window) {
            fprintf(stderr, "[RENDERER] SDL_CreateWindow failed: %s\n", SDL_GetError());
            SDL_Quit();
            return false;
        }
        r->owns_window = true;
        created_window = true;
        sdl_set_window_icon(r->window);
    }

    r->renderer = SDL_CreateRenderer(r->window, NULL);
    if (!r->renderer) {
        fprintf(stderr, "[RENDERER] SDL_CreateRenderer failed: %s\n", SDL_GetError());
        if (created_window) {
            SDL_DestroyWindow(r->window);
            r->window = NULL;
            r->owns_window = false;
            SDL_Quit();
        }
        return false;
    }

#ifdef __EMSCRIPTEN__
    if (!SDL_SetRenderLogicalPresentation(r->renderer, width, height,
                                           SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        fprintf(stderr, "[RENDERER] Could not set logical size: %s\n", SDL_GetError());
        SDL_DestroyRenderer(r->renderer);
        r->renderer = NULL;
        if (created_window) {
            SDL_DestroyWindow(r->window);
            r->window = NULL;
            r->owns_window = false;
            SDL_Quit();
        }
        return false;
    }
#endif
    SDL_SetRenderDrawBlendMode(r->renderer, SDL_BLENDMODE_BLEND);

#ifdef REDEN_HAVE_TTF
    if (TTF_Init()) {
        const char *selected_font = getenv("REDEN_GAME_FONT");
        if (selected_font && *selected_font) {
            r->font = TTF_OpenFont(selected_font, 24);
            if (!r->font) {
                fprintf(stderr, "[RENDERER] Cannot open REDEN_GAME_FONT '%s': %s; using a fallback font\n",
                        selected_font, SDL_GetError());
            }
        }
        const char *fonts[] = {
            "fonts/DejaVuSans.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        };
        for (size_t i = 0; !r->font && i < sizeof(fonts) / sizeof(fonts[0]); i++) {
            r->font = TTF_OpenFont(fonts[i], 24);
            if (r->font) break;
        }
        if (r->font)
            printf("[RENDERER] TrueType text enabled\n");
        else
            fprintf(stderr, "[RENDERER] No font found; text will not render\n");
    }
#endif

    r->width = width;
    r->height = height;
    strncpy(r->title, title, sizeof(r->title) - 1);
    r->title[sizeof(r->title) - 1] = '\0';
    r->available = true;

    printf("[RENDERER] SDL3 2D backend initialized: %dx%d %s\n", width, height, title);
    return true;
}

static void sdl_shutdown(Renderer2D *r) {
    if (!r) return;
    clear_image_pixel_cache();
#ifdef REDEN_HAVE_TTF
    for (size_t i = 0; i < RENDERER2D_TEXT_CACHE_SIZE; i++) {
        if (r->text_cache[i].texture) {
            SDL_DestroyTexture(r->text_cache[i].texture);
            r->text_cache[i].texture = NULL;
        }
        free(r->text_cache[i].text);
        r->text_cache[i].text = NULL;
    }
    if (r->font) {
        TTF_CloseFont(r->font);
        r->font = NULL;
    }
    TTF_Quit();
#endif
    for (uint32_t i = 0; i < r->texture_count; i++) {
        if (r->textures[i]) {
            SDL_DestroyTexture(r->textures[i]);
            r->textures[i] = NULL;
        }
    }
    r->texture_count = 0;
    r->font_texture = RENDERER2D_TEXTURE_INVALID;
    for (int i = 0; i < RENDERER2D_CURSOR_COUNT; i++) {
        if (r->cursors[i]) {
            SDL_DestroyCursor(r->cursors[i]);
            r->cursors[i] = NULL;
        }
    }
    r->active_cursor = -1;
    if (r->renderer) {
        SDL_DestroyRenderer(r->renderer);
        r->renderer = NULL;
    }
    if (r->owns_window && r->window) {
        SDL_DestroyWindow(r->window);
        r->window = NULL;
        r->owns_window = false;
        SDL_Quit();
    }
    if (r->available) r->available = false;
}

static bool sdl_begin_frame(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    return SDL_RenderClear(r->renderer);
}

static bool sdl_end_frame(Renderer2D *r) {
    (void)r;
    return true;
}

static bool sdl_present(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return false;
    return SDL_RenderPresent(r->renderer);
}

static bool sdl_clear(Renderer2D *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    if (!r || !r->available || !r->renderer) return false;
    return SDL_SetRenderDrawColor(r->renderer, red, green, blue, alpha) &&
           SDL_RenderClear(r->renderer);
}

static Renderer2DTexture sdl_load_palette_texture(Renderer2D *r, const char *path,
                                                  const Renderer2DColorSwap *swaps,
                                                  unsigned int count) {
    if (!r || !r->available || !r->renderer || !path)
        return RENDERER2D_TEXTURE_INVALID;

    int width, height, channels;
    stbi_uc *pixels = stbi_load(path, &width, &height, &channels, 4);
    if (!pixels) {
        fprintf(stderr, "[RENDERER] stbi_load failed for %s: %s\n", path, stbi_failure_reason());
        return RENDERER2D_TEXTURE_INVALID;
    }

    for (size_t i = 0; i < (size_t)width * (size_t)height; i++) {
        stbi_uc *pixel = pixels + i * 4;
        if (!pixel[3]) continue;
        for (unsigned int j = 0; j < count; j++) {
            if (pixel[0] == swaps[j].from[0] && pixel[1] == swaps[j].from[1] &&
                pixel[2] == swaps[j].from[2]) {
                memcpy(pixel, swaps[j].to, 3);
                break;
            }
        }
    }

    SDL_Texture *texture = SDL_CreateTexture(r->renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, width, height);
    if (!texture) {
        fprintf(stderr, "[RENDERER] SDL_CreateTexture failed for %s: %s\n", path, SDL_GetError());
        stbi_image_free(pixels);
        return RENDERER2D_TEXTURE_INVALID;
    }

    if (!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) ||
        !SDL_UpdateTexture(texture, NULL, pixels, width * 4)) {
        fprintf(stderr, "[RENDERER] Could not upload texture %s: %s\n", path, SDL_GetError());
        stbi_image_free(pixels);
        SDL_DestroyTexture(texture);
        return RENDERER2D_TEXTURE_INVALID;
    }
    stbi_image_free(pixels);

    uint32_t slot = 0;
    while (slot < r->texture_count && r->textures[slot]) slot++;
    if (slot >= RENDERER2D_MAX_TEXTURES) {
        fprintf(stderr, "[RENDERER] Texture table full (%u max)\n", RENDERER2D_MAX_TEXTURES);
        SDL_DestroyTexture(texture);
        return RENDERER2D_TEXTURE_INVALID;
    }

    r->textures[slot] = texture;
    if (slot == r->texture_count) r->texture_count++;
    return slot + 1;
}

static Renderer2DTexture sdl_gradient_atlas(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return RENDERER2D_TEXTURE_INVALID;
    const int width = 256, height = 259;
    uint8_t *pixels = calloc((size_t)width * (size_t)height, 4);
    if (!pixels) return RENDERER2D_TEXTURE_INVALID;
    for (int x = 0; x < 256; x++) {
        uint8_t *p = pixels + (size_t)x * 4;
        p[0] = p[1] = p[2] = 255;
        p[3] = (uint8_t)(255 - x);
    }
    for (int y = 1; y < 256; y++) {
        uint8_t *p = pixels + ((size_t)y * width + 255) * 4;
        p[0] = p[1] = p[2] = 0;
        p[3] = (uint8_t)y;
    }
    pixels[255 * 4 + 3] = 0;
    for (int y = 1; y < 256; y++) {
        double h = (double)(y - 1) * 6.0 / 254.0;
        int sector = (int)h;
        double f = h - sector;
        double af = 1.0 - f;
        uint8_t *p = pixels + ((size_t)y * width + 254) * 4;
        double r = 0, g = 0, b = 0;
        switch (sector) {
            case 0: r = 1; g = f; b = 0; break;
            case 1: r = af; g = 1; b = 0; break;
            case 2: r = 0; g = 1; b = f; break;
            case 3: r = 0; g = af; b = 1; break;
            case 4: r = f; g = 0; b = 1; break;
            default: r = 1; g = 0; b = af; break;
        }
        p[0] = (uint8_t)(r * 255.0 + 0.5);
        p[1] = (uint8_t)(g * 255.0 + 0.5);
        p[2] = (uint8_t)(b * 255.0 + 0.5);
        p[3] = 255;
    }
    for (int row = 0; row < 3; row++) {
        for (int x = 0; x < 256; x++) {
            uint8_t *p = pixels + ((size_t)(256 + row) * width + x) * 4;
            p[0] = row == 0 ? (uint8_t)x : 0;
            p[1] = row == 1 ? (uint8_t)x : 0;
            p[2] = row == 2 ? (uint8_t)x : 0;
            p[3] = 255;
        }
    }
    SDL_Texture *texture = SDL_CreateTexture(r->renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, width, height);
    if (!texture) {
        free(pixels);
        return RENDERER2D_TEXTURE_INVALID;
    }
    if (!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) ||
        !SDL_UpdateTexture(texture, NULL, pixels, width * 4)) {
        SDL_DestroyTexture(texture);
        free(pixels);
        return RENDERER2D_TEXTURE_INVALID;
    }
    free(pixels);
    uint32_t slot = 0;
    while (slot < r->texture_count && r->textures[slot]) slot++;
    if (slot >= RENDERER2D_MAX_TEXTURES) {
        SDL_DestroyTexture(texture);
        return RENDERER2D_TEXTURE_INVALID;
    }
    r->textures[slot] = texture;
    if (slot == r->texture_count) r->texture_count++;
    return slot + 1;
}

static void sdl_free_texture(Renderer2D *r, Renderer2DTexture texture) {
    if (!r || texture == RENDERER2D_TEXTURE_INVALID || texture > r->texture_count) return;
    uint32_t idx = texture - 1;
    if (r->textures[idx]) {
        SDL_DestroyTexture(r->textures[idx]);
        r->textures[idx] = NULL;
        if (r->font_texture == texture) r->font_texture = RENDERER2D_TEXTURE_INVALID;
    }
}

static bool sdl_texture_valid(Renderer2D *r, Renderer2DTexture texture) {
    if (!r || texture == RENDERER2D_TEXTURE_INVALID ||
        texture > r->texture_count)
        return false;
    return r->textures[texture - 1] != NULL;
}

static bool sdl_texture_size(Renderer2D *r, Renderer2DTexture texture,
                             int *width, int *height) {
    if (!r || texture == RENDERER2D_TEXTURE_INVALID ||
        texture > r->texture_count || !r->textures[texture - 1])
        return false;
    float w = 0, h = 0;
    if (!SDL_GetTextureSize(r->textures[texture - 1], &w, &h)) return false;
    if (width) *width = (int)w;
    if (height) *height = (int)h;
    return true;
}

static bool sdl_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                             float x, float y, float w, float h,
                             float rotation, float scale_x, float scale_y) {
    if (!r || !r->available || !r->renderer) return false;
    if (texture == RENDERER2D_TEXTURE_INVALID || texture > r->texture_count) return false;

    SDL_Texture *sdl_tex = r->textures[texture - 1];
    if (!sdl_tex) return false;

    /* Screen-space coordinates: no camera transform here. */
    float draw_w = w * scale_x;
    float draw_h = h * scale_y;
    SDL_FRect dst = {x - draw_w / 2.0f, y - draw_h / 2.0f, draw_w, draw_h};

    SDL_SetTextureColorMod(sdl_tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(sdl_tex, 255);

    SDL_FPoint center = {draw_w / 2.0f, draw_h / 2.0f};
    float degrees = rotation * 180.0f / (float)renderer_pi;

    return SDL_RenderTextureRotated(r->renderer, sdl_tex, NULL, &dst,
                                    degrees, &center, SDL_FLIP_NONE);
}

static bool sdl_draw_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                     float sx, float sy, float sw, float sh,
                                     float x, float y, float w, float h,
                                     bool flip_x, bool flip_y, float rotation) {
    if (!r || !r->available || !r->renderer || texture == 0 ||
        texture > r->texture_count || !r->textures[texture - 1] ||
        sx < 0 || sy < 0 || sw <= 0 || sh <= 0 || w <= 0 || h <= 0 ||
        !isfinite(rotation))
        return false;
    SDL_Texture *tex = r->textures[texture - 1];
    float tw, th;
    if (!SDL_GetTextureSize(tex, &tw, &th) || sx + sw > tw || sy + sh > th)
        return false;
    SDL_FRect src = {sx, sy, sw, sh};
    SDL_FRect dst = {x, y, w, h};
    if (!SDL_SetTextureColorMod(tex, 255, 255, 255) ||
        !SDL_SetTextureAlphaMod(tex, 255) ||
        !SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST))
        return false;
    if (!flip_x && !flip_y && rotation == 0)
        return SDL_RenderTexture(r->renderer, tex, &src, &dst);
    SDL_FlipMode flip = (SDL_FlipMode)((flip_x ? SDL_FLIP_HORIZONTAL : 0) |
                                       (flip_y ? SDL_FLIP_VERTICAL : 0));
    double degrees = (double)rotation * 180.0 / renderer_pi;
    return SDL_RenderTextureRotated(r->renderer, tex, &src, &dst, degrees, NULL, flip);
}

static bool sdl_draw_rect(Renderer2D *r, float x, float y, float w, float h,
                          uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                          bool filled) {
    if (!r || !r->available || !r->renderer) return false;

    SDL_FRect dst = {x, y, w, h};

    SDL_SetRenderDrawColor(r->renderer, red, green, blue, alpha);
    if (filled) {
        return SDL_RenderFillRect(r->renderer, &dst);
    } else {
        return SDL_RenderRect(r->renderer, &dst);
    }
}

static bool sdl_draw_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                          float thickness,
                          uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    if (!r || !r->available || !r->renderer ||
        !isfinite(x1) || !isfinite(y1) || !isfinite(x2) || !isfinite(y2) ||
        !isfinite(thickness) || thickness <= 0.0f) {
        return false;
    }

    SDL_SetRenderDrawColor(r->renderer, red, green, blue, alpha);
    float dx = x2 - x1;
    float dy = y2 - y1;
    float length = sqrtf(dx * dx + dy * dy);
    int lines = (int)ceilf(thickness);
    if (lines < 1) lines = 1;

    if (length <= 0.0001f) {
        SDL_FRect dst = {
            x1 - thickness * 0.5f, y1 - thickness * 0.5f,
            thickness, thickness
        };
        return SDL_RenderFillRect(r->renderer, &dst);
    }

    float nx = -dy / length;
    float ny = dx / length;
    float start = -((float)(lines - 1)) * 0.5f;
    bool ok = true;
    for (int i = 0; i < lines; i++) {
        float offset = start + (float)i;
        if (!SDL_RenderLine(r->renderer,
                            x1 + nx * offset, y1 + ny * offset,
                            x2 + nx * offset, y2 + ny * offset)) {
            ok = false;
        }
    }
    return ok;
}

static bool sdl_available(void) { return true; }

static void sdl_size(Renderer2D *r, int *width, int *height) {
    if (!r) { if (width) *width = 0; if (height) *height = 0; return; }
#ifndef __EMSCRIPTEN__
    if (r->window) {
        SDL_GetWindowSize(r->window, &r->width, &r->height);
    }
#endif
    if (width) *width = r->width;
    if (height) *height = r->height;
}

static bool sdl_set_size(Renderer2D *r, int width, int height) {
    if (!r || !r->available || !r->window || width <= 0 || height <= 0)
        return false;
#ifdef __EMSCRIPTEN__
    if (!SDL_SetRenderLogicalPresentation(r->renderer, width, height,
                                           SDL_LOGICAL_PRESENTATION_LETTERBOX))
        return false;
    r->width = width;
    r->height = height;
#else
    if (!SDL_SetWindowSize(r->window, width, height)) return false;
    SDL_GetWindowSize(r->window, &r->width, &r->height);
#endif
    return true;
}

static Renderer2DTexture sdl_font_texture(Renderer2D *r) {
    if (!r || !r->available || !r->renderer) return RENDERER2D_TEXTURE_INVALID;
#ifdef REDEN_HAVE_TTF
    /* TrueType path ignores the bitmap font handle. */
    if (r->font) return 1;
#endif
    if (r->font_texture != RENDERER2D_TEXTURE_INVALID) return r->font_texture;

    int tex_w = FONT_W * FONT_CHAR_COUNT;
    int tex_h = FONT_H;
    Uint32 *pixels = malloc(tex_w * tex_h * sizeof(Uint32));
    if (!pixels) return RENDERER2D_TEXTURE_INVALID;
    memset(pixels, 0, tex_w * tex_h * sizeof(Uint32));

    for (int c = 0; c < FONT_CHAR_COUNT; c++) {
        for (int row = 0; row < FONT_H; row++) {
            unsigned char bits = font_8x8[c][row];
            for (int col = 0; col < FONT_W; col++) {
                if (bits & (0x80 >> col)) {
                    int px = c * FONT_W + col;
                    int py = row;
                    pixels[py * tex_w + px] = 0xFFFFFFFF;
                }
            }
        }
    }

    SDL_Texture *texture = SDL_CreateTexture(r->renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, tex_w, tex_h);
    if (!texture) {
        free(pixels);
        return RENDERER2D_TEXTURE_INVALID;
    }
    if (!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) ||
        !SDL_UpdateTexture(texture, NULL, pixels, tex_w * sizeof(Uint32))) {
        fprintf(stderr, "[RENDERER] Could not upload bitmap font: %s\n", SDL_GetError());
        free(pixels);
        SDL_DestroyTexture(texture);
        return RENDERER2D_TEXTURE_INVALID;
    }
    free(pixels);

    uint32_t slot = 0;
    while (slot < r->texture_count && r->textures[slot]) slot++;
    if (slot >= RENDERER2D_MAX_TEXTURES) {
        fprintf(stderr, "[RENDERER] Texture table full (%u max)\n", RENDERER2D_MAX_TEXTURES);
        SDL_DestroyTexture(texture);
        return RENDERER2D_TEXTURE_INVALID;
    }

    r->textures[slot] = texture;
    if (slot == r->texture_count) r->texture_count++;
    r->font_texture = slot + 1;
    return r->font_texture;
}

#ifdef REDEN_HAVE_TTF
static RendererTextCacheEntry *sdl_text_cache_get(Renderer2D *r, const char *text) {
    RendererTextCacheEntry *slot = NULL;
    for (size_t i = 0; i < RENDERER2D_TEXT_CACHE_SIZE; i++) {
        RendererTextCacheEntry *entry = &r->text_cache[i];
        if (entry->text && strcmp(entry->text, text) == 0) {
            entry->last_used = ++r->text_cache_clock;
            return entry;
        }
        if (!slot || !entry->text || entry->last_used < slot->last_used)
            slot = entry;
    }

    SDL_Color white = {255, 255, 255, 255};
    SDL_Surface *surface = TTF_RenderText_Blended(r->font, text, strlen(text), white);
    if (!surface) return NULL;
    SDL_Texture *texture = SDL_CreateTextureFromSurface(r->renderer, surface);
    int width = surface->w, height = surface->h;
    SDL_DestroySurface(surface);
    if (!texture) return NULL;

    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (!copy) {
        SDL_DestroyTexture(texture);
        return NULL;
    }
    memcpy(copy, text, length);

    if (slot->texture) SDL_DestroyTexture(slot->texture);
    free(slot->text);
    slot->text = copy;
    slot->texture = texture;
    slot->width = width;
    slot->height = height;
    slot->last_used = ++r->text_cache_clock;
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    return slot;
}
#endif

static bool sdl_draw_text(Renderer2D *r, Renderer2DTexture font,
                          const char *text,
                          float x, float y,
                          uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                          float scale) {
    if (!r || !r->available || !r->renderer || !text) return false;

#ifdef REDEN_HAVE_TTF
    if (r->font && *text) {
        RendererTextCacheEntry *entry = sdl_text_cache_get(r, text);
        if (!entry) return false;
        SDL_SetTextureColorMod(entry->texture, red, green, blue);
        SDL_SetTextureAlphaMod(entry->texture, alpha);
        SDL_FRect dst = {x, y, (float)entry->width * scale,
                         (float)entry->height * scale};
        return SDL_RenderTexture(r->renderer, entry->texture, NULL, &dst);
    }
#endif

    if (font == RENDERER2D_TEXTURE_INVALID || font > r->texture_count) return false;

    SDL_Texture *tex = r->textures[font - 1];
    if (!tex) return false;

    SDL_SetTextureColorMod(tex, red, green, blue);
    SDL_SetTextureAlphaMod(tex, alpha);

    float cx = x;
    float cy = y;
    float sw = FONT_W * scale;
    float sh = FONT_H * scale;
    SDL_FPoint center = {sw / 2.0f, sh / 2.0f};

    for (const char *p = text; *p; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch < FONT_FIRST_CHAR || ch > FONT_LAST_CHAR) {
            cx += sw * 0.5f;
            continue;
        }

        int idx = ch - FONT_FIRST_CHAR;
        SDL_FRect src = {(float)(idx * FONT_W), 0.0f, (float)FONT_W, (float)FONT_H};
        SDL_FRect dst = {cx, cy, sw, sh};
        SDL_RenderTextureRotated(r->renderer, tex, &src, &dst,
                                 0.0, &center, SDL_FLIP_NONE);
        cx += sw;
    }
    return true;
}

static bool sdl_measure_text(Renderer2D *r, const char *text, float scale,
                             float *width, float *height) {
    if (!r || !r->available || !r->renderer || !text) return false;
#ifdef REDEN_HAVE_TTF
    if (r->font) {
        int w = 0, h = 0;
        if (!TTF_GetStringSize(r->font, text, 0, &w, &h)) return false;
        if (width) *width = (float)w * scale;
        if (height) *height = (float)h * scale;
        return true;
    }
#endif
    if (width) *width = FONT_W * (float)strlen(text) * scale;
    if (height) *height = FONT_H * scale;
    return true;
}

static bool sdl_mouse_pos(Renderer2D *r, int *mx, int *my) {
    (void)r;
    if (!mx || !my) return false;
#ifdef REDEN_HAVE_SDL3
    float fx = 0, fy = 0;
    Uint32 buttons = SDL_GetMouseState(&fx, &fy);
#ifdef __EMSCRIPTEN__
    if (!SDL_RenderCoordinatesFromWindow(r->renderer, fx, fy, &fx, &fy)) {
        fprintf(stderr, "[RENDERER] Could not convert mouse position: %s\n", SDL_GetError());
        return false;
    }
#endif
    *mx = (int)fx;
    *my = (int)fy;
    (void)buttons;
    return true;
#else
    *mx = 0; *my = 0;
    return false;
#endif
}

#endif /* REDEN_HAVE_SDL3 */

/* ============================ PUBLIC API ============================ */

Renderer2D *renderer_2d_create(void) {
#ifndef REDEN_HAVE_SDL3
    return stub_create();
#else
    return sdl_create();
#endif
}

void renderer_2d_destroy(Renderer2D **r) {
#ifndef REDEN_HAVE_SDL3
    stub_destroy(r);
#else
    sdl_destroy(r);
#endif
}

bool renderer_2d_init(Renderer2D *r, int width, int height, const char *title) {
#ifndef REDEN_HAVE_SDL3
    return stub_init(r, width, height, title);
#else
    if (!r) return false;
    if (!r->window) r->owns_window = true;
    return sdl_init(r, width, height, title);
#endif
}

bool renderer_2d_init_attached(Renderer2D *r, void *native_window,
                               int width, int height, const char *title) {
#ifndef REDEN_HAVE_SDL3
    (void)r; (void)native_window; (void)width; (void)height; (void)title;
    return false;
#else
    if (!r || !native_window) return false;
    r->window = (SDL_Window *)native_window;
    r->owns_window = false;
    return sdl_init(r, width, height, title);
#endif
}

void renderer_2d_set_window_icon(void *native_window) {
#ifndef REDEN_HAVE_SDL3
    (void)native_window;
#else
    sdl_set_window_icon((SDL_Window *)native_window);
#endif
}

void renderer_2d_shutdown(Renderer2D *r) {
#ifndef REDEN_HAVE_SDL3
    stub_shutdown(r);
#else
    sdl_shutdown(r);
#endif
}

bool renderer_2d_begin_frame(Renderer2D *r) {
#ifndef REDEN_HAVE_SDL3
    return stub_begin_frame(r);
#else
    return sdl_begin_frame(r);
#endif
}

bool renderer_2d_end_frame(Renderer2D *r) {
#ifndef REDEN_HAVE_SDL3
    return stub_end_frame(r);
#else
    return sdl_end_frame(r);
#endif
}

bool renderer_2d_present(Renderer2D *r) {
#ifndef REDEN_HAVE_SDL3
    return stub_present(r);
#else
    return sdl_present(r);
#endif
}

bool renderer_2d_clear(Renderer2D *r, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
#ifndef REDEN_HAVE_SDL3
    return stub_clear(r, red, green, blue, alpha);
#else
    return sdl_clear(r, red, green, blue, alpha);
#endif
}

Renderer2DTexture renderer_2d_load_texture(Renderer2D *r, const char *path) {
#ifndef REDEN_HAVE_SDL3
    return stub_load_texture(r, path);
#else
    return sdl_load_palette_texture(r, path, NULL, 0);
#endif
}

Renderer2DTexture renderer_2d_load_palette_texture(Renderer2D *r, const char *path,
                                                   const Renderer2DColorSwap *swaps,
                                                   unsigned int count) {
#ifndef REDEN_HAVE_SDL3
    (void)swaps; (void)count;
    return stub_load_texture(r, path);
#else
    return sdl_load_palette_texture(r, path, swaps, count);
#endif
}

Renderer2DTexture renderer_2d_gradient_atlas(Renderer2D *r) {
#ifndef REDEN_HAVE_SDL3
    return stub_gradient_atlas(r);
#else
    return sdl_gradient_atlas(r);
#endif
}

void renderer_2d_free_texture(Renderer2D *r, Renderer2DTexture texture) {
#ifndef REDEN_HAVE_SDL3
    stub_free_texture(r, texture);
#else
    sdl_free_texture(r, texture);
#endif
}

bool renderer_2d_texture_valid(Renderer2D *r, Renderer2DTexture texture) {
#ifndef REDEN_HAVE_SDL3
    return stub_texture_valid(r, texture);
#else
    return sdl_texture_valid(r, texture);
#endif
}

bool renderer_2d_texture_size(Renderer2D *r, Renderer2DTexture texture,
                              int *width, int *height) {
#ifndef REDEN_HAVE_SDL3
    return stub_texture_size(r, texture, width, height);
#else
    return sdl_texture_size(r, texture, width, height);
#endif
}

bool renderer_2d_draw_texture(Renderer2D *r, Renderer2DTexture texture,
                              float x, float y, float w, float h,
                              float rotation, float scale_x, float scale_y) {
#ifndef REDEN_HAVE_SDL3
    return stub_draw_texture(r, texture, x, y, w, h, rotation, scale_x, scale_y);
#else
    return sdl_draw_texture(r, texture, x, y, w, h, rotation, scale_x, scale_y);
#endif
}

bool renderer_2d_draw_texture_region(Renderer2D *r, Renderer2DTexture texture,
                                     float sx, float sy, float sw, float sh,
                                     float x, float y, float w, float h) {
    return renderer_2d_draw_texture_region_flipped(r, texture, sx, sy, sw, sh,
                                                    x, y, w, h, false, false);
}

bool renderer_2d_draw_texture_region_flipped(Renderer2D *r, Renderer2DTexture texture,
                                             float sx, float sy, float sw, float sh,
                                             float x, float y, float w, float h,
                                             bool flip_x, bool flip_y) {
    return renderer_2d_draw_texture_region_rotated(r, texture, sx, sy, sw, sh,
                                                   x, y, w, h, flip_x, flip_y, 0);
}

bool renderer_2d_draw_texture_region_rotated(Renderer2D *r, Renderer2DTexture texture,
                                             float sx, float sy, float sw, float sh,
                                             float x, float y, float w, float h,
                                             bool flip_x, bool flip_y, float rotation) {
#ifndef REDEN_HAVE_SDL3
    (void)r; (void)texture; (void)sx; (void)sy; (void)sw; (void)sh;
    (void)x; (void)y; (void)w; (void)h; (void)flip_x; (void)flip_y; (void)rotation;
    return false;
#else
    return sdl_draw_texture_region(r, texture, sx, sy, sw, sh, x, y, w, h,
                                   flip_x, flip_y, rotation);
#endif
}

bool renderer_2d_image_pixel(const char *path, int x, int y, uint8_t rgba[4]) {
#ifndef REDEN_HAVE_SDL3
    (void)path; (void)x; (void)y; (void)rgba;
    return false;
#else
    if (!path || !rgba) {
        fprintf(stderr, "[RENDERER] Image pixel requires a path and output buffer\n");
        return false;
    }
    struct stat current;
    if (stat(path, &current) != 0) {
        fprintf(stderr, "[RENDERER] Cannot stat image %s: %s\n", path, strerror(errno));
        clear_image_pixel_cache();
        return false;
    }
    if (!image_pixel_cache.path || strcmp(image_pixel_cache.path, path) != 0 ||
        !same_image_version(&image_pixel_cache.file_version, &current)) {
        clear_image_pixel_cache();
        int width, height, channels;
        stbi_uc *pixels = stbi_load(path, &width, &height, &channels, 4);
        if (!pixels) {
            fprintf(stderr, "[RENDERER] Cannot read image %s: %s\n", path, stbi_failure_reason());
            return false;
        }
        struct stat after;
        if (stat(path, &after) != 0 || !same_image_version(&current, &after)) {
            fprintf(stderr, "[RENDERER] Image changed while reading: %s\n", path);
            stbi_image_free(pixels);
            return false;
        }
        size_t length = strlen(path) + 1;
        char *copy = malloc(length);
        if (!copy) {
            fprintf(stderr, "[RENDERER] Cannot cache image path: out of memory\n");
            stbi_image_free(pixels);
            return false;
        }
        memcpy(copy, path, length);
        image_pixel_cache.path = copy;
        image_pixel_cache.pixels = pixels;
        image_pixel_cache.width = width;
        image_pixel_cache.height = height;
        image_pixel_cache.file_version = after;
    }
    if (x < 0 || y < 0 || x >= image_pixel_cache.width || y >= image_pixel_cache.height) {
        fprintf(stderr, "[RENDERER] Image pixel out of bounds: %s (%d, %d)\n", path, x, y);
        return false;
    }
    memcpy(rgba, image_pixel_cache.pixels +
                 ((size_t)y * (size_t)image_pixel_cache.width + (size_t)x) * 4, 4);
    return true;
#endif
}

bool renderer_2d_image_size(const char *path, int *width, int *height) {
#ifndef REDEN_HAVE_SDL3
    (void)path; (void)width; (void)height;
    return false;
#else
    int channels;
    if (!stbi_info(path, width, height, &channels)) {
        fprintf(stderr, "[RENDERER] Cannot read image %s: %s\n", path, stbi_failure_reason());
        return false;
    }
    return true;
#endif
}

bool renderer_2d_draw_rect(Renderer2D *r, float x, float y, float w, float h,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           bool filled) {
#ifndef REDEN_HAVE_SDL3
    return stub_draw_rect(r, x, y, w, h, red, green, blue, alpha, filled);
#else
    return sdl_draw_rect(r, x, y, w, h, red, green, blue, alpha, filled);
#endif
}

bool renderer_2d_draw_line(Renderer2D *r, float x1, float y1, float x2, float y2,
                           float thickness,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
#ifndef REDEN_HAVE_SDL3
    return stub_draw_line(r, x1, y1, x2, y2, thickness, red, green, blue, alpha);
#else
    return sdl_draw_line(r, x1, y1, x2, y2, thickness, red, green, blue, alpha);
#endif
}

bool renderer_2d_available(void) {
#ifndef REDEN_HAVE_SDL3
    return stub_available();
#else
    return sdl_available();
#endif
}

void renderer_2d_size(Renderer2D *r, int *width, int *height) {
#ifndef REDEN_HAVE_SDL3
    stub_size(r, width, height);
#else
    sdl_size(r, width, height);
#endif
}

bool renderer_2d_set_size(Renderer2D *r, int width, int height) {
#ifndef REDEN_HAVE_SDL3
    return stub_set_size(r, width, height);
#else
    return sdl_set_size(r, width, height);
#endif
}

Renderer2DTexture renderer_2d_font_texture(Renderer2D *r) {
#ifndef REDEN_HAVE_SDL3
    return stub_font_texture(r);
#else
    return sdl_font_texture(r);
#endif
}

bool renderer_2d_draw_text(Renderer2D *r, Renderer2DTexture font,
                           const char *text,
                           float x, float y,
                           uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha,
                           float scale) {
#ifndef REDEN_HAVE_SDL3
    return stub_draw_text(r, font, text, x, y, red, green, blue, alpha, scale);
#else
    return sdl_draw_text(r, font, text, x, y, red, green, blue, alpha, scale);
#endif
}

bool renderer_2d_mouse_pos(Renderer2D *r, int *mx, int *my) {
#ifndef REDEN_HAVE_SDL3
    return stub_mouse_pos(r, mx, my);
#else
    return sdl_mouse_pos(r, mx, my);
#endif
}

#ifdef REDEN_HAVE_SDL3
static bool sdl_set_cursor(Renderer2D *r, Renderer2DCursor cursor) {
    if (!r || !r->available || !r->window ||
        cursor < 0 || cursor >= RENDERER2D_CURSOR_COUNT)
        return false;
    static const SDL_SystemCursor shapes[RENDERER2D_CURSOR_COUNT] = {
        SDL_SYSTEM_CURSOR_DEFAULT,
        SDL_SYSTEM_CURSOR_EW_RESIZE,
        SDL_SYSTEM_CURSOR_NS_RESIZE,
        SDL_SYSTEM_CURSOR_NWSE_RESIZE,
        SDL_SYSTEM_CURSOR_NESW_RESIZE,
        SDL_SYSTEM_CURSOR_MOVE,
    };
    int index = (int)cursor;
    if (!r->cursors[index]) {
        r->cursors[index] = SDL_CreateSystemCursor(shapes[index]);
        if (!r->cursors[index]) return false;
    }
    if (r->active_cursor != index) {
        if (!SDL_SetCursor(r->cursors[index])) return false;
        r->active_cursor = index;
    }
    return true;
}
#endif

bool renderer_2d_set_cursor(Renderer2D *r, Renderer2DCursor cursor) {
#ifndef REDEN_HAVE_SDL3
    return stub_set_cursor(r, cursor);
#else
    return sdl_set_cursor(r, cursor);
#endif
}

bool renderer_2d_measure_text(Renderer2D *r, const char *text, float scale,
                              float *width, float *height) {
#ifndef REDEN_HAVE_SDL3
    return stub_measure_text(r, text, scale, width, height);
#else
    return sdl_measure_text(r, text, scale, width, height);
#endif
}
