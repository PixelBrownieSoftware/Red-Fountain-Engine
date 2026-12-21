#define _POSIX_C_SOURCE 200809L
#include "platform_driver.h"
#include "input_manager.h"
#include "render_driver.h"
#include <windows.h>
#include <bcrypt.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * PLATFORM_WIN32.C
 *
 * Native Win32 window/event/input platform backend paired with the built-in
 * software RenderDriver. No SDL, no Xlib and no C runtime dependency beyond
 * the platform DLL imports. Builds with Clang targeting Windows PE.
 */

#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))
#endif

typedef struct {
    HWND hwnd;
    int width;
    int height;
    bool initialized;
    bool text_input_enabled;
    bool pending_quit;
    bool pending_expose;
    uint16_t pending_high_surrogate;
    InputState *active_input;
    uint8_t *bgra;
    int bgra_width;
    int bgra_height;
    int cursor_index;
    HCURSOR cursors[6];
    RenderDevice *render_device;
} Win32PlatformState;

static const char *win32_window_class = "RedFountainEngineWin32";

static KeyCode win32_vk_to_key(UINT vk) {
    if (vk >= 'A' && vk <= 'Z') return (KeyCode)(KEY_A + (vk - 'A'));
    if (vk >= '0' && vk <= '9') return (KeyCode)(KEY_0 + (vk - '0'));
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
        return (KeyCode)(KEY_0 + (vk - VK_NUMPAD0));
    switch (vk) {
        case VK_SPACE: return KEY_SPACE;
        case VK_RETURN: return KEY_ENTER;
        case VK_ESCAPE: return KEY_ESCAPE;
        case VK_BACK: return KEY_BACKSPACE;
        case VK_TAB: return KEY_TAB;
        case VK_SHIFT:
        case VK_LSHIFT: return KEY_LSHIFT;
        case VK_RSHIFT: return KEY_RSHIFT;
        case VK_CONTROL:
        case VK_LCONTROL: return KEY_LCTRL;
        case VK_RCONTROL: return KEY_RCTRL;
        case VK_MENU:
        case VK_LMENU: return KEY_LALT;
        case VK_RMENU: return KEY_RALT;
        case VK_LEFT: return KEY_LEFT;
        case VK_RIGHT: return KEY_RIGHT;
        case VK_UP: return KEY_UP;
        case VK_DOWN: return KEY_DOWN;
        case VK_HOME: return KEY_HOME;
        case VK_END: return KEY_END;
        case VK_DELETE: return KEY_DELETE;
        case VK_F1: return KEY_F1;
        case VK_F2: return KEY_F2;
        case VK_F3: return KEY_F3;
        case VK_F4: return KEY_F4;
        case VK_F5: return KEY_F5;
        case VK_F6: return KEY_F6;
        case VK_LWIN: return KEY_LGUI;
        case VK_RWIN: return KEY_RGUI;
        default: return KEY_UNKNOWN;
    }
}

static void win32_emit_codepoint(InputState *input, uint32_t cp) {
    if (!input || cp < 32 || cp == 127) return;
    char buffer[5];
    size_t length = 0;
    if (cp < 0x80) {
        buffer[length++] = (char)cp;
    } else if (cp < 0x800) {
        buffer[length++] = (char)(0xC0 | (cp >> 6));
        buffer[length++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        buffer[length++] = (char)(0xE0 | (cp >> 12));
        buffer[length++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buffer[length++] = (char)(0x80 | (cp & 0x3F));
    } else {
        buffer[length++] = (char)(0xF0 | (cp >> 18));
        buffer[length++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        buffer[length++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buffer[length++] = (char)(0x80 | (cp & 0x3F));
    }
    buffer[length] = '\0';
    input_handle_text(input, buffer);
}

static void win32_update_mouse(Win32PlatformState *state, InputState *input,
                               int x, int y) {
    if (!state || !input) return;
    input_handle_mouse_move(input, x, y);
    if (state->render_device)
        render_device_software_set_mouse(state->render_device, x, y);
}

static HCURSOR win32_load_cursor(Win32PlatformState *state, int index) {
    if (!state || index < 0 || index >= 6) index = 0;
    if (state->cursors[index]) return state->cursors[index];
    const char *resource = IDC_ARROW;
    switch (index) {
        case 1: resource = IDC_SIZEWE; break;
        case 2: resource = IDC_SIZENS; break;
        case 3: resource = IDC_SIZENWSE; break;
        case 4: resource = IDC_SIZENESW; break;
        case 5: resource = IDC_SIZEALL; break;
        default: resource = IDC_ARROW; break;
    }
    state->cursors[index] = LoadCursorA(NULL, resource);
    return state->cursors[index];
}

static void win32_cursor_callback(void *user, int cursor) {
    Win32PlatformState *state = user;
    if (!state || cursor < 0 || cursor >= 6) return;
    state->cursor_index = cursor;
    if (state->initialized && state->hwnd) {
        HCURSOR handle = win32_load_cursor(state, cursor);
        if (handle) SetCursor(handle);
    }
}

static LRESULT CALLBACK win32_window_proc(HWND hwnd, UINT message,
                                          WPARAM wParam, LPARAM lParam) {
    Win32PlatformState *state =
        (Win32PlatformState *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        CREATESTRUCTA *create = (CREATESTRUCTA *)lParam;
        state = create ? (Win32PlatformState *)create->lpCreateParams : NULL;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)state);
        if (state) state->hwnd = hwnd;
        return DefWindowProcA(hwnd, message, wParam, lParam);
    }
    if (!state) return DefWindowProcA(hwnd, message, wParam, lParam);
    InputState *input = state->active_input;

    switch (message) {
        case WM_CLOSE:
            if (input) input_handle_quit(input);
            else state->pending_quit = true;
            return 0;
        case WM_DESTROY:
            state->hwnd = NULL;
            PostQuitMessage(0);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            BeginPaint(hwnd, &paint);
            EndPaint(hwnd, &paint);
            if (input) input_handle_window_exposed(input);
            else state->pending_expose = true;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE: {
            int width = LOWORD(lParam);
            int height = HIWORD(lParam);
            if (wParam != SIZE_MINIMIZED && width > 0 && height > 0 &&
                (width != state->width || height != state->height)) {
                state->width = width;
                state->height = height;
                if (state->render_device)
                    render_device_set_size(state->render_device, width, height);
                if (input) input_handle_window_resized(input, width, height);
            }
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                HCURSOR cursor = win32_load_cursor(state, state->cursor_index);
                if (cursor) SetCursor(cursor);
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            if (!input) break;
            KeyCode key = win32_vk_to_key((UINT)wParam);
            bool repeat = (lParam & (1LL << 30)) != 0;
            if (key != KEY_UNKNOWN)
                input_handle_key(input, key, true, repeat);
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            if (!input) break;
            KeyCode key = win32_vk_to_key((UINT)wParam);
            if (key != KEY_UNKNOWN)
                input_handle_key(input, key, false, false);
            return 0;
        }
        case WM_CHAR: {
            if (!input || !state->text_input_enabled) return 0;
            uint32_t code = (uint32_t)(wParam & 0xFFFF);
            if (code >= 0xD800 && code <= 0xDBFF) {
                state->pending_high_surrogate = (uint16_t)code;
                return 0;
            }
            if (code >= 0xDC00 && code <= 0xDFFF &&
                state->pending_high_surrogate) {
                uint32_t high = state->pending_high_surrogate;
                state->pending_high_surrogate = 0;
                code = 0x10000 + ((high - 0xD800) << 10) + (code - 0xDC00);
            } else {
                state->pending_high_surrogate = 0;
            }
            win32_emit_codepoint(input, code);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (input)
                win32_update_mouse(state, input, GET_X_LPARAM(lParam),
                                   GET_Y_LPARAM(lParam));
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN: {
            if (!input) return 0;
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);
            win32_update_mouse(state, input, x, y);
            SetCapture(hwnd);
            MouseButton button = message == WM_LBUTTONDOWN ? BUTTON_LEFT :
                                 message == WM_RBUTTONDOWN ? BUTTON_RIGHT :
                                                             BUTTON_MIDDLE;
            input_handle_mouse_button(input, button, true, x, y);
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP: {
            if (!input) return 0;
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);
            win32_update_mouse(state, input, x, y);
            ReleaseCapture();
            MouseButton button = message == WM_LBUTTONUP ? BUTTON_LEFT :
                                 message == WM_RBUTTONUP ? BUTTON_RIGHT :
                                                           BUTTON_MIDDLE;
            input_handle_mouse_button(input, button, false, x, y);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (!input) return 0;
            short delta = (short)HIWORD(wParam);
            int steps = delta / 120;
            if (steps == 0) steps = delta > 0 ? 1 : (delta < 0 ? -1 : 0);
            if (steps) input_handle_mouse_wheel(input, 0, steps);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcA(hwnd, message, wParam, lParam);
}

static void *win32_create_state(void) {
    Win32PlatformState *state = calloc(1, sizeof(*state));
    return state;
}

static void win32_platform_shutdown(void *raw) {
    Win32PlatformState *state = raw;
    if (!state) return;
    if (state->initialized && state->hwnd) {
        DestroyWindow(state->hwnd);
        state->hwnd = NULL;
    }
    if (state->initialized) {
        UnregisterClassA(win32_window_class, GetModuleHandleA(NULL));
    }
    free(state->bgra);
    state->bgra = NULL;
    state->bgra_width = 0;
    state->bgra_height = 0;
    state->render_device = NULL;
    state->initialized = false;
}

static void win32_destroy_state(void *raw) {
    Win32PlatformState *state = raw;
    if (!state) return;
    win32_platform_shutdown(state);
    free(state);
}

static bool win32_available(void *raw) {
    (void)raw;
    return true;
}

static bool win32_platform_init(void *raw, int width, int height,
                                const char *title) {
    Win32PlatformState *state = raw;
    if (!state || width <= 0 || height <= 0) return false;
    if (state->initialized) return true;
    HINSTANCE instance = GetModuleHandleA(NULL);
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = win32_window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = win32_window_class;
    if (!RegisterClassA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        fprintf(stderr, "[PLATFORM] Win32 RegisterClass failed\n");
        return false;
    }
    RECT rect = {0, 0, width, height};
    DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRect(&rect, style, FALSE);
    state->width = width;
    state->height = height;
    state->hwnd = CreateWindowExA(
        0, win32_window_class, title ? title : "RedFountainEngine",
        style, CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        NULL, NULL, instance, state);
    if (!state->hwnd) {
        fprintf(stderr, "[PLATFORM] Win32 CreateWindow failed\n");
        UnregisterClassA(win32_window_class, instance);
        return false;
    }
    state->initialized = true;
    ShowWindow(state->hwnd, SW_SHOW);
    UpdateWindow(state->hwnd);
    printf("[PLATFORM] Win32 window backend initialized: %dx%d %s\n",
           width, height, title ? title : "RedFountainEngine");
    return true;
}

static void win32_poll_messages(Win32PlatformState *state, InputState *input,
                                bool wait, uint32_t timeout_ms) {
    if (!state || !state->initialized || !state->hwnd) return;
    state->active_input = input;
    MSG msg;
    if (wait && PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE) == 0) {
        MsgWaitForMultipleObjectsEx(0, NULL, timeout_ms, QS_ALLINPUT, 0);
    }
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            if (input) input_handle_quit(input);
            else state->pending_quit = true;
        } else {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }
    if (state->pending_quit && input) {
        input_handle_quit(input);
        state->pending_quit = false;
    }
    if (state->pending_expose && input) {
        input_handle_window_exposed(input);
        state->pending_expose = false;
    }
    state->active_input = NULL;
}

static bool win32_platform_poll_events(void *raw, InputState *input) {
    Win32PlatformState *state = raw;
    if (!input) return false;
    input_begin_frame(input);
    win32_poll_messages(state, input, false, 0);
    return input_end_frame(input);
}

static bool win32_platform_wait_events(void *raw, InputState *input,
                                       uint32_t timeout_ms) {
    Win32PlatformState *state = raw;
    if (!input) return false;
    input_begin_frame(input);
    win32_poll_messages(state, input, true, timeout_ms);
    return input_end_frame(input);
}

static bool win32_set_text_input_mode(void *raw, bool enabled) {
    Win32PlatformState *state = raw;
    if (!state || !state->initialized) return false;
    state->text_input_enabled = enabled;
    return true;
}

static char *win32_wide_to_utf8(const wchar_t *wide, int wide_length) {
    if (!wide || wide_length <= 0) return NULL;
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, wide_length,
                                   NULL, 0, NULL, NULL);
    if (size <= 0) return NULL;
    char *buffer = malloc((size_t)size + 1);
    if (!buffer) return NULL;
    if (!WideCharToMultiByte(CP_UTF8, 0, wide, wide_length,
                             buffer, size, NULL, NULL)) {
        free(buffer);
        return NULL;
    }
    buffer[size] = '\0';
    return buffer;
}

static char *win32_clipboard_get(void *raw) {
    Win32PlatformState *state = raw;
    if (!state || !state->initialized || !state->hwnd) return NULL;
    if (!OpenClipboard(state->hwnd)) return NULL;
    HANDLE handle = GetClipboardData(CF_UNICODETEXT);
    char *result = NULL;
    if (handle) {
        const wchar_t *wide = (const wchar_t *)GlobalLock(handle);
        if (wide) {
            int length = (int)wcslen(wide);
            result = win32_wide_to_utf8(wide, length);
            GlobalUnlock(handle);
        }
    }
    CloseClipboard();
    return result;
}

static void win32_clipboard_free(void *raw, char *text) {
    (void)raw;
    free(text);
}

static bool win32_clipboard_set(void *raw, const char *text) {
    Win32PlatformState *state = raw;
    if (!state || !state->initialized || !state->hwnd || !text) return false;
    int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    if (length <= 0) return false;
    HGLOBAL handle = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)length * sizeof(wchar_t));
    if (!handle) return false;
    wchar_t *wide = (wchar_t *)GlobalLock(handle);
    if (!wide) {
        GlobalFree(handle);
        return false;
    }
    MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, length);
    GlobalUnlock(handle);
    if (!OpenClipboard(state->hwnd)) {
        GlobalFree(handle);
        return false;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, handle)) {
        CloseClipboard();
        GlobalFree(handle);
        return false;
    }
    CloseClipboard();
    return true;
}

static bool win32_random_bytes(void *raw, uint8_t *out, size_t count) {
    (void)raw;
    if (!out && count) return false;
    if (count == 0) return true;
    return BCryptGenRandom(NULL, (PUCHAR)out, (ULONG)count,
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
}

static bool win32_pref_path(void *raw, const char *org, const char *app,
                            char *out, size_t capacity) {
    (void)raw;
    if (!out || capacity == 0) return false;
    char base[1024] = "";
    if (!GetEnvironmentVariableA("APPDATA", base, (DWORD)sizeof(base)) ||
        !base[0]) {
        if (!GetEnvironmentVariableA("USERPROFILE", base, (DWORD)sizeof(base)) ||
            !base[0])
            snprintf(base, sizeof(base), ".");
    }
    size_t length = strlen(base);
    if (length && (base[length - 1] == '\\' || base[length - 1] == '/'))
        base[length - 1] = '\0';
    int written = snprintf(out, capacity, "%s/%s/%s/", base,
                           org ? org : "RedFountain",
                           app ? app : "App");
    return written > 0 && (size_t)written < capacity;
}

static void win32_present_surface(void *user, const uint8_t *pixels,
                                  int width, int height) {
    Win32PlatformState *state = user;
    if (!state || !state->initialized || !state->hwnd ||
        !pixels || width <= 0 || height <= 0)
        return;
    if (width != state->bgra_width || height != state->bgra_height) {
        size_t count = (size_t)width * (size_t)height;
        if (count > SIZE_MAX / 4) return;
        uint8_t *next = realloc(state->bgra, count * 4);
        if (!next) return;
        state->bgra = next;
        state->bgra_width = width;
        state->bgra_height = height;
    }
    uint8_t *dst = state->bgra;
    for (size_t i = 0; i < (size_t)width * (size_t)height; i++) {
        dst[i * 4 + 0] = pixels[i * 4 + 2];
        dst[i * 4 + 1] = pixels[i * 4 + 1];
        dst[i * 4 + 2] = pixels[i * 4 + 0];
        dst[i * 4 + 3] = 0;
    }
    BITMAPINFO info;
    memset(&info, 0, sizeof(info));
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    HDC hdc = GetDC(state->hwnd);
    if (!hdc) return;
    StretchDIBits(hdc, 0, 0, width, height, 0, 0, width, height,
                  dst, &info, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(state->hwnd, hdc);
}

static RenderDevice *win32_create_render_device(void *raw) {
    Win32PlatformState *state = raw;
    if (!state || !state->initialized) return NULL;
    if (state->render_device) return state->render_device;
    RenderDevice *device = render_device_create_software(state->width,
                                                         state->height);
    if (!device) return NULL;
    render_device_software_set_presenter(device, win32_present_surface, state);
    render_device_software_set_cursor_callback(device, win32_cursor_callback,
                                               state);
    state->render_device = device;
    return device;
}

static const PlatformDriver platform_driver_win32 = {
    .name = "win32",
    .create_state = win32_create_state,
    .destroy_state = win32_destroy_state,
    .available = win32_available,
    .init = win32_platform_init,
    .shutdown = win32_platform_shutdown,
    .poll_events = win32_platform_poll_events,
    .wait_events = win32_platform_wait_events,
    .set_text_input_mode = win32_set_text_input_mode,
    .clipboard_get = win32_clipboard_get,
    .clipboard_free = win32_clipboard_free,
    .clipboard_set = win32_clipboard_set,
    .random_bytes = win32_random_bytes,
    .pref_path = win32_pref_path,
    .create_render_device = win32_create_render_device,
};

const PlatformDriver *platform_backend_driver(void) {
    return &platform_driver_win32;
}
