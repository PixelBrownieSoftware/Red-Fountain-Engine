#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "native_runtime_host.h"

#include <stdio.h>

#if defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__) || (defined(__riscv) && __riscv_xlen == 64))

#include "input_manager.h"
#include "io_system.h"
#include "platform_driver.h"
#include "render_driver.h"
#include "renderer_2d.h"
#include "vessel.h"

#include <errno.h>
#include <limits.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

/* Keep in sync with arbiter/real/runtime_native.real host-op constants. */
enum {
    NH_OP_RUNNING = 1,
    NH_OP_REQUEST_QUIT = 2,
    NH_OP_POLL_EVENTS = 3,
    NH_OP_WAIT_EVENTS = 4,
    NH_OP_POLL_FILE_CHANGES = 5,
    NH_OP_CHANGE_PATH = 6,
    NH_OP_WATCH_FILE = 7,
    NH_OP_PLATFORM_NAME = 8,
    NH_OP_RENDER_AVAILABLE = 9,
    NH_OP_RENDER_FRAME_BEGIN = 10,
    NH_OP_RENDER_MODULES = 11,
    NH_OP_RENDER_FRAME_END = 12,
    NH_OP_DISPLAY_WIDTH = 13,
    NH_OP_DISPLAY_HEIGHT = 14,
    NH_OP_DISPLAY_SET_SIZE = 15,
    NH_OP_DRAW_CLEAR = 16,
    NH_OP_DRAW_RECT = 17,
    NH_OP_DRAW_LINE = 18,
    NH_OP_DRAW_TEXT = 19,
    NH_OP_DRAW_PUSH_CLIP = 20,
    NH_OP_DRAW_POP_CLIP = 21,
    NH_OP_DRAW_PUSH_TRANSFORM = 22,
    NH_OP_DRAW_POP_TRANSFORM = 23,
    NH_OP_MEASURE_WIDTH = 24,
    NH_OP_MEASURE_HEIGHT = 25,
    NH_OP_RENDERER_MOUSE_X = 26,
    NH_OP_RENDERER_MOUSE_Y = 27,
    NH_OP_MOUSE_X = 28,
    NH_OP_MOUSE_Y = 29,
    NH_OP_MOUSE_WHEEL_Y = 30,
    NH_OP_KEY_HELD = 31,
    NH_OP_KEY_PRESSED = 32,
    NH_OP_KEY_RELEASED = 33,
    NH_OP_KEY_REPEATED = 34,
    NH_OP_MOUSE_BUTTON_HELD = 35,
    NH_OP_MOUSE_BUTTON_PRESSED = 36,
    NH_OP_MOUSE_BUTTON_RELEASED = 37,
    NH_OP_INPUT_EVENTS_BEGIN = 38,
    NH_OP_INPUT_EVENT_TYPE = 39,
    NH_OP_INPUT_EVENT_A = 40,
    NH_OP_INPUT_EVENT_B = 41,
    NH_OP_INPUT_EVENT_C = 42,
    NH_OP_INPUT_EVENT_TEXT = 43,
    NH_OP_INPUT_TEXT = 44,
    NH_OP_INPUT_TEXT_MODE = 45,
    NH_OP_CLIPBOARD_GET = 46,
    NH_OP_CLIPBOARD_SET = 47,
    NH_OP_DISPLAY_CURSOR = 48,
    NH_OP_LOAD_TEXTURE = 49,
    NH_OP_FREE_TEXTURE = 50,
    NH_OP_DRAW_TEXTURE = 51,
    NH_OP_DRAW_TEXTURE_REGION = 52,
    NH_OP_GRADIENT_ATLAS = 53,
    NH_OP_IMAGE_WIDTH = 54,
    NH_OP_IMAGE_HEIGHT = 55,
    NH_OP_IMAGE_PIXEL_R = 56,
    NH_OP_IMAGE_PIXEL_G = 57,
    NH_OP_IMAGE_PIXEL_B = 58,
    NH_OP_IMAGE_PIXEL_A = 59,
    NH_OP_PLATFORM_INIT = 60,
    NH_OP_PALETTE_CLEAR = 61,
    NH_OP_PALETTE_ADD = 62,
    NH_OP_LOAD_PALETTE_TEXTURE = 63,
    NH_OP_VESSEL_CONFIGURE = 64,
    NH_OP_VESSEL_SAVE = 65,
    NH_OP_VESSEL_LOAD = 66,
    NH_OP_VESSEL_LOAD_DATA = 67,
    NH_OP_VESSEL_PATH = 68,
    NH_OP_VESSEL_DIRECTORY = 69,
    NH_OP_FILE_APPEND = 70
};

#define NH_HOST_OP_EXIT_OK 100
#define NH_HOST_OP_EXIT_FAIL 101
#define NH_MAX_CHANGES 64
#define NH_STRING_BUFFER_SIZE 65536
#define NH_SCRATCH_ARGS 256
#define NH_MAGIC1 UINT64_C(0x5245464e41544956)
#define NH_MAGIC2 (~NH_MAGIC1)

typedef struct {
    uint64_t host_call;
    uint64_t argc;
    uint64_t argv;
    uint64_t envp;
} NativeRuntimeBoot;

typedef struct {
    uint64_t ptr;
    uint64_t len;
} NativeHostString;

typedef struct {
    Platform *platform;
    RenderDevice *render;
    InputState input;
    IOSystem io;
    bool running;
    bool input_initialized;
    bool io_initialized;
    int exit_status;
    jmp_buf exit_env;
    char changes[NH_MAX_CHANGES][512];
    int change_count;
    InputEvent events[INPUT_EVENT_CAPACITY];
    uint32_t event_count;
    char string_buffer[NH_STRING_BUFFER_SIZE];
    NativeHostString string_result;
    int image_width;
    int image_height;
    uint8_t pixel[4];
    RenderColorSwap palette_swaps[64];
    unsigned int palette_swap_count;
    char vessel_project_id[128];
    int vessel_save_schema;
    char *vessel_loaded;
    size_t vessel_loaded_len;
    NativeHostString vessel_result;
} NativeRuntimeHost;

static NativeRuntimeHost *g_native_host = NULL;

extern long reden_native_call(void *entry, NativeRuntimeBoot *boot);

#if defined(__x86_64__)
__asm__(
    ".text\n"
    ".globl reden_native_call\n"
    ".type reden_native_call, @function\n"
    "reden_native_call:\n"
    "push %rbp\n"
    "push %rbx\n"
    "push %r12\n"
    "push %r13\n"
    "push %r14\n"
    "push %r15\n"
    "mov %rdi, %rax\n"
    "mov %rsi, %rdi\n"
    "movabs $0x5245464e41544956, %r10\n"
    "movabs $0xadbab9b1beabb6a9, %r11\n"
    "call *%rax\n"
    "pop %r15\n"
    "pop %r14\n"
    "pop %r13\n"
    "pop %r12\n"
    "pop %rbx\n"
    "pop %rbp\n"
    "ret\n"
    ".size reden_native_call, .-reden_native_call\n");
#elif defined(__aarch64__)
__asm__(
    ".text\n"
    ".globl reden_native_call\n"
    "reden_native_call:\n"
    "stp x29, x30, [sp, #-16]!\n"
    "mov x9, x0\n"
    "mov x0, x1\n"
    "movz x10, #0x4956\n"
    "movk x10, #0x4154, lsl #16\n"
    "movk x10, #0x464e, lsl #32\n"
    "movk x10, #0x5245, lsl #48\n"
    "movz x11, #0xb6a9\n"
    "movk x11, #0xbeab, lsl #16\n"
    "movk x11, #0xb9b1, lsl #32\n"
    "movk x11, #0xadba, lsl #48\n"
    "blr x9\n"
    "ldp x29, x30, [sp], #16\n"
    "ret\n");
#elif defined(__riscv) && __riscv_xlen == 64
__asm__(
    ".text\n"
    ".globl reden_native_call\n"
    ".type reden_native_call, @function\n"
    "reden_native_call:\n"
    "addi sp, sp, -256\n"
    "sd gp, 0(sp)\n"
    "sd tp, 8(sp)\n"
    "sd ra, 16(sp)\n"
    "sd s0, 24(sp)\n"
    "sd s1, 32(sp)\n"
    "sd s2, 40(sp)\n"
    "sd s3, 48(sp)\n"
    "sd s4, 56(sp)\n"
    "sd s5, 64(sp)\n"
    "sd s6, 72(sp)\n"
    "sd s7, 80(sp)\n"
    "sd s8, 88(sp)\n"
    "sd s9, 96(sp)\n"
    "sd s10, 104(sp)\n"
    "sd s11, 112(sp)\n"
    "fsd f8, 120(sp)\n"
    "fsd f9, 128(sp)\n"
    "fsd f18, 136(sp)\n"
    "fsd f19, 144(sp)\n"
    "fsd f20, 152(sp)\n"
    "fsd f21, 160(sp)\n"
    "fsd f22, 168(sp)\n"
    "fsd f23, 176(sp)\n"
    "fsd f24, 184(sp)\n"
    "fsd f25, 192(sp)\n"
    "fsd f26, 200(sp)\n"
    "fsd f27, 208(sp)\n"
    "mv t0, a0\n"
    "mv a0, a1\n"
    "li t1, 0x5245464e41544956\n"
    "li t2, 0xadbab9b1beabb6a9\n"
    "mv x20, t1\n"
    "mv x21, t2\n"
    "jalr ra, t0, 0\n"
    "fld f8, 120(sp)\n"
    "fld f9, 128(sp)\n"
    "fld f18, 136(sp)\n"
    "fld f19, 144(sp)\n"
    "fld f20, 152(sp)\n"
    "fld f21, 160(sp)\n"
    "fld f22, 168(sp)\n"
    "fld f23, 176(sp)\n"
    "fld f24, 184(sp)\n"
    "fld f25, 192(sp)\n"
    "fld f26, 200(sp)\n"
    "fld f27, 208(sp)\n"
    "ld s11, 112(sp)\n"
    "ld s10, 104(sp)\n"
    "ld s9, 96(sp)\n"
    "ld s8, 88(sp)\n"
    "ld s7, 80(sp)\n"
    "ld s6, 72(sp)\n"
    "ld s5, 64(sp)\n"
    "ld s4, 56(sp)\n"
    "ld s3, 48(sp)\n"
    "ld s2, 40(sp)\n"
    "ld s1, 32(sp)\n"
    "ld s0, 24(sp)\n"
    "ld ra, 16(sp)\n"
    "ld tp, 8(sp)\n"
    "ld gp, 0(sp)\n"
    "addi sp, sp, 256\n"
    "ret\n"
    ".size reden_native_call, .-reden_native_call\n");
#endif

#ifndef REDEN_PLATFORM_HOST_TARGET
#define REDEN_PLATFORM_HOST_TARGET ""
#endif
#ifndef REDEN_PLATFORM_HOST_CAPABILITIES
#define REDEN_PLATFORM_HOST_CAPABILITIES 63u
#endif

static uint32_t nh_rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

static void nh_sha256_block(uint32_t state[8], const unsigned char block[64]) {
    static const uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
        0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
        0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
        0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
        0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
        0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
        0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
        0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
        0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) |
               (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = nh_rotr32(w[i - 15], 7) ^ nh_rotr32(w[i - 15], 18) ^
                      (w[i - 15] >> 3);
        uint32_t s1 = nh_rotr32(w[i - 2], 17) ^ nh_rotr32(w[i - 2], 19) ^
                      (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t s1 = nh_rotr32(e, 6) ^ nh_rotr32(e, 11) ^ nh_rotr32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + s1 + ch + k[i] + w[i];
        uint32_t s0 = nh_rotr32(a, 2) ^ nh_rotr32(a, 13) ^ nh_rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

static void nh_sha256(const unsigned char *data, size_t length,
                      unsigned char out[32]) {
    uint32_t state[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    size_t offset = 0;
    while (length - offset >= 64) {
        nh_sha256_block(state, data + offset);
        offset += 64;
    }
    unsigned char tail[128];
    memset(tail, 0, sizeof(tail));
    size_t remain = length - offset;
    if (remain > 0) memcpy(tail, data + offset, remain);
    tail[remain] = 0x80;
    size_t total = (remain < 56) ? 64 : 128;
    uint64_t bits = (uint64_t)length * 8u;
    for (int i = 0; i < 8; i++)
        tail[total - 1 - (size_t)i] = (unsigned char)(bits >> (i * 8));
    nh_sha256_block(state, tail);
    if (total == 128) nh_sha256_block(state, tail + 64);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (unsigned char)(state[i] >> 24);
        out[i * 4 + 1] = (unsigned char)(state[i] >> 16);
        out[i * 4 + 2] = (unsigned char)(state[i] >> 8);
        out[i * 4 + 3] = (unsigned char)state[i];
    }
}

static uint16_t nh_u16le(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t nh_u32le(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t nh_u64le(const unsigned char *p) {
    return (uint64_t)nh_u32le(p) | ((uint64_t)nh_u32le(p + 4) << 32);
}

static bool native_unpack_rfep(const unsigned char *data, size_t size,
                               const char *path, unsigned char **out_payload,
                               size_t *out_length) {
    if (size < 64 || memcmp(data, "RFEP", 4) != 0) {
        fprintf(stderr, "[NATIVE] Invalid RFEP payload envelope: %s\n", path);
        return false;
    }
    uint16_t format = nh_u16le(data + 4);
    uint16_t min_abi = nh_u16le(data + 6);
    uint16_t max_abi = nh_u16le(data + 8);
    uint16_t flags = nh_u16le(data + 10);
    uint32_t caps = nh_u32le(data + 12);
    uint64_t payload_len64 = nh_u64le(data + 16);
    uint16_t target_len = nh_u16le(data + 24);
    uint16_t host_id_len = nh_u16le(data + 26);
    uint32_t reserved = nh_u32le(data + 28);
    size_t host_hash_bytes = (flags & 1u) ? 32u : 0u;
    if (format != 1 || min_abi > 1 || max_abi < 1 || reserved != 0 ||
        (flags & ~1u) != 0 || target_len > 4096 || host_id_len > 4096) {
        fprintf(stderr, "[NATIVE] Unsupported RFEP payload header: %s\n", path);
        return false;
    }
    size_t header_size = 32u + (size_t)target_len + (size_t)host_id_len +
                         32u + host_hash_bytes + 32u;
    if (header_size > size || payload_len64 > (uint64_t)(size - header_size)) {
        fprintf(stderr, "[NATIVE] Truncated RFEP payload envelope: %s\n", path);
        return false;
    }
    size_t payload_len = (size_t)payload_len64;
    const unsigned char *target = data + 32;
    const unsigned char *host_id = target + target_len;
    const unsigned char *payload_sha = host_id + host_id_len;
    const unsigned char *header_sha =
        payload_sha + 32u + host_hash_bytes;
    unsigned char digest[32];
    nh_sha256(data, header_size - 32u, digest);
    if (memcmp(digest, header_sha, 32) != 0) {
        fprintf(stderr, "[NATIVE] RFEP header checksum mismatch: %s\n", path);
        return false;
    }
    const unsigned char *payload = data + header_size;
    nh_sha256(payload, payload_len, digest);
    if (memcmp(digest, payload_sha, 32) != 0) {
        fprintf(stderr, "[NATIVE] RFEP payload checksum mismatch: %s\n", path);
        return false;
    }
    const char *expected_target = REDEN_PLATFORM_HOST_TARGET;
    if (expected_target && *expected_target) {
        size_t expected_len = strlen(expected_target);
        if ((size_t)target_len != expected_len ||
            memcmp(target, expected_target, expected_len) != 0) {
            fprintf(stderr, "[NATIVE] RFEP target mismatch: %s\n", path);
            return false;
        }
    }
    if (((uint32_t)REDEN_PLATFORM_HOST_CAPABILITIES & caps) != caps) {
        fprintf(stderr, "[NATIVE] RFEP capabilities not supported: %s\n", path);
        return false;
    }
    if (host_hash_bytes && host_id_len > 0) {
        static const char host_name[] = "red-fountain-platform-host";
        if ((size_t)host_id_len != sizeof(host_name) - 1 ||
            memcmp(host_id, host_name, sizeof(host_name) - 1) != 0) {
            fprintf(stderr, "[NATIVE] RFEP host id mismatch: %s\n", path);
            return false;
        }
    }
    unsigned char *copy = malloc(payload_len ? payload_len : 1);
    if (!copy) return false;
    if (payload_len) memcpy(copy, payload, payload_len);
    *out_payload = copy;
    *out_length = payload_len;
    return true;
}

static double native_arg_double(const uint64_t *args, uint64_t argc, uint64_t index) {
    if (!args || index >= argc) return 0.0;
    double value;
    memcpy(&value, &args[index], sizeof(value));
    return value;
}

static int native_arg_int(const uint64_t *args, uint64_t argc, uint64_t index) {
    double value = native_arg_double(args, argc, index);
    if (value > (double)INT_MAX) return INT_MAX;
    if (value < (double)INT_MIN) return INT_MIN;
    return (int)value;
}

static bool native_arg_bool(const uint64_t *args, uint64_t argc, uint64_t index) {
    return args && index < argc && args[index] != 0;
}

static const char *native_arg_string(const uint64_t *args, uint64_t argc,
                                     uint64_t index) {
    if (!args || index >= argc || !args[index]) return "";
    return (const char *)(uintptr_t)args[index];
}

static uint64_t native_double_bits(double value) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint64_t native_string_result(const char *text, size_t length) {
    NativeRuntimeHost *host = g_native_host;
    if (!host || !text) return 0;
    if (length >= sizeof(host->string_buffer))
        length = sizeof(host->string_buffer) - 1;
    memcpy(host->string_buffer, text, length);
    host->string_buffer[length] = '\0';
    host->string_result.ptr = (uint64_t)(uintptr_t)host->string_buffer;
    host->string_result.len = (uint64_t)length;
    return (uint64_t)(uintptr_t)&host->string_result;
}

static uint8_t native_u8(double value) {
    if (value < 0) return 0;
    if (value > 255) return 255;
    return (uint8_t)value;
}

static uint64_t native_host_dispatch(uint64_t op, const uint64_t *args,
                                     uint64_t argc) {
    NativeRuntimeHost *host = g_native_host;
    if (!host) return 0;
    switch (op) {
        case NH_OP_RUNNING:
            return host->running ? 1 : 0;
        case NH_OP_REQUEST_QUIT:
            host->running = false;
            return 1;
        case NH_OP_POLL_EVENTS:
            return host->platform &&
                   platform_poll_events(host->platform, &host->input) ? 1 : 0;
        case NH_OP_WAIT_EVENTS: {
            int timeout = native_arg_int(args, argc, 0);
            if (timeout < 0) timeout = 0;
            if (timeout > 600000) timeout = 600000;
            return host->platform &&
                   platform_wait_events(host->platform, &host->input,
                                        (uint32_t)timeout) ? 1 : 0;
        }
        case NH_OP_POLL_FILE_CHANGES: {
            if (!host->io_initialized) return 0;
            io_poll_changes(&host->io);
            host->change_count = 0;
            for (uint32_t i = 0; i < host->io.watched_count; i++) {
                WatchedFile *watched = &host->io.watched_files[i];
                if (!watched->is_dirty) continue;
                watched->is_dirty = false;
                const char *path = watched->path;
                if (path[0] == '.' && path[1] == '/') path += 2;
                if (host->change_count >= NH_MAX_CHANGES) continue;
                snprintf(host->changes[host->change_count],
                         sizeof(host->changes[0]), "%s", path);
                host->change_count++;
            }
            return (uint64_t)host->change_count;
        }
        case NH_OP_CHANGE_PATH: {
            int index = native_arg_int(args, argc, 0);
            if (index < 0 || index >= host->change_count) return 0;
            const char *path = host->changes[index];
            return native_string_result(path, strlen(path));
        }
        case NH_OP_WATCH_FILE: {
            if (!host->io_initialized) return 0;
            const char *path = native_arg_string(args, argc, 0);
            return io_watch_file(&host->io, path) ? 1 : 0;
        }
        case NH_OP_PLATFORM_NAME: {
            const char *name = platform_driver_name(host->platform);
            return native_string_result(name, strlen(name));
        }
        case NH_OP_RENDER_AVAILABLE:
            return host->render && render_device_available(host->render) ? 1 : 0;
        case NH_OP_RENDER_FRAME_BEGIN:
            if (!host->render) return 0;
            render_device_begin_frame(host->render);
            render_device_clear(host->render, 20, 24, 32, 255);
            return 1;
        case NH_OP_RENDER_MODULES:
            return host->render ? 1 : 0;
        case NH_OP_RENDER_FRAME_END:
            if (!host->render) return 0;
            render_device_end_frame(host->render);
            render_device_present(host->render);
            return 1;
        case NH_OP_DISPLAY_WIDTH: {
            int width = 0, height = 0;
            if (host->render) render_device_get_size(host->render, &width, &height);
            return (uint64_t)width;
        }
        case NH_OP_DISPLAY_HEIGHT: {
            int width = 0, height = 0;
            if (host->render) render_device_get_size(host->render, &width, &height);
            return (uint64_t)height;
        }
        case NH_OP_DISPLAY_SET_SIZE: {
            if (!host->render) return 0;
            int width = native_arg_int(args, argc, 0);
            int height = native_arg_int(args, argc, 1);
            return render_device_set_size(host->render, width, height) ? 1 : 0;
        }
        case NH_OP_DRAW_CLEAR:
            if (!host->render) return 0;
            return render_device_clear(host->render,
                native_u8(native_arg_double(args, argc, 0)),
                native_u8(native_arg_double(args, argc, 1)),
                native_u8(native_arg_double(args, argc, 2)),
                native_u8(native_arg_double(args, argc, 3))) ? 1 : 0;
        case NH_OP_DRAW_RECT:
            if (!host->render) return 0;
            return render_device_draw_rect(host->render,
                (float)native_arg_double(args, argc, 0),
                (float)native_arg_double(args, argc, 1),
                (float)native_arg_double(args, argc, 2),
                (float)native_arg_double(args, argc, 3),
                native_u8(native_arg_double(args, argc, 4)),
                native_u8(native_arg_double(args, argc, 5)),
                native_u8(native_arg_double(args, argc, 6)),
                native_u8(native_arg_double(args, argc, 7)),
                native_arg_bool(args, argc, 8)) ? 1 : 0;
        case NH_OP_DRAW_LINE:
            if (!host->render) return 0;
            return render_device_draw_line(host->render,
                (float)native_arg_double(args, argc, 0),
                (float)native_arg_double(args, argc, 1),
                (float)native_arg_double(args, argc, 2),
                (float)native_arg_double(args, argc, 3),
                (float)native_arg_double(args, argc, 8),
                native_u8(native_arg_double(args, argc, 4)),
                native_u8(native_arg_double(args, argc, 5)),
                native_u8(native_arg_double(args, argc, 6)),
                native_u8(native_arg_double(args, argc, 7))) ? 1 : 0;
        case NH_OP_DRAW_TEXT:
            if (!host->render) return 0;
            return render_device_draw_text(host->render,
                native_arg_string(args, argc, 0),
                (float)native_arg_double(args, argc, 1),
                (float)native_arg_double(args, argc, 2),
                native_u8(native_arg_double(args, argc, 3)),
                native_u8(native_arg_double(args, argc, 4)),
                native_u8(native_arg_double(args, argc, 5)),
                native_u8(native_arg_double(args, argc, 6)),
                (float)native_arg_double(args, argc, 7)) ? 1 : 0;
        case NH_OP_DRAW_PUSH_CLIP:
            if (!host->render) return 0;
            return render_device_push_clip(host->render,
                (float)native_arg_double(args, argc, 0),
                (float)native_arg_double(args, argc, 1),
                (float)native_arg_double(args, argc, 2),
                (float)native_arg_double(args, argc, 3)) ? 1 : 0;
        case NH_OP_DRAW_POP_CLIP:
            if (!host->render) return 0;
            return render_device_pop_clip(host->render) ? 1 : 0;
        case NH_OP_DRAW_PUSH_TRANSFORM:
            if (!host->render) return 0;
            return render_device_push_transform(host->render,
                (float)native_arg_double(args, argc, 0),
                (float)native_arg_double(args, argc, 1),
                (float)native_arg_double(args, argc, 2),
                (argc > 3 ? (float)native_arg_double(args, argc, 3) : 1.0f),
                (argc > 4 ? (float)native_arg_double(args, argc, 4) : 1.0f)) ? 1 : 0;
        case NH_OP_DRAW_POP_TRANSFORM:
            if (!host->render) return 0;
            return render_device_pop_transform(host->render) ? 1 : 0;
        case NH_OP_MEASURE_WIDTH: {
            float width = 0, height = 0;
            if (host->render) {
                render_device_measure_text(host->render,
                    native_arg_string(args, argc, 0),
                    (float)native_arg_double(args, argc, 1), &width, &height);
            }
            return native_double_bits((double)width);
        }
        case NH_OP_MEASURE_HEIGHT: {
            float width = 0, height = 0;
            if (host->render) {
                render_device_measure_text(host->render,
                    native_arg_string(args, argc, 0),
                    (float)native_arg_double(args, argc, 1), &width, &height);
            }
            return native_double_bits((double)height);
        }
        case NH_OP_RENDERER_MOUSE_X:
        case NH_OP_RENDERER_MOUSE_Y: {
            int mx = 0, my = 0;
            if (host->render) render_device_mouse_pos(host->render, &mx, &my);
            return (uint64_t)(op == NH_OP_RENDERER_MOUSE_X ? mx : my);
        }
        case NH_OP_MOUSE_X:
            return (uint64_t)(int64_t)input_mouse_x(&host->input);
        case NH_OP_MOUSE_Y:
            return (uint64_t)(int64_t)input_mouse_y(&host->input);
        case NH_OP_MOUSE_WHEEL_Y:
            return (uint64_t)(int64_t)host->input.mouse.wheel_y;
        case NH_OP_KEY_HELD:
            return input_key_held(&host->input,
                (KeyCode)native_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_KEY_PRESSED:
            return input_key_pressed(&host->input,
                (KeyCode)native_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_KEY_RELEASED:
            return input_key_released(&host->input,
                (KeyCode)native_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_KEY_REPEATED: {
            int code = native_arg_int(args, argc, 0);
            if (code < 0 || code >= KEY_COUNT) return 0;
            return host->input.keys_repeated[code] ? 1 : 0;
        }
        case NH_OP_MOUSE_BUTTON_HELD:
            return input_mouse_button_held(&host->input,
                (MouseButton)native_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_MOUSE_BUTTON_PRESSED:
            return input_mouse_button_pressed(&host->input,
                (MouseButton)native_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_MOUSE_BUTTON_RELEASED:
            return input_mouse_button_released(&host->input,
                (MouseButton)native_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_INPUT_EVENTS_BEGIN:
            host->event_count = input_take_events(&host->input, host->events,
                                                  INPUT_EVENT_CAPACITY);
            return (uint64_t)host->event_count;
        case NH_OP_INPUT_EVENT_TYPE: {
            int index = native_arg_int(args, argc, 0);
            if (index < 0 || (uint64_t)index >= host->event_count) return 0;
            return (uint64_t)host->events[index].type;
        }
        case NH_OP_INPUT_EVENT_A:
        case NH_OP_INPUT_EVENT_B:
        case NH_OP_INPUT_EVENT_C: {
            int index = native_arg_int(args, argc, 0);
            if (index < 0 || (uint64_t)index >= host->event_count) return 0;
            const InputEvent *event = &host->events[index];
            int value = op == NH_OP_INPUT_EVENT_A ? event->a :
                        op == NH_OP_INPUT_EVENT_B ? event->b : event->c;
            return (uint64_t)(int64_t)value;
        }
        case NH_OP_INPUT_EVENT_TEXT: {
            int index = native_arg_int(args, argc, 0);
            if (index < 0 || (uint64_t)index >= host->event_count) return 0;
            const char *text = host->events[index].text;
            return native_string_result(text, strlen(text));
        }
        case NH_OP_INPUT_TEXT:
            return native_string_result(host->input.text_input,
                                        strlen(host->input.text_input));
        case NH_OP_INPUT_TEXT_MODE:
            if (!host->platform) return 0;
            return platform_set_text_input_mode(host->platform,
                native_arg_bool(args, argc, 0)) ? 1 : 0;
        case NH_OP_CLIPBOARD_GET: {
            if (!host->platform) return 0;
            char *text = platform_clipboard_get(host->platform);
            if (!text) return 0;
            uint64_t result = native_string_result(text, strlen(text));
            platform_clipboard_free(host->platform, text);
            return result;
        }
        case NH_OP_CLIPBOARD_SET: {
            if (!host->platform) return 0;
            return platform_clipboard_set(host->platform,
                native_arg_string(args, argc, 0)) ? 1 : 0;
        }
        case NH_OP_DISPLAY_CURSOR: {
            if (!host->render) return 0;
            const char *name = native_arg_string(args, argc, 0);
            int cursor;
            if (strcmp(name, "default") == 0) cursor = 0;
            else if (strcmp(name, "ew-resize") == 0 || strcmp(name, "resize-ew") == 0)
                cursor = 1;
            else if (strcmp(name, "ns-resize") == 0 || strcmp(name, "resize-ns") == 0)
                cursor = 2;
            else if (strcmp(name, "nwse-resize") == 0 || strcmp(name, "resize-nwse") == 0)
                cursor = 3;
            else if (strcmp(name, "nesw-resize") == 0 || strcmp(name, "resize-nesw") == 0)
                cursor = 4;
            else if (strcmp(name, "move") == 0) cursor = 5;
            else return 0;
            return render_device_set_cursor(host->render, cursor) ? 1 : 0;
        }
        case NH_OP_LOAD_TEXTURE: {
            if (!host->render) return 0;
            return (uint64_t)render_device_load_texture(host->render,
                native_arg_string(args, argc, 0));
        }
        case NH_OP_FREE_TEXTURE: {
            if (!host->render) return 0;
            render_device_free_texture(host->render,
                (uint32_t)native_arg_int(args, argc, 0));
            return 1;
        }
        case NH_OP_DRAW_TEXTURE: {
            if (!host->render) return 0;
            uint32_t texture = (uint32_t)native_arg_int(args, argc, 0);
            if (!render_device_texture_valid(host->render, texture)) return 0;
            return render_device_draw_texture(host->render, texture,
                (float)native_arg_double(args, argc, 1),
                (float)native_arg_double(args, argc, 2),
                (float)native_arg_double(args, argc, 3),
                (float)native_arg_double(args, argc, 4),
                (float)native_arg_double(args, argc, 5),
                (argc > 6 ? (float)native_arg_double(args, argc, 6) : 1.0f),
                (argc > 7 ? (float)native_arg_double(args, argc, 7) : 1.0f)) ? 1 : 0;
        }
        case NH_OP_DRAW_TEXTURE_REGION: {
            if (!host->render) return 0;
            if (argc < 9) return 0;
            uint32_t texture = (uint32_t)native_arg_int(args, argc, 0);
            int tw = 0, th = 0;
            double sx = native_arg_double(args, argc, 1);
            double sy = native_arg_double(args, argc, 2);
            double sw = native_arg_double(args, argc, 3);
            double sh = native_arg_double(args, argc, 4);
            if (!render_device_texture_valid(host->render, texture) ||
                !render_device_texture_size(host->render, texture, &tw, &th))
                return 0;
            if (sx < 0 || sy < 0 || sw <= 0 || sh <= 0 ||
                sx + sw > (double)tw || sy + sh > (double)th)
                return 0;
            bool flip_x = argc > 9 && native_arg_bool(args, argc, 9);
            bool flip_y = argc > 10 && native_arg_bool(args, argc, 10);
            float rotation = argc > 11 ?
                (float)native_arg_double(args, argc, 11) : 0.0f;
            return render_device_draw_texture_region(host->render, texture,
                (float)sx, (float)sy, (float)sw, (float)sh,
                (float)native_arg_double(args, argc, 5),
                (float)native_arg_double(args, argc, 6),
                (float)native_arg_double(args, argc, 7),
                (float)native_arg_double(args, argc, 8),
                flip_x, flip_y, rotation) ? 1 : 0;
        }
        case NH_OP_GRADIENT_ATLAS:
            if (!host->render) return 0;
            return (uint64_t)render_device_gradient_atlas(host->render);
        case NH_OP_IMAGE_WIDTH:
        case NH_OP_IMAGE_HEIGHT: {
            if (op == NH_OP_IMAGE_WIDTH) {
                const char *path = native_arg_string(args, argc, 0);
                host->image_width = 0;
                host->image_height = 0;
                if (!renderer_2d_image_size(path, &host->image_width,
                                            &host->image_height)) {
                    host->image_width = -1;
                    host->image_height = -1;
                }
                return (uint64_t)(int64_t)host->image_width;
            }
            return (uint64_t)(int64_t)host->image_height;
        }
        case NH_OP_IMAGE_PIXEL_R:
        case NH_OP_IMAGE_PIXEL_G:
        case NH_OP_IMAGE_PIXEL_B:
        case NH_OP_IMAGE_PIXEL_A: {
            const char *path = native_arg_string(args, argc, 0);
            int x = native_arg_int(args, argc, 1);
            int y = native_arg_int(args, argc, 2);
            if (!renderer_2d_image_pixel(path, x, y, host->pixel)) return 0;
            int channel = op == NH_OP_IMAGE_PIXEL_R ? 0 :
                          op == NH_OP_IMAGE_PIXEL_G ? 1 :
                          op == NH_OP_IMAGE_PIXEL_B ? 2 : 3;
            return (uint64_t)host->pixel[channel];
        }
        case NH_OP_PLATFORM_INIT: {
            if (!host->platform) return 0;
            if (!platform_initialized(host->platform)) {
                int width = native_arg_int(args, argc, 0);
                int height = native_arg_int(args, argc, 1);
                const char *title = native_arg_string(args, argc, 2);
                if (width <= 0 || height <= 0) return 0;
                if (!platform_init(host->platform, width, height,
                                   title && *title ? title : "RedenFountain"))
                    return 0;
            }
            if (!host->render) {
                host->render = platform_create_render_device(host->platform);
                if (!host->render) return 0;
            }
            return 1;
        }
        case NH_OP_PALETTE_CLEAR:
            host->palette_swap_count = 0;
            return 1;
        case NH_OP_PALETTE_ADD: {
            if (host->palette_swap_count >= 64) return 0;
            int values[6];
            for (int i = 0; i < 6; i++) {
                values[i] = native_arg_int(args, argc, (uint64_t)i);
                if (values[i] < 0 || values[i] > 255) return 0;
            }
            RenderColorSwap *swap = &host->palette_swaps[host->palette_swap_count++];
            for (int i = 0; i < 3; i++) {
                swap->from[i] = (uint8_t)values[i];
                swap->to[i] = (uint8_t)values[i + 3];
            }
            return 1;
        }
        case NH_OP_LOAD_PALETTE_TEXTURE: {
            if (!host->render) return 0;
            return (uint64_t)render_device_load_palette_texture(
                host->render, native_arg_string(args, argc, 0),
                host->palette_swaps, host->palette_swap_count);
        }
        case NH_OP_VESSEL_CONFIGURE: {
            const char *id = native_arg_string(args, argc, 0);
            snprintf(host->vessel_project_id, sizeof(host->vessel_project_id),
                     "%s", id);
            host->vessel_save_schema = native_arg_int(args, argc, 1);
            if (host->vessel_save_schema <= 0) host->vessel_save_schema = 1;
            return 1;
        }
        case NH_OP_VESSEL_SAVE: {
            const char *slot = native_arg_string(args, argc, 0);
            const char *data = native_arg_string(args, argc, 1);
            VesselStore store;
            store.platform = host->platform;
            store.project_id = host->vessel_project_id;
            store.save_schema = host->vessel_save_schema;
            return vessel_store_save(&store, slot, data, strlen(data)) ? 1 : 0;
        }
        case NH_OP_VESSEL_LOAD: {
            const char *slot = native_arg_string(args, argc, 0);
            if (host->vessel_loaded) {
                memset(host->vessel_loaded, 0, host->vessel_loaded_len);
                free(host->vessel_loaded);
                host->vessel_loaded = NULL;
                host->vessel_loaded_len = 0;
            }
            VesselStore store;
            store.platform = host->platform;
            store.project_id = host->vessel_project_id;
            store.save_schema = host->vessel_save_schema;
            char *plain = NULL;
            size_t length = 0;
            bool missing = false;
            int rc = vessel_store_load(&store, slot, &plain, &length, &missing);
            if (rc > 0 && missing) return 0;
            if (rc != 0) return 2;
            host->vessel_loaded = plain;
            host->vessel_loaded_len = length;
            return 1;
        }
        case NH_OP_VESSEL_LOAD_DATA: {
            if (!host->vessel_loaded) return 0;
            host->vessel_result.ptr = (uint64_t)(uintptr_t)host->vessel_loaded;
            host->vessel_result.len = (uint64_t)host->vessel_loaded_len;
            return (uint64_t)(uintptr_t)&host->vessel_result;
        }
        case NH_OP_VESSEL_PATH: {
            char path[2048];
            VesselStore store;
            store.platform = host->platform;
            store.project_id = host->vessel_project_id;
            store.save_schema = host->vessel_save_schema;
            if (!vessel_store_path(&store, native_arg_string(args, argc, 0),
                                   path, sizeof(path)))
                return 0;
            return native_string_result(path, strlen(path));
        }
        case NH_OP_FILE_APPEND: {
            const char *path = native_arg_string(args, argc, 0);
            const char *text = native_arg_string(args, argc, 1);
            if (!path || !*path) return 0;
            FILE *file = fopen(path, "ab");
            if (!file) return 0;
            size_t length = strlen(text);
            bool ok = length == 0 || fwrite(text, 1, length, file) == length;
            if (fclose(file) != 0) ok = false;
            return ok ? 1 : 0;
        }
        case NH_OP_VESSEL_DIRECTORY: {
            char dir[2048];
            VesselStore store;
            store.platform = host->platform;
            store.project_id = host->vessel_project_id;
            store.save_schema = host->vessel_save_schema;
            if (!vessel_store_directory(&store, dir, sizeof(dir))) return 0;
            return native_string_result(dir, strlen(dir));
        }
        case NH_HOST_OP_EXIT_OK:
            host->exit_status = 0;
            longjmp(host->exit_env, 1);
            return 0;
        case NH_HOST_OP_EXIT_FAIL:
            host->exit_status = 1;
            longjmp(host->exit_env, 1);
            return 0;
        default:
            fprintf(stderr, "[NATIVE] Unknown host op %llu\n",
                    (unsigned long long)op);
            return 0;
    }
}

static bool native_read_file(const char *path, unsigned char **out, size_t *out_size) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return false; }
    long length = ftell(file);
    if (length < 0 || (unsigned long)length > SIZE_MAX) {
        fclose(file);
        return false;
    }
    if (fseek(file, 0, SEEK_SET) != 0) { fclose(file); return false; }
    unsigned char *data = malloc((size_t)length);
    if (!data && length > 0) { fclose(file); return false; }
    size_t read = length > 0 ? fread(data, 1, (size_t)length, file) : 0;
    fclose(file);
    if (read != (size_t)length) { free(data); return false; }
    *out = data;
    *out_size = (size_t)length;
    return true;
}

static bool native_executable_dir(char *out, size_t out_size, const char *argv0) {
    char exe[PATH_MAX];
    ssize_t length = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (length > 0) {
        exe[length] = '\0';
        char *slash = strrchr(exe, '/');
        if (slash) {
            *slash = '\0';
            if (snprintf(out, out_size, "%s", exe) < (int)out_size) return true;
        }
    }
    if (argv0 && *argv0) {
        const char *slash = strrchr(argv0, '/');
        if (slash) {
            size_t length0 = (size_t)(slash - argv0);
            if (length0 == 0) length0 = 1;
            if (length0 < out_size) {
                memcpy(out, argv0, length0);
                out[length0] = '\0';
                return true;
            }
        }
    }
    return false;
}

static bool native_locate_image(char *out, size_t out_size, const char *argv0) {
    const char *override = getenv("REDEN_NATIVE_RUNTIME");
    if (override && *override) {
        if (snprintf(out, out_size, "%s", override) >= (int)out_size) return false;
        return access(out, R_OK) == 0;
    }
    if (native_executable_dir(out, out_size, argv0)) {
        size_t used = strlen(out);
        if (snprintf(out + used, out_size - used, "/payload.rfep") <
                (int)(out_size - used) && access(out, R_OK) == 0)
            return true;
        if (snprintf(out + used, out_size - used, "/bin/real-runtime-native") <
                (int)(out_size - used) && access(out, R_OK) == 0)
            return true;
    }
    if (snprintf(out, out_size, "build/linux-headless-release/bin/real-runtime-native") <
        (int)out_size && access(out, R_OK) == 0)
        return true;
    if (snprintf(out, out_size, "payload.rfep") < (int)out_size &&
        access(out, R_OK) == 0)
        return true;
    return false;
}

static bool native_watch_project(NativeRuntimeHost *host, const char *game_file) {
    if (!host || !game_file || !*game_file) return false;
    io_watch_file(&host->io, game_file);
    /* For a single-file project, the file itself is watched. For manifests,
     * watch the manifest and any top-level source strings referenced in its
     * (files ...) / (entry ...) fields with a lightweight scan. */
    size_t length = strlen(game_file);
    if (length >= 13 &&
        strcmp(game_file + length - 13, "/manifest.real") == 0) {
        unsigned char *data = NULL;
        size_t data_size = 0;
        if (native_read_file(game_file, &data, &data_size)) {
            char *text = (char *)data;
            char root[PATH_MAX];
            snprintf(root, sizeof(root), "%s", game_file);
            char *slash = strrchr(root, '/');
            if (slash) *slash = '\0';
            else root[0] = '\0';
            /* Collect double-quoted tokens after (files or (entry. */
            const char *p = text;
            const char *end = text + data_size;
            bool enabled = false;
            while (p < end) {
                if (*p == ';') {
                    while (p < end && *p != '\n') p++;
                    continue;
                }
                if (*p == '(') {
                    const char *word = p + 1;
                    while (word < end && (*word == ' ' || *word == '\t' ||
                                          *word == '\n' || *word == '\r')) word++;
                    if ((size_t)(end - word) >= 5 &&
                        (strncmp(word, "files", 5) == 0 ||
                         strncmp(word, "entry", 5) == 0)) {
                        enabled = true;
                    }
                }
                if (*p == '"') {
                    p++;
                    char token[512];
                    size_t used = 0;
                    while (p < end && *p != '"') {
                        if (*p == '\\' && p + 1 < end) p++;
                        if (used + 1 < sizeof(token)) token[used++] = *p;
                        p++;
                    }
                    token[used] = '\0';
                    if (enabled && used > 0) {
                        char path[PATH_MAX];
                        size_t root_len = strlen(root);
                        size_t token_len = strlen(token);
                        if (root_len + token_len + 2 < sizeof(path)) {
                            memcpy(path, root, root_len);
                            size_t used = root_len;
                            if (root_len > 0) path[used++] = '/';
                            memcpy(path + used, token, token_len + 1);
                            io_watch_file(&host->io, path);
                        }
                    }
                }
                if (*p) p++;
            }
            free(data);
        }
    }
    return true;
}

bool native_runtime_supported(void) {
    return true;
}

bool native_runtime_host_run(const char *game_file, const char *project_manifest,
                             const char *argv0) {
    (void)project_manifest;
    setvbuf(stdout, NULL, _IONBF, 0);
    char image_path[PATH_MAX];
    if (!native_locate_image(image_path, sizeof(image_path), argv0)) {
        fprintf(stderr,
                "[NATIVE] Could not find bin/real-runtime-native image (set REDEN_NATIVE_RUNTIME)\n");
        return false;
    }
    unsigned char *file_data = NULL;
    size_t file_size = 0;
    if (!native_read_file(image_path, &file_data, &file_size)) {
        fprintf(stderr, "[NATIVE] Could not read native runtime image: %s\n", image_path);
        free(file_data);
        return false;
    }
    if (file_size >= 4 && memcmp(file_data, "RFEP", 4) == 0) {
        unsigned char *payload = NULL;
        size_t payload_size = 0;
        if (!native_unpack_rfep(file_data, file_size, image_path,
                                &payload, &payload_size)) {
            free(file_data);
            return false;
        }
        free(file_data);
        file_data = payload;
        file_size = payload_size;
    }
    if (file_size < 120 ||
        file_data[0] != 0x7f || file_data[1] != 'E' || file_data[2] != 'L' ||
        file_data[3] != 'F' || file_data[4] != 2 || file_data[5] != 1 ||
#if defined(__aarch64__)
        file_data[18] != 183) {
#elif defined(__riscv) && __riscv_xlen == 64
        file_data[18] != 243) {
#else
        file_data[18] != 62) {
#endif
        fprintf(stderr, "[NATIVE] Invalid native runtime ELF image: %s\n", image_path);
        free(file_data);
        return false;
    }
    uint64_t entry = 0, phoff = 0, vaddr = 0, p_offset = 0, filesz = 0, memsz = 0;
    uint16_t phentsize = 0, phnum = 0;
    memcpy(&entry, file_data + 24, 8);
    memcpy(&phoff, file_data + 32, 8);
    memcpy(&phentsize, file_data + 54, 2);
    memcpy(&phnum, file_data + 56, 2);
    if (phnum != 1 || phoff + phentsize > file_size) {
        fprintf(stderr, "[NATIVE] Unsupported native runtime ELF layout\n");
        free(file_data);
        return false;
    }
    const unsigned char *ph = file_data + phoff;
    uint32_t p_type = 0, p_flags = 0;
    memcpy(&p_type, ph + 0, 4);
    memcpy(&p_flags, ph + 4, 4);
    memcpy(&p_offset, ph + 8, 8);
    memcpy(&vaddr, ph + 16, 8);
    memcpy(&filesz, ph + 32, 8);
    memcpy(&memsz, ph + 40, 8);
    if (p_type != 1 || !(p_flags & 1) || vaddr == 0 || memsz < filesz ||
        p_offset + filesz > file_size || entry < vaddr ||
        entry >= vaddr + memsz) {
        fprintf(stderr, "[NATIVE] Invalid native runtime program header\n");
        free(file_data);
        return false;
    }
    void *mapped = mmap((void *)(uintptr_t)vaddr, (size_t)memsz,
                        PROT_READ | PROT_WRITE | PROT_EXEC,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                        -1, 0);
    if (mapped == MAP_FAILED) {
        fprintf(stderr,
                "[NATIVE] Could not map native runtime at 0x%llx: %s\n",
                (unsigned long long)vaddr, strerror(errno));
        free(file_data);
        return false;
    }
    memcpy(mapped, file_data + p_offset, (size_t)filesz);
    free(file_data);

    NativeRuntimeHost host;
    memset(&host, 0, sizeof(host));
    g_native_host = &host;
    host.running = true;
    host.vessel_save_schema = 1;
    input_init(&host.input);
    host.input_initialized = true;
    io_init(&host.io, ".");
    host.io_initialized = true;
    host.platform = platform_create_default();
    if (!host.platform) {
        fprintf(stderr, "[NATIVE] Could not create platform window backend\n");
        io_shutdown(&host.io);
        input_shutdown(&host.input);
        munmap(mapped, (size_t)memsz);
        g_native_host = NULL;
        return false;
    }
    static const char *bootstrap_watch[] = {
        "examples/config/keybindings.real",
        "examples/lib/global_command.real",
        "examples/lib/redstone_cli.real",
        "red_fountain_pull.real",
        "arbiter/real/runtime.real",
        "arbiter/real/runtime_host.real",
    };
    for (size_t i = 0; i < sizeof(bootstrap_watch) / sizeof(bootstrap_watch[0]); i++)
        io_watch_file(&host.io, bootstrap_watch[i]);
    native_watch_project(&host, game_file);

    static char arg0_storage[PATH_MAX];
    snprintf(arg0_storage, sizeof(arg0_storage), "%s",
             argv0 && *argv0 ? argv0 : "game");
    char *native_argv_storage[3];
    native_argv_storage[0] = arg0_storage;
    native_argv_storage[1] = (char *)game_file;
    native_argv_storage[2] = NULL;
    extern char **environ;
    NativeRuntimeBoot boot;
    boot.host_call = (uint64_t)(uintptr_t)&native_host_dispatch;
    boot.argc = 2;
    boot.argv = (uint64_t)(uintptr_t)native_argv_storage;
    boot.envp = (uint64_t)(uintptr_t)environ;

    host.exit_status = 0;
    int jumped = setjmp(host.exit_env);
    if (jumped == 0) {
        fflush(stdout);
        reden_native_call((void *)(uintptr_t)entry, &boot);
        host.exit_status = 0;
    }
    fflush(stdout);
    bool ok = host.exit_status == 0;
    if (host.render) {
        render_device_shutdown(host.render);
        render_device_destroy(&host.render);
    }
    platform_destroy(&host.platform);
    io_shutdown(&host.io);
    input_shutdown(&host.input);
    if (host.vessel_loaded) {
        memset(host.vessel_loaded, 0, host.vessel_loaded_len);
        free(host.vessel_loaded);
        host.vessel_loaded = NULL;
    }
    g_native_host = NULL;
    munmap(mapped, (size_t)memsz);
    return ok;
}

#elif defined(_WIN32)

#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef REDEN_PLATFORM_HOST_TARGET
#define REDEN_PLATFORM_HOST_TARGET ""
#endif
#ifndef REDEN_PLATFORM_HOST_CAPABILITIES
#define REDEN_PLATFORM_HOST_CAPABILITIES 63u
#endif

static uint32_t nh_rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

static void nh_sha256_block(uint32_t state[8], const unsigned char block[64]) {
    static const uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
        0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
        0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
        0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
        0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
        0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
        0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
        0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
        0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) |
               (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = nh_rotr32(w[i - 15], 7) ^ nh_rotr32(w[i - 15], 18) ^
                      (w[i - 15] >> 3);
        uint32_t s1 = nh_rotr32(w[i - 2], 17) ^ nh_rotr32(w[i - 2], 19) ^
                      (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t s1 = nh_rotr32(e, 6) ^ nh_rotr32(e, 11) ^ nh_rotr32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + s1 + ch + k[i] + w[i];
        uint32_t s0 = nh_rotr32(a, 2) ^ nh_rotr32(a, 13) ^ nh_rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

static void nh_sha256(const unsigned char *data, size_t length,
                      unsigned char out[32]) {
    uint32_t state[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    size_t offset = 0;
    while (length - offset >= 64) {
        nh_sha256_block(state, data + offset);
        offset += 64;
    }
    unsigned char tail[128];
    memset(tail, 0, sizeof(tail));
    size_t remain = length - offset;
    if (remain > 0) memcpy(tail, data + offset, remain);
    tail[remain] = 0x80;
    size_t total = (remain < 56) ? 64 : 128;
    uint64_t bits = (uint64_t)length * 8u;
    for (int i = 0; i < 8; i++)
        tail[total - 1 - (size_t)i] = (unsigned char)(bits >> (i * 8));
    nh_sha256_block(state, tail);
    if (total == 128) nh_sha256_block(state, tail + 64);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (unsigned char)(state[i] >> 24);
        out[i * 4 + 1] = (unsigned char)(state[i] >> 16);
        out[i * 4 + 2] = (unsigned char)(state[i] >> 8);
        out[i * 4 + 3] = (unsigned char)state[i];
    }
}

static uint16_t nh_u16le(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t nh_u32le(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t nh_u64le(const unsigned char *p) {
    return (uint64_t)nh_u32le(p) | ((uint64_t)nh_u32le(p + 4) << 32);
}

static bool win_unpack_rfep(const unsigned char *data, size_t size,
                            const char *path, unsigned char **out_payload,
                            size_t *out_length) {
    if (size < 64 || memcmp(data, "RFEP", 4) != 0) {
        fprintf(stderr, "[NATIVE] Invalid RFEP payload envelope: %s\n", path);
        return false;
    }
    uint16_t format = nh_u16le(data + 4);
    uint16_t min_abi = nh_u16le(data + 6);
    uint16_t max_abi = nh_u16le(data + 8);
    uint16_t flags = nh_u16le(data + 10);
    uint32_t caps = nh_u32le(data + 12);
    uint64_t payload_len64 = nh_u64le(data + 16);
    uint16_t target_len = nh_u16le(data + 24);
    uint16_t host_id_len = nh_u16le(data + 26);
    uint32_t reserved = nh_u32le(data + 28);
    size_t host_hash_bytes = (flags & 1u) ? 32u : 0u;
    if (format != 1 || min_abi > 1 || max_abi < 1 || reserved != 0 ||
        (flags & ~1u) != 0 || target_len > 4096 || host_id_len > 4096) {
        fprintf(stderr, "[NATIVE] Unsupported RFEP payload header: %s\n", path);
        return false;
    }
    size_t header_size = 32u + (size_t)target_len + (size_t)host_id_len +
                         32u + host_hash_bytes + 32u;
    if (header_size > size || payload_len64 > (uint64_t)(size - header_size)) {
        fprintf(stderr, "[NATIVE] Truncated RFEP payload envelope: %s\n", path);
        return false;
    }
    size_t payload_len = (size_t)payload_len64;
    const unsigned char *target = data + 32;
    const unsigned char *host_id = target + target_len;
    const unsigned char *payload_sha = host_id + host_id_len;
    const unsigned char *header_sha = payload_sha + 32u + host_hash_bytes;
    unsigned char digest[32];
    nh_sha256(data, header_size - 32u, digest);
    if (memcmp(digest, header_sha, 32) != 0) {
        fprintf(stderr, "[NATIVE] RFEP header checksum mismatch: %s\n", path);
        return false;
    }
    const unsigned char *payload = data + header_size;
    nh_sha256(payload, payload_len, digest);
    if (memcmp(digest, payload_sha, 32) != 0) {
        fprintf(stderr, "[NATIVE] RFEP payload checksum mismatch: %s\n", path);
        return false;
    }
    const char *expected_target = REDEN_PLATFORM_HOST_TARGET;
    if (expected_target && *expected_target) {
        size_t expected_len = strlen(expected_target);
        if ((size_t)target_len != expected_len ||
            memcmp(target, expected_target, expected_len) != 0) {
            fprintf(stderr, "[NATIVE] RFEP target mismatch: %s\n", path);
            return false;
        }
    }
    if (((uint32_t)REDEN_PLATFORM_HOST_CAPABILITIES & caps) != caps) {
        fprintf(stderr, "[NATIVE] RFEP capabilities not supported: %s\n", path);
        return false;
    }
    if (host_hash_bytes && host_id_len > 0) {
        static const char host_name[] = "red-fountain-platform-host";
        if ((size_t)host_id_len != sizeof(host_name) - 1 ||
            memcmp(host_id, host_name, sizeof(host_name) - 1) != 0) {
            fprintf(stderr, "[NATIVE] RFEP host id mismatch: %s\n", path);
            return false;
        }
    }
    unsigned char *copy = malloc(payload_len ? payload_len : 1);
    if (!copy) return false;
    if (payload_len) memcpy(copy, payload, payload_len);
    *out_payload = copy;
    *out_length = payload_len;
    return true;
}

static bool win_read_file(const char *path, unsigned char **out, size_t *out_length) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return false; }
    long length = ftell(file);
    if (length < 0) { fclose(file); return false; }
    rewind(file);
    unsigned char *data = (unsigned char *)malloc((size_t)length ? (size_t)length : 1);
    if (!data) { fclose(file); return false; }
    if (length > 0 && fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return false;
    }
    fclose(file);
    *out = data;
    *out_length = (size_t)length;
    return true;
}

static bool win_find_payload(char *out, size_t out_size, const char *argv0) {
    const char *override = getenv("REDEN_NATIVE_RUNTIME");
    if (override && *override) {
        if (GetFileAttributesA(override) != INVALID_FILE_ATTRIBUTES) {
            if (snprintf(out, out_size, "%s", override) < (int)out_size) return true;
        }
        return false;
    }
    if (argv0 && *argv0 && GetFileAttributesA(argv0) != INVALID_FILE_ATTRIBUTES) {
        char dir[2048];
        if (snprintf(dir, sizeof(dir), "%s", argv0) < (int)sizeof(dir)) {
            char *slash = strrchr(dir, '\\');
            char *slash2 = strrchr(dir, '/');
            if (slash2 && (!slash || slash2 > slash)) slash = slash2;
            if (slash) {
                *slash = '\0';
                if (snprintf(out, out_size, "%s\\payload.rfep", dir) < (int)out_size &&
                    GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES)
                    return true;
            }
        }
    }
    char module[2048];
    if (GetModuleFileNameA(NULL, module, (DWORD)sizeof(module)) > 0) {
        char *slash = strrchr(module, '\\');
        if (slash) {
            *slash = '\0';
            if (snprintf(out, out_size, "%s\\payload.rfep", module) < (int)out_size &&
                GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES)
                return true;
        }
    }
    if (snprintf(out, out_size, "payload.rfep") < (int)out_size &&
        GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES)
        return true;
    return false;
}

bool native_runtime_supported(void) { return true; }

bool native_runtime_host_run(const char *game_file, const char *project_manifest,
                             const char *argv0) {
    (void)project_manifest;
    char payload_path[2048];
    if (!win_find_payload(payload_path, sizeof(payload_path), argv0)) {
        fprintf(stderr,
                "[NATIVE] Could not find payload.rfep (set REDEN_NATIVE_RUNTIME)\n");
        return false;
    }
    unsigned char *file_data = NULL;
    size_t file_size = 0;
    if (!win_read_file(payload_path, &file_data, &file_size)) {
        fprintf(stderr, "[NATIVE] Could not read native runtime image: %s\n", payload_path);
        return false;
    }
    unsigned char *payload = NULL;
    size_t payload_size = 0;
    if (!win_unpack_rfep(file_data, file_size, payload_path, &payload, &payload_size)) {
        free(file_data);
        return false;
    }
    free(file_data);
    char temp_dir[1024];
    char temp_path[2048];
    if (GetTempPathA((DWORD)sizeof(temp_dir), temp_dir) == 0 ||
        snprintf(temp_path, sizeof(temp_path), "%s\\reden-payload-%lu.exe",
                 temp_dir, (unsigned long)GetCurrentProcessId()) >= (int)sizeof(temp_path)) {
        free(payload);
        return false;
    }
    FILE *out_file = fopen(temp_path, "wb");
    if (!out_file) {
        fprintf(stderr, "[NATIVE] Could not create temporary payload file\n");
        free(payload);
        return false;
    }
    bool wrote = payload_size == 0 ||
                 fwrite(payload, 1, payload_size, out_file) == payload_size;
    if (fclose(out_file) != 0) wrote = false;
    free(payload);
    if (!wrote) {
        DeleteFileA(temp_path);
        return false;
    }
    char command_line[4096];
    if (game_file && *game_file) {
        if (snprintf(command_line, sizeof(command_line), "\"%s\" \"%s\"",
                     temp_path, game_file) >= (int)sizeof(command_line)) {
            DeleteFileA(temp_path);
            return false;
        }
    } else {
        if (snprintf(command_line, sizeof(command_line), "\"%s\"",
                     temp_path) >= (int)sizeof(command_line)) {
            DeleteFileA(temp_path);
            return false;
        }
    }
    STARTUPINFOA startup;
    PROCESS_INFORMATION process;
    memset(&startup, 0, sizeof(startup));
    memset(&process, 0, sizeof(process));
    startup.cb = sizeof(startup);
    fflush(stdout);
    fflush(stderr);
    BOOL started = CreateProcessA(NULL, command_line, NULL, NULL, TRUE, 0,
                                  NULL, NULL, &startup, &process);
    if (!started) {
        fprintf(stderr, "[NATIVE] Could not start payload process: %s\n", temp_path);
        DeleteFileA(temp_path);
        return false;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    DeleteFileA(temp_path);
    return exit_code == 0;
}

#else /* non Linux x86-64/aarch64 */

bool native_runtime_supported(void) { return false; }

bool native_runtime_host_run(const char *game_file, const char *project_manifest,
                             const char *argv0) {
    (void)game_file;
    (void)project_manifest;
    (void)argv0;
    fprintf(stderr,
            "[NATIVE] The windowed native runtime backend is only available on Linux x86-64/aarch64/riscv64\n");
    return false;
}

#endif
