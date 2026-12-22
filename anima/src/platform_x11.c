#define _POSIX_C_SOURCE 200809L
#include "platform_driver.h"
#include "input_manager.h"
#include "stb_image.h"
#include <dlfcn.h>
#include <locale.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/*
 * PLATFORM_X11.C
 *
 * Custom Linux/X11 platform backend. Loads libX11 at runtime through dlopen
 * and uses a small, self-contained ABI subset (no Xlib development headers
 * required). Owns the native X11 window, keyboard/mouse/window event
 * translation, neutral input feeding, and presentation of the custom software
 * renderer framebuffer via XPutImage.
 *
 * This backend never includes SDL.
 */

typedef struct _XDisplay Display;
typedef unsigned long XID;
typedef XID Window;
typedef XID Drawable;
typedef XID GContext;
typedef XID Atom;
typedef XID Cursor;
typedef unsigned long Time;
typedef unsigned long KeySym;
typedef int Bool;

typedef struct {
    int width, height;
    int xoffset;
    int format;
    char *data;
    int byte_order;
    int bitmap_unit;
    int bitmap_bit_order;
    int bitmap_pad;
    int depth;
    int bytes_per_line;
    int bits_per_pixel;
    unsigned long red_mask;
    unsigned long green_mask;
    unsigned long blue_mask;
} XImage;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
} XAnyEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    unsigned int keycode;
    Bool same_screen;
} XKeyEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    unsigned int button;
    Bool same_screen;
} XButtonEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    char is_hint;
    Bool same_screen;
} XMotionEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    int x, y;
    int width, height;
    int count;
} XExposeEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window event;
    Window window;
    int x, y;
    int width, height;
    int border_width;
    Window above;
    Bool override_redirect;
} XConfigureEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Atom message_type;
    int format;
    union {
        char b[20];
        short s[10];
        long l[5];
    } data;
} XClientMessageEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Atom selection;
    Time time;
} XSelectionClearEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window owner;
    Window requestor;
    Atom selection;
    Atom target;
    Atom property;
    Time time;
} XSelectionRequestEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window requestor;
    Atom selection;
    Atom target;
    Atom property;
    Time time;
} XSelectionEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    int mode;
    int detail;
} XFocusChangeEvent;

typedef union {
    int type;
    XAnyEvent any;
    XKeyEvent key;
    XButtonEvent button;
    XMotionEvent motion;
    XExposeEvent expose;
    XConfigureEvent configure;
    XClientMessageEvent client;
    XSelectionClearEvent selection_clear;
    XSelectionRequestEvent selection_request;
    XSelectionEvent selection;
    XFocusChangeEvent focus;
    long padding[32];
} XEvent;

#define X11_KEY_PRESS_MASK       (1L << 0)
#define X11_KEY_RELEASE_MASK     (1L << 1)
#define X11_BUTTON_PRESS_MASK    (1L << 2)
#define X11_BUTTON_RELEASE_MASK  (1L << 3)
#define X11_POINTER_MOTION_MASK  (1L << 6)
#define X11_EXPOSURE_MASK        (1L << 15)
#define X11_STRUCTURE_NOTIFY_MASK (1L << 17)
#define X11_FOCUS_CHANGE_MASK    (1L << 21)

#define X11_KEY_PRESS       2
#define X11_KEY_RELEASE     3
#define X11_BUTTON_PRESS    4
#define X11_BUTTON_RELEASE  5
#define X11_MOTION_NOTIFY   6
#define X11_EXPOSE          12
#define X11_CONFIGURE_NOTIFY 22
#define X11_CLIENT_MESSAGE  33
#define X11_FOCUS_IN        9
#define X11_FOCUS_OUT       10
#define X11_SELECTION_CLEAR 29
#define X11_SELECTION_REQUEST 30
#define X11_SELECTION_NOTIFY 31

#define X11_NONE 0
#define X11_CURRENT_TIME 0
#define X11_XA_ATOM 4
#define X11_XA_STRING 31
#define X11_PROP_MODE_REPLACE 0

#define X11_ZPIXMAP 2
#define X11_LSB_FIRST 0
#define X11_MSB_FIRST 1

#define X11_XK_BACKSPACE 0xff08
#define X11_XK_TAB 0xff09
#define X11_XK_RETURN 0xff0d
#define X11_XK_ESCAPE 0xff1b
#define X11_XK_HOME 0xff50
#define X11_XK_LEFT 0xff51
#define X11_XK_UP 0xff52
#define X11_XK_RIGHT 0xff53
#define X11_XK_DOWN 0xff54
#define X11_XK_END 0xff57
#define X11_XK_DELETE 0xffff
#define X11_XK_F1 0xffbe
#define X11_XK_F2 0xffbf
#define X11_XK_F3 0xffc0
#define X11_XK_F4 0xffc1
#define X11_XK_F5 0xffc2
#define X11_XK_F6 0xffc3
#define X11_XK_SHIFT_L 0xffe1
#define X11_XK_SHIFT_R 0xffe2
#define X11_XK_CONTROL_L 0xffe3
#define X11_XK_CONTROL_R 0xffe4
#define X11_XK_ALT_L 0xffe9
#define X11_XK_ALT_R 0xffea
#define X11_XK_SUPER_L 0xffeb
#define X11_XK_SUPER_R 0xffec
#define X11_XK_KP_ENTER 0xff8d
#define X11_XK_KP_0 0xffb0
#define X11_XK_KP_9 0xffb9

typedef struct {
    void *handle;
    bool loaded;
    Display *(*XOpenDisplay)(const char *);
    int (*XCloseDisplay)(Display *);
    int (*XDefaultScreen)(Display *);
    Window (*XDefaultRootWindow)(Display *);
    void *(*XDefaultVisual)(Display *, int);
    int (*XDefaultDepth)(Display *, int);
    Window (*XCreateSimpleWindow)(Display *, Window, int, int,
                                  unsigned int, unsigned int, unsigned int,
                                  unsigned long, unsigned long);
    int (*XSelectInput)(Display *, Window, long);
    int (*XStoreName)(Display *, Window, const char *);
    int (*XMapWindow)(Display *, Window);
    int (*XDestroyWindow)(Display *, Window);
    int (*XResizeWindow)(Display *, Window, unsigned int, unsigned int);
    int (*XFlush)(Display *);
    int (*XSync)(Display *, Bool);
    Atom (*XInternAtom)(Display *, const char *, Bool);
    int (*XSetWMProtocols)(Display *, Window, Atom *, int);
    GContext (*XCreateGC)(Display *, Drawable, unsigned long, void *);
    int (*XFreeGC)(Display *, GContext);
    XImage *(*XCreateImage)(Display *, void *, unsigned int, int, int,
                            char *, unsigned int, unsigned int, int, int);
    int (*XDestroyImage)(XImage *);
    int (*XPutImage)(Display *, Drawable, GContext, XImage *,
                     int, int, int, int, unsigned int, unsigned int);
    int (*XPending)(Display *);
    int (*XNextEvent)(Display *, XEvent *);
    int (*XLookupString)(XKeyEvent *, char *, int, KeySym *, void *);
    int (*XConnectionNumber)(Display *);
    int (*XSetSelectionOwner)(Display *, Atom, Window, Time);
    Window (*XGetSelectionOwner)(Display *, Atom);
    int (*XConvertSelection)(Display *, Atom, Atom, Atom, Window, Time);
    int (*XSendEvent)(Display *, Window, Bool, long, XEvent *);
    int (*XChangeProperty)(Display *, Window, Atom, Atom, int, int,
                           const unsigned char *, int);
    int (*XGetWindowProperty)(Display *, Window, Atom, long, long, Bool,
                              Atom, Atom *, int *, unsigned long *,
                              unsigned long *, unsigned char **);
    int (*XDeleteProperty)(Display *, Window, Atom);
    int (*XFree)(void *);
    Cursor (*XCreateFontCursor)(Display *, unsigned int);
    int (*XDefineCursor)(Display *, Window, Cursor);
    int (*XFreeCursor)(Display *, Cursor);
    int (*Xutf8LookupString)(void *, XKeyEvent *, char *, int, KeySym *, void **);
    void *(*XOpenIM)(Display *, void *, char *, char *);
    int (*XCloseIM)(void *);
    void *(*XCreateIC)(void *, ...);
    void (*XDestroyIC)(void *);
    void (*XSetICFocus)(void *);
    void (*XUnsetICFocus)(void *);
    char *(*XSetLocaleModifiers)(const char *);
} X11Api;

static X11Api x11_api;

#define X11_LOAD_SYMBOL(field, name) do { \
    *(void **)(&x11_api.field) = dlsym(x11_api.handle, name); \
    if (!x11_api.field) return false; \
} while (0)

static bool x11_load_api(void) {
    if (x11_api.loaded) return true;
    if (x11_api.handle) return false;
    x11_api.handle = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (!x11_api.handle) x11_api.handle = dlopen("libX11.so", RTLD_LAZY | RTLD_LOCAL);
    if (!x11_api.handle) return false;
    X11_LOAD_SYMBOL(XOpenDisplay, "XOpenDisplay");
    X11_LOAD_SYMBOL(XCloseDisplay, "XCloseDisplay");
    X11_LOAD_SYMBOL(XDefaultScreen, "XDefaultScreen");
    X11_LOAD_SYMBOL(XDefaultRootWindow, "XDefaultRootWindow");
    X11_LOAD_SYMBOL(XDefaultVisual, "XDefaultVisual");
    X11_LOAD_SYMBOL(XDefaultDepth, "XDefaultDepth");
    X11_LOAD_SYMBOL(XCreateSimpleWindow, "XCreateSimpleWindow");
    X11_LOAD_SYMBOL(XSelectInput, "XSelectInput");
    X11_LOAD_SYMBOL(XStoreName, "XStoreName");
    X11_LOAD_SYMBOL(XMapWindow, "XMapWindow");
    X11_LOAD_SYMBOL(XDestroyWindow, "XDestroyWindow");
    X11_LOAD_SYMBOL(XResizeWindow, "XResizeWindow");
    X11_LOAD_SYMBOL(XFlush, "XFlush");
    X11_LOAD_SYMBOL(XSync, "XSync");
    X11_LOAD_SYMBOL(XInternAtom, "XInternAtom");
    X11_LOAD_SYMBOL(XSetWMProtocols, "XSetWMProtocols");
    X11_LOAD_SYMBOL(XCreateGC, "XCreateGC");
    X11_LOAD_SYMBOL(XFreeGC, "XFreeGC");
    X11_LOAD_SYMBOL(XCreateImage, "XCreateImage");
    X11_LOAD_SYMBOL(XDestroyImage, "XDestroyImage");
    X11_LOAD_SYMBOL(XPutImage, "XPutImage");
    X11_LOAD_SYMBOL(XPending, "XPending");
    X11_LOAD_SYMBOL(XNextEvent, "XNextEvent");
    X11_LOAD_SYMBOL(XLookupString, "XLookupString");
    X11_LOAD_SYMBOL(XConnectionNumber, "XConnectionNumber");
    X11_LOAD_SYMBOL(XSetSelectionOwner, "XSetSelectionOwner");
    X11_LOAD_SYMBOL(XGetSelectionOwner, "XGetSelectionOwner");
    X11_LOAD_SYMBOL(XConvertSelection, "XConvertSelection");
    X11_LOAD_SYMBOL(XSendEvent, "XSendEvent");
    X11_LOAD_SYMBOL(XChangeProperty, "XChangeProperty");
    X11_LOAD_SYMBOL(XGetWindowProperty, "XGetWindowProperty");
    X11_LOAD_SYMBOL(XDeleteProperty, "XDeleteProperty");
    X11_LOAD_SYMBOL(XFree, "XFree");
    X11_LOAD_SYMBOL(XCreateFontCursor, "XCreateFontCursor");
    X11_LOAD_SYMBOL(XDefineCursor, "XDefineCursor");
    X11_LOAD_SYMBOL(XFreeCursor, "XFreeCursor");
    X11_LOAD_SYMBOL(Xutf8LookupString, "Xutf8LookupString");
    X11_LOAD_SYMBOL(XOpenIM, "XOpenIM");
    X11_LOAD_SYMBOL(XCloseIM, "XCloseIM");
    X11_LOAD_SYMBOL(XCreateIC, "XCreateIC");
    X11_LOAD_SYMBOL(XDestroyIC, "XDestroyIC");
    X11_LOAD_SYMBOL(XSetICFocus, "XSetICFocus");
    X11_LOAD_SYMBOL(XUnsetICFocus, "XUnsetICFocus");
    X11_LOAD_SYMBOL(XSetLocaleModifiers, "XSetLocaleModifiers");
    x11_api.loaded = true;
    return true;
}

#undef X11_LOAD_SYMBOL

typedef struct {
    Display *display;
    Window window;
    GContext gc;
    Atom wm_delete;
    Atom clipboard_atom;
    Atom utf8_atom;
    Atom text_atom;
    Atom targets_atom;
    Atom clipboard_property;
    char *clipboard_text;
    bool clipboard_owned;
    Display *clipboard_display;
    Window clipboard_window;
    XImage *image;
    void *visual;
    int screen;
    int depth;
    int width;
    int height;
    int image_width;
    int image_height;
    uint32_t color_map[3][256];
    bool color_map_ready;
    int color_map_bytes;
    bool initialized;
    bool text_input_enabled;
    void *im;
    void *ic;
    Cursor cursors[6];
    int current_cursor;
    RenderDevice *render_device;
} X11PlatformState;

static void x11_destroy_image(X11PlatformState *state) {
    if (state->image) {
        x11_api.XDestroyImage(state->image);
        state->image = NULL;
    }
    state->image_width = 0;
    state->image_height = 0;
}

static bool x11_ensure_image(X11PlatformState *state, int width, int height) {
    if (!state || !state->display || !state->visual || width <= 0 || height <= 0)
        return false;
    if (state->image && state->image_width == width &&
        state->image_height == height)
        return true;
    x11_destroy_image(state);
    size_t bytes = (size_t)width * (size_t)height * 8u;
    char *data = malloc(bytes);
    if (!data) return false;
    XImage *image = x11_api.XCreateImage(state->display, state->visual,
                                         (unsigned int)state->depth,
                                         X11_ZPIXMAP, 0, data,
                                         (unsigned int)width,
                                         (unsigned int)height, 32, 0);
    if (!image) {
        free(data);
        return false;
    }
    state->image = image;
    state->image_width = width;
    state->image_height = height;
    state->color_map_ready = false;
    return true;
}

static int x11_mask_shift(unsigned long mask) {
    int shift = 0;
    if (!mask) return 0;
    while ((mask & 1u) == 0) {
        mask >>= 1;
        shift++;
    }
    return shift;
}

static unsigned long x11_channel_value(uint8_t value, unsigned long mask, int shift) {
    if (!mask) return 0;
    unsigned long max = mask >> shift;
    unsigned long scaled = ((unsigned long)value * max + 127u) / 255u;
    if (scaled > max) scaled = max;
    return scaled << shift;
}

static void x11_present_surface(void *user, const uint8_t *pixels,
                                int width, int height) {
    X11PlatformState *state = user;
    if (!state || !state->initialized || !state->display || !state->window ||
        !pixels || width <= 0 || height <= 0)
        return;
    if (width != state->width || height != state->height) {
        state->width = width;
        state->height = height;
        x11_api.XResizeWindow(state->display, state->window,
                              (unsigned int)width, (unsigned int)height);
    }
    if (!x11_ensure_image(state, width, height)) return;
    XImage *image = state->image;
    int bytes_per_pixel = image->bits_per_pixel / 8;
    if (bytes_per_pixel < 1) bytes_per_pixel = 1;
    int stride = image->bytes_per_line;
    uint8_t *dst_base = (uint8_t *)image->data;
    bool standard_bgrx = image->bits_per_pixel == 32 &&
        image->byte_order == X11_LSB_FIRST &&
        image->red_mask == 0xff0000ul &&
        image->green_mask == 0xff00ul &&
        image->blue_mask == 0xfful &&
        bytes_per_pixel == 4;
    if (standard_bgrx) {
        for (int y = 0; y < height; y++) {
            const uint8_t *src = pixels + (size_t)y * (size_t)width * 4u;
            uint8_t *dst = dst_base + (size_t)y * (size_t)stride;
            for (int x = 0; x < width; x++) {
                dst[0] = src[2];
                dst[1] = src[1];
                dst[2] = src[0];
                dst[3] = 0;
                src += 4;
                dst += 4;
            }
        }
    } else {
        if (!state->color_map_ready ||
            state->color_map_bytes != bytes_per_pixel) {
            int rshift = x11_mask_shift(image->red_mask);
            int gshift = x11_mask_shift(image->green_mask);
            int bshift = x11_mask_shift(image->blue_mask);
            for (int v = 0; v < 256; v++) {
                state->color_map[0][v] = (uint32_t)x11_channel_value(
                    (uint8_t)v, image->red_mask, rshift);
                state->color_map[1][v] = (uint32_t)x11_channel_value(
                    (uint8_t)v, image->green_mask, gshift);
                state->color_map[2][v] = (uint32_t)x11_channel_value(
                    (uint8_t)v, image->blue_mask, bshift);
            }
            state->color_map_bytes = bytes_per_pixel;
            state->color_map_ready = true;
        }
        for (int y = 0; y < height; y++) {
            const uint8_t *src = pixels + (size_t)y * (size_t)width * 4u;
            uint8_t *dst_row = dst_base + (size_t)y * (size_t)stride;
            for (int x = 0; x < width; x++) {
                uint32_t pixel = state->color_map[0][src[0]] |
                                 state->color_map[1][src[1]] |
                                 state->color_map[2][src[2]];
                uint8_t *out = dst_row + (size_t)x * (size_t)bytes_per_pixel;
                if (image->byte_order == X11_MSB_FIRST) {
                    for (int b = 0; b < bytes_per_pixel; b++)
                        out[b] = (uint8_t)(pixel >> (8 * (bytes_per_pixel - 1 - b)));
                } else {
                    for (int b = 0; b < bytes_per_pixel; b++)
                        out[b] = (uint8_t)(pixel >> (8 * b));
                }
            }
        }
    }
    x11_api.XPutImage(state->display, state->window, state->gc, image,
                      0, 0, 0, 0, (unsigned int)width, (unsigned int)height);
    x11_api.XFlush(state->display);
}

static void *x11_create_state(void) {
    if (!x11_load_api()) return NULL;
    X11PlatformState *state = calloc(1, sizeof(X11PlatformState));
    if (state) state->current_cursor = -1;
    return state;
}

static void x11_set_window_icon(X11PlatformState *state) {
    if (!state || !state->display || !state->window) return;
    const char *candidates[] = {
        "redenfountaininteractivelogo.png",
        "assets/redenfountaininteractivelogo.png",
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        int width = 0, height = 0, channels = 0;
        stbi_uc *pixels = stbi_load(candidates[i], &width, &height, &channels, 4);
        if (!pixels) continue;
        if (width <= 0 || height <= 0 ||
            (size_t)width * (size_t)height > 1048576u) {
            stbi_image_free(pixels);
            continue;
        }
        size_t count = 2u + (size_t)width * (size_t)height;
        unsigned long *icon = calloc(count, sizeof(*icon));
        if (!icon) {
            stbi_image_free(pixels);
            return;
        }
        icon[0] = (unsigned long)width;
        icon[1] = (unsigned long)height;
        for (size_t p = 0; p < (size_t)width * (size_t)height; p++) {
            uint8_t red = pixels[p * 4 + 0];
            uint8_t green = pixels[p * 4 + 1];
            uint8_t blue = pixels[p * 4 + 2];
            uint8_t alpha = pixels[p * 4 + 3];
            icon[2 + p] = ((unsigned long)alpha << 24) |
                          ((unsigned long)red << 16) |
                          ((unsigned long)green << 8) |
                          (unsigned long)blue;
        }
        stbi_image_free(pixels);
        Atom cardinal = x11_api.XInternAtom(state->display, "CARDINAL", 0);
        Atom icon_atom = x11_api.XInternAtom(state->display, "_NET_WM_ICON", 0);
        x11_api.XChangeProperty(state->display, state->window, icon_atom,
                                cardinal, 32, X11_PROP_MODE_REPLACE,
                                (const unsigned char *)icon, (int)count);
        free(icon);
        return;
    }
}

static void x11_apply_cursor(X11PlatformState *state, int shape) {
    if (!state || !state->display || !state->window) return;
    if (shape < 0 || shape >= 6) return;
    if (shape == state->current_cursor) return;
    static const unsigned int glyphs[6] = {
        68,   /* left_ptr / default */
        108,  /* sb_h_double_arrow / ew-resize */
        116,  /* sb_v_double_arrow / ns-resize */
        134,  /* top_left_corner / nwse-resize */
        136,  /* top_right_corner / nesw-resize */
        52,   /* fleur / move */
    };
    if (!state->cursors[shape])
        state->cursors[shape] = x11_api.XCreateFontCursor(state->display,
                                                           glyphs[shape]);
    if (state->cursors[shape] &&
        x11_api.XDefineCursor(state->display, state->window,
                              state->cursors[shape])) {
        state->current_cursor = shape;
        x11_api.XFlush(state->display);
    }
}

static void x11_cursor_callback(void *user, int cursor) {
    x11_apply_cursor((X11PlatformState *)user, cursor);
}

static void x11_shutdown(void *raw) {
    X11PlatformState *state = raw;
    if (!state) return;
    x11_destroy_image(state);
    for (int i = 0; i < 6; i++) {
        if (state->cursors[i] && state->display)
            x11_api.XFreeCursor(state->display, state->cursors[i]);
        state->cursors[i] = 0;
    }
    state->current_cursor = -1;
    free(state->clipboard_text);
    state->clipboard_text = NULL;
    state->clipboard_owned = false;
    if (state->display) {
        if (state->ic) {
            x11_api.XDestroyIC(state->ic);
            state->ic = NULL;
        }
        if (state->im) {
            x11_api.XCloseIM(state->im);
            state->im = NULL;
        }
        if (state->gc) {
            x11_api.XFreeGC(state->display, state->gc);
            state->gc = 0;
        }
        if (state->window) {
            x11_api.XDestroyWindow(state->display, state->window);
            state->window = 0;
        }
        x11_api.XCloseDisplay(state->display);
        state->display = NULL;
    }
    if (state->clipboard_display) {
        if (state->clipboard_window)
            x11_api.XDestroyWindow(state->clipboard_display,
                                   state->clipboard_window);
        x11_api.XCloseDisplay(state->clipboard_display);
        state->clipboard_display = NULL;
        state->clipboard_window = 0;
    }
    state->render_device = NULL;
    state->initialized = false;
}

static void x11_destroy_state(void *raw) {
    X11PlatformState *state = raw;
    if (!state) return;
    x11_shutdown(state);
    free(state);
}

static bool x11_available(void *raw) {
    (void)raw;
    return x11_load_api();
}

static bool x11_init(void *raw, int width, int height, const char *title) {
    X11PlatformState *state = raw;
    if (!state || width <= 0 || height <= 0) return false;
    if (state->initialized) return true;
    if (!x11_load_api()) {
        fprintf(stderr, "[PLATFORM] X11 backend could not load libX11\n");
        return false;
    }
    setlocale(LC_CTYPE, "");
    if (x11_api.XSetLocaleModifiers) x11_api.XSetLocaleModifiers("");
    state->display = x11_api.XOpenDisplay(NULL);
    if (!state->display) {
        fprintf(stderr, "[PLATFORM] X11 could not open display (is DISPLAY set?)\n");
        return false;
    }
    state->screen = x11_api.XDefaultScreen(state->display);
    state->visual = x11_api.XDefaultVisual(state->display, state->screen);
    state->depth = x11_api.XDefaultDepth(state->display, state->screen);
    Window root = x11_api.XDefaultRootWindow(state->display);
    state->window = x11_api.XCreateSimpleWindow(state->display, root,
                                                0, 0,
                                                (unsigned int)width,
                                                (unsigned int)height,
                                                0, 0, 0);
    if (!state->window) {
        fprintf(stderr, "[PLATFORM] X11 could not create window\n");
        x11_shutdown(state);
        return false;
    }
    x11_set_window_icon(state);
    x11_api.XStoreName(state->display, state->window,
                       title ? title : "RedFountainEngine");
    x11_api.XSelectInput(state->display, state->window,
                         X11_KEY_PRESS_MASK | X11_KEY_RELEASE_MASK |
                         X11_BUTTON_PRESS_MASK | X11_BUTTON_RELEASE_MASK |
                         X11_POINTER_MOTION_MASK | X11_EXPOSURE_MASK |
                         X11_STRUCTURE_NOTIFY_MASK | X11_FOCUS_CHANGE_MASK);
    state->wm_delete = x11_api.XInternAtom(state->display,
                                           "WM_DELETE_WINDOW", 0);
    if (state->wm_delete)
        x11_api.XSetWMProtocols(state->display, state->window,
                                &state->wm_delete, 1);
    state->gc = x11_api.XCreateGC(state->display, state->window, 0, NULL);
    if (!state->gc) {
        fprintf(stderr, "[PLATFORM] X11 could not create graphics context\n");
        x11_shutdown(state);
        return false;
    }
    if (!x11_ensure_image(state, width, height)) {
        fprintf(stderr, "[PLATFORM] X11 could not create image buffer\n");
        x11_shutdown(state);
        return false;
    }
    state->width = width;
    state->height = height;
    state->clipboard_atom = x11_api.XInternAtom(state->display, "CLIPBOARD", 0);
    state->utf8_atom = x11_api.XInternAtom(state->display, "UTF8_STRING", 0);
    state->text_atom = x11_api.XInternAtom(state->display, "TEXT", 0);
    state->targets_atom = x11_api.XInternAtom(state->display, "TARGETS", 0);
    state->clipboard_property = x11_api.XInternAtom(state->display,
                                                    "REDEN_CLIPBOARD", 0);
    state->clipboard_display = x11_api.XOpenDisplay(NULL);
    if (state->clipboard_display) {
        Window croot = x11_api.XDefaultRootWindow(state->clipboard_display);
        state->clipboard_window = x11_api.XCreateSimpleWindow(
            state->clipboard_display, croot, 0, 0, 1, 1, 0, 0, 0);
        x11_api.XSync(state->clipboard_display, 0);
    }
    state->im = x11_api.XOpenIM(state->display, NULL, NULL, NULL);
    if (state->im) {
        state->ic = x11_api.XCreateIC(
            state->im,
            "inputStyle", (unsigned long)(0x0008L | 0x0400L),
            "clientWindow", (unsigned long)state->window,
            "focusWindow", (unsigned long)state->window,
            NULL);
        if (state->ic) x11_api.XSetICFocus(state->ic);
    }
    state->initialized = true;
    x11_apply_cursor(state, 0);
    x11_api.XMapWindow(state->display, state->window);
    x11_api.XFlush(state->display);
    printf("[PLATFORM] X11 window backend initialized: %dx%d %s\n",
           width, height, title ? title : "RedFountainEngine");
    return true;
}

static KeyCode x11_keysym_to_key(KeySym sym) {
    if (sym >= 'a' && sym <= 'z') return (KeyCode)(KEY_A + (sym - 'a'));
    if (sym >= 'A' && sym <= 'Z') return (KeyCode)(KEY_A + (sym - 'A'));
    if (sym >= '0' && sym <= '9') return (KeyCode)(KEY_0 + (sym - '0'));
    if (sym >= X11_XK_KP_0 && sym <= X11_XK_KP_9)
        return (KeyCode)(KEY_0 + (sym - X11_XK_KP_0));
    switch (sym) {
        case ' ': return KEY_SPACE;
        case X11_XK_RETURN:
        case X11_XK_KP_ENTER: return KEY_ENTER;
        case X11_XK_ESCAPE: return KEY_ESCAPE;
        case X11_XK_BACKSPACE: return KEY_BACKSPACE;
        case X11_XK_TAB: return KEY_TAB;
        case X11_XK_SHIFT_L: return KEY_LSHIFT;
        case X11_XK_SHIFT_R: return KEY_RSHIFT;
        case X11_XK_CONTROL_L: return KEY_LCTRL;
        case X11_XK_CONTROL_R: return KEY_RCTRL;
        case X11_XK_ALT_L: return KEY_LALT;
        case X11_XK_ALT_R: return KEY_RALT;
        case X11_XK_LEFT: return KEY_LEFT;
        case X11_XK_RIGHT: return KEY_RIGHT;
        case X11_XK_UP: return KEY_UP;
        case X11_XK_DOWN: return KEY_DOWN;
        case X11_XK_HOME: return KEY_HOME;
        case X11_XK_END: return KEY_END;
        case X11_XK_DELETE: return KEY_DELETE;
        case X11_XK_F1: return KEY_F1;
        case X11_XK_F2: return KEY_F2;
        case X11_XK_F3: return KEY_F3;
        case X11_XK_F4: return KEY_F4;
        case X11_XK_F5: return KEY_F5;
        case X11_XK_F6: return KEY_F6;
        case X11_XK_SUPER_L: return KEY_LGUI;
        case X11_XK_SUPER_R: return KEY_RGUI;
        default: return KEY_UNKNOWN;
    }
}

static void x11_handle_selection_request(X11PlatformState *state,
                                            const XSelectionRequestEvent *request) {
    if (!state || !state->display || !request) return;
    XEvent reply;
    memset(&reply, 0, sizeof(reply));
    reply.type = X11_SELECTION_NOTIFY;
    reply.selection.display = state->display;
    reply.selection.requestor = request->requestor;
    reply.selection.selection = request->selection;
    reply.selection.target = request->target;
    reply.selection.time = request->time;
    reply.selection.property = X11_NONE;

    if (request->selection == state->clipboard_atom &&
        state->clipboard_owned && state->clipboard_text) {
        Atom property = request->property != X11_NONE
                            ? request->property : request->target;
        if (request->target == state->targets_atom) {
            Atom targets[4] = {
                state->targets_atom, state->utf8_atom,
                state->text_atom, X11_XA_STRING
            };
            if (x11_api.XChangeProperty(state->display, request->requestor,
                                        property, X11_XA_ATOM, 32,
                                        X11_PROP_MODE_REPLACE,
                                        (const unsigned char *)targets, 4))
                reply.selection.property = property;
        } else if (request->target == state->utf8_atom ||
                   request->target == state->text_atom ||
                   request->target == X11_XA_STRING) {
            Atom type = request->target == X11_XA_STRING
                            ? (Atom)X11_XA_STRING : state->utf8_atom;
            const unsigned char *text =
                (const unsigned char *)state->clipboard_text;
            int length = (int)strlen(state->clipboard_text);
            if (x11_api.XChangeProperty(state->display, request->requestor,
                                        property, type, 8,
                                        X11_PROP_MODE_REPLACE, text, length))
                reply.selection.property = property;
        }
    }
    x11_api.XSendEvent(state->display, request->requestor, 0, 0, &reply);
    x11_api.XFlush(state->display);
}

static void x11_apply_event(X11PlatformState *state, InputState *input,
                            const XEvent *event) {
    switch (event->type) {
        case X11_KEY_PRESS:
        case X11_KEY_RELEASE: {
            char buffer[64];
            KeySym symbol = 0;
            int count = 0;
            if (state->ic && x11_api.Xutf8LookupString) {
                void *status = NULL;
                count = x11_api.Xutf8LookupString(
                    state->ic, (XKeyEvent *)&event->key,
                    buffer, (int)sizeof(buffer) - 1, &symbol, &status);
            } else {
                count = x11_api.XLookupString((XKeyEvent *)&event->key,
                                              buffer, (int)sizeof(buffer) - 1,
                                              &symbol, NULL);
            }
            if (count < 0) count = 0;
            buffer[count] = '\0';
            KeyCode key = x11_keysym_to_key(symbol);
            if (key != KEY_UNKNOWN)
                input_handle_key(input, key, event->type == X11_KEY_PRESS, false);
            if (event->type == X11_KEY_PRESS && state->text_input_enabled &&
                count > 0 && (unsigned char)buffer[0] >= 32 &&
                (unsigned char)buffer[0] != 127)
                input_handle_text(input, buffer);
            break;
        }
        case X11_BUTTON_PRESS:
        case X11_BUTTON_RELEASE: {
            int x = event->button.x;
            int y = event->button.y;
            if (state->render_device)
                render_device_software_set_mouse(state->render_device, x, y);
            if (event->button.button >= 4 && event->button.button <= 5) {
                if (event->type == X11_BUTTON_PRESS) {
                    int wheel_y = event->button.button == 4 ? 1 : -1;
                    input_handle_mouse_wheel(input, 0, wheel_y);
                }
                break;
            }
            MouseButton button = BUTTON_COUNT;
            if (event->button.button == 1) button = BUTTON_LEFT;
            else if (event->button.button == 2) button = BUTTON_MIDDLE;
            else if (event->button.button == 3) button = BUTTON_RIGHT;
            if (button != BUTTON_COUNT)
                input_handle_mouse_button(input, button,
                                          event->type == X11_BUTTON_PRESS,
                                          x, y);
            break;
        }
        case X11_MOTION_NOTIFY: {
            int x = event->motion.x;
            int y = event->motion.y;
            input_handle_mouse_move(input, x, y);
            if (state->render_device)
                render_device_software_set_mouse(state->render_device, x, y);
            break;
        }
        case X11_FOCUS_IN:
            if (state->ic && x11_api.XSetICFocus) x11_api.XSetICFocus(state->ic);
            break;
        case X11_FOCUS_OUT:
            if (state->ic && x11_api.XUnsetICFocus) x11_api.XUnsetICFocus(state->ic);
            break;
        case X11_SELECTION_REQUEST:
            x11_handle_selection_request(state, &event->selection_request);
            break;
        case X11_SELECTION_CLEAR:
            if (event->selection_clear.window == state->window &&
                event->selection_clear.selection == state->clipboard_atom) {
                state->clipboard_owned = false;
                free(state->clipboard_text);
                state->clipboard_text = NULL;
            }
            break;
        case X11_EXPOSE:
            input_handle_window_exposed(input);
            break;
        case X11_CONFIGURE_NOTIFY: {
            int width = event->configure.width;
            int height = event->configure.height;
            if (width > 0 && height > 0 &&
                (width != state->width || height != state->height)) {
                state->width = width;
                state->height = height;
                if (state->render_device)
                    render_device_set_size(state->render_device, width, height);
                input_handle_window_resized(input, width, height);
            }
            break;
        }
        case X11_CLIENT_MESSAGE:
            if (state->wm_delete &&
                (Atom)event->client.data.l[0] == state->wm_delete)
                input_handle_quit(input);
            break;
        default:
            break;
    }
}

static bool x11_poll_events(void *raw, InputState *input) {
    X11PlatformState *state = raw;
    if (!input) return false;
    input_begin_frame(input);
    if (state && state->initialized && state->display) {
        while (x11_api.XPending(state->display) > 0) {
            XEvent event;
            x11_api.XNextEvent(state->display, &event);
            x11_apply_event(state, input, &event);
        }
    }
    return input_end_frame(input);
}

static bool x11_wait_events(void *raw, InputState *input, uint32_t timeout_ms) {
    X11PlatformState *state = raw;
    if (!input) return false;
    input_begin_frame(input);
    if (state && state->initialized && state->display) {
        if (x11_api.XPending(state->display) == 0 && timeout_ms > 0) {
            int fd = x11_api.XConnectionNumber(state->display);
            if (fd >= 0) {
                struct pollfd pfd;
                pfd.fd = fd;
                pfd.events = POLLIN;
                pfd.revents = 0;
                poll(&pfd, 1, (int)timeout_ms);
            }
        }
        while (x11_api.XPending(state->display) > 0) {
            XEvent event;
            x11_api.XNextEvent(state->display, &event);
            x11_apply_event(state, input, &event);
        }
    }
    return input_end_frame(input);
}

static bool x11_set_text_input_mode(void *raw, bool enabled) {
    X11PlatformState *state = raw;
    if (!state || !state->initialized) return false;
    state->text_input_enabled = enabled;
    return true;
}

static char *x11_copy_string(const char *text) {
    if (!text) return NULL;
    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (copy) memcpy(copy, text, length);
    return copy;
}

static bool x11_request_selection(X11PlatformState *state, Atom target,
                                  char **out) {
    if (!state || !state->clipboard_display || !state->clipboard_window ||
        !state->clipboard_property)
        return false;
    Display *display = state->clipboard_display;
    Window window = state->clipboard_window;
    Atom property = state->clipboard_property;
    x11_api.XDeleteProperty(display, window, property);
    if (!x11_api.XConvertSelection(display, state->clipboard_atom, target,
                                   property, window, X11_CURRENT_TIME))
        return false;
    x11_api.XFlush(display);

    struct timespec start;
    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) return false;
    for (;;) {
        while (x11_api.XPending(display) > 0) {
            XEvent event;
            x11_api.XNextEvent(display, &event);
            if (event.type != X11_SELECTION_NOTIFY) continue;
            if (event.selection.selection != state->clipboard_atom ||
                event.selection.target != target)
                continue;
            if (event.selection.property == X11_NONE) return false;
            Atom actual_type = 0;
            int actual_format = 0;
            unsigned long items = 0, bytes_after = 0;
            unsigned char *data = NULL;
            int status = x11_api.XGetWindowProperty(
                display, window, property, 0, 262144, 0, 0,
                &actual_type, &actual_format, &items, &bytes_after, &data);
            x11_api.XDeleteProperty(display, window, property);
            if (status != 0 || !data || actual_format != 8) {
                if (data) x11_api.XFree(data);
                return false;
            }
            char *text = malloc((size_t)items + 1);
            if (!text) {
                x11_api.XFree(data);
                return false;
            }
            memcpy(text, data, (size_t)items);
            text[items] = '\0';
            x11_api.XFree(data);
            *out = text;
            return true;
        }
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long elapsed_ms = (long)(now.tv_sec - start.tv_sec) * 1000L +
                          (now.tv_nsec - start.tv_nsec) / 1000000L;
        if (elapsed_ms >= 500L) return false;
        int fd = x11_api.XConnectionNumber(display);
        if (fd < 0) return false;
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int wait_ms = (int)(500L - elapsed_ms);
        int ready = poll(&pfd, 1, wait_ms);
        if (ready < 0) return false;
        if (ready > 0 && (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)))
            return false;
    }
}

static char *x11_clipboard_get(void *raw) {
    X11PlatformState *state = raw;
    if (!state || !state->initialized) return NULL;
    if (state->clipboard_owned && state->clipboard_text)
        return x11_copy_string(state->clipboard_text);
    char *text = NULL;
    if (x11_request_selection(state, state->utf8_atom, &text)) return text;
    if (x11_request_selection(state, state->text_atom, &text)) return text;
    if (x11_request_selection(state, (Atom)X11_XA_STRING, &text)) return text;
    return NULL;
}

static void x11_clipboard_free(void *raw, char *text) {
    (void)raw;
    free(text);
}

static bool x11_clipboard_set(void *raw, const char *text) {
    X11PlatformState *state = raw;
    if (!state || !state->initialized || !text || !state->clipboard_atom)
        return false;
    char *copy = x11_copy_string(text);
    if (!copy) return false;
    if (!x11_api.XSetSelectionOwner(state->display, state->clipboard_atom,
                                    state->window, X11_CURRENT_TIME) ||
        x11_api.XGetSelectionOwner(state->display, state->clipboard_atom) !=
            state->window) {
        free(copy);
        return false;
    }
    free(state->clipboard_text);
    state->clipboard_text = copy;
    state->clipboard_owned = true;
    x11_api.XFlush(state->display);
    return true;
}

static bool x11_random_bytes(void *raw, uint8_t *out, size_t count) {
    (void)raw;
    if (!out && count) return false;
    if (count == 0) return true;
    FILE *file = fopen("/dev/urandom", "rb");
    if (!file) return false;
    size_t got = fread(out, 1, count, file);
    fclose(file);
    return got == count;
}

static bool x11_pref_path(void *raw, const char *org, const char *app,
                          char *out, size_t capacity) {
    (void)raw;
    if (!out || capacity == 0) return false;
    const char *base = getenv("XDG_DATA_HOME");
    char fallback[1024];
    if (!base || !*base) {
        const char *home = getenv("HOME");
        if (!home || !*home) return false;
        snprintf(fallback, sizeof(fallback), "%s/.local/share", home);
        base = fallback;
    }
    int written = snprintf(out, capacity, "%s/%s/%s/", base,
                           org ? org : "RedFountain",
                           app ? app : "App");
    return written > 0 && (size_t)written < capacity;
}

static RenderDevice *x11_create_render_device(void *raw) {
    X11PlatformState *state = raw;
    if (!state || !state->initialized) return NULL;
    if (state->render_device) return state->render_device;
    RenderDevice *device = render_device_create_software(state->width,
                                                         state->height);
    if (!device) return NULL;
    render_device_software_set_presenter(device, x11_present_surface, state);
    render_device_software_set_cursor_callback(device, x11_cursor_callback,
                                               state);
    state->render_device = device;
    return device;
}

static const PlatformDriver platform_driver_x11 = {
    .name = "x11",
    .create_state = x11_create_state,
    .destroy_state = x11_destroy_state,
    .available = x11_available,
    .init = x11_init,
    .shutdown = x11_shutdown,
    .poll_events = x11_poll_events,
    .wait_events = x11_wait_events,
    .set_text_input_mode = x11_set_text_input_mode,
    .clipboard_get = x11_clipboard_get,
    .clipboard_free = x11_clipboard_free,
    .clipboard_set = x11_clipboard_set,
    .random_bytes = x11_random_bytes,
    .pref_path = x11_pref_path,
    .create_render_device = x11_create_render_device,
};

const PlatformDriver *platform_backend_driver(void) {
    return &platform_driver_x11;
}
