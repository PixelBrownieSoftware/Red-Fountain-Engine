#define _POSIX_C_SOURCE 200809L
#include "vessel.h"
#include "game_context.h"
#include "monocypher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <sys/stat.h>
#define VESSEL_MKDIR(path) _mkdir(path)
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#define VESSEL_MKDIR(path) mkdir(path, 0700)
#endif
#ifdef REDEN_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

#define VESSEL_PATH_MAX 2048
#define VESSEL_MAX_FILE (16u * 1024u * 1024u)
#define VESSEL_HEADER_MAX 256u

static const uint8_t vessel_magic[8] = {'R', 'E', 'S', 'V', 'S', 'L', '1', 0};

/* Obfuscated application key material. This is a keylock, not strong DRM:
 * the key exists in the public binary, but casual text editing is not enough
 * to read or rewrite a vessel. */
static const uint8_t vessel_key_encoded[32] = {
    0x73, 0x85, 0x22, 0xd0, 0xf0, 0xfa, 0xd5, 0xee,
    0x7f, 0x0e, 0xe0, 0x7f, 0x40, 0xb2, 0xcf, 0xb0,
    0xd1, 0xb1, 0x39, 0xd1, 0xa3, 0x3b, 0x86, 0x60,
    0xcb, 0x06, 0x48, 0x8f, 0xdc, 0xb4, 0xe6, 0x8b
};
static const uint8_t vessel_key_mask[32] = {
    0x8c, 0x07, 0x93, 0x43, 0xed, 0x15, 0x2c, 0x9f,
    0x6d, 0x56, 0x75, 0x39, 0x66, 0x42, 0x61, 0xad,
    0x96, 0x53, 0x78, 0x98, 0xe9, 0xc8, 0x98, 0x0a,
    0xd0, 0xe2, 0xd1, 0xd7, 0x0e, 0xe0, 0xfb, 0x37
};

static void put_u32(uint8_t *out, uint32_t value) {
    out[0] = (uint8_t)(value & 0xffu);
    out[1] = (uint8_t)((value >> 8) & 0xffu);
    out[2] = (uint8_t)((value >> 16) & 0xffu);
    out[3] = (uint8_t)((value >> 24) & 0xffu);
}

static uint32_t get_u32(const uint8_t *in) {
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
           ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

static bool valid_name(const char *name, size_t max_len) {
    if (!name || !*name || strlen(name) >= max_len) return false;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return false;
    for (const char *p = name; *p; p++) {
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.'))
            return false;
    }
    return true;
}

static bool path_is_dir(const char *path);

static bool ensure_directory(const char *path) {
    if (!path || !*path) return false;
    char temp[VESSEL_PATH_MAX];
    if (strlen(path) >= sizeof(temp)) return false;
    snprintf(temp, sizeof(temp), "%s", path);
    size_t length = strlen(temp);
    while (length > 1 && (temp[length - 1] == '/' || temp[length - 1] == '\\'))
        temp[--length] = '\0';
    for (char *p = temp + 1; *p; p++) {
        if (*p != '/' && *p != '\\') continue;
        char saved = *p;
        *p = '\0';
        if (VESSEL_MKDIR(temp) != 0 && !path_is_dir(temp)) return false;
        *p = saved;
    }
    if (VESSEL_MKDIR(temp) != 0 && !path_is_dir(temp)) return false;
    return true;
}

static bool path_is_dir(const char *path) {
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static void fill_random(uint8_t *out, size_t count) {
#ifdef REDEN_HAVE_SDL3
    size_t offset = 0;
    while (offset < count) {
        uint32_t bits = SDL_rand_bits();
        for (int i = 0; i < 4 && offset < count; i++) {
            out[offset++] = (uint8_t)(bits >> (i * 8));
        }
    }
#else
    FILE *random_file = fopen("/dev/urandom", "rb");
    size_t offset = 0;
    if (random_file) {
        offset = fread(out, 1, count, random_file);
        fclose(random_file);
    }
    if (offset < count) {
        unsigned int seed = (unsigned int)time(NULL) ^ (unsigned int)(uintptr_t)out;
        for (; offset < count; offset++) {
            seed = seed * 1103515245u + 12345u;
            out[offset] = (uint8_t)(seed >> 16);
        }
    }
#endif
}

static void derive_key(const char *project_id, const uint8_t salt[16],
                       uint8_t key[32]) {
    uint8_t base[32];
    for (size_t i = 0; i < 32; i++)
        base[i] = (uint8_t)(vessel_key_encoded[i] ^ vessel_key_mask[i] ^
                            (uint8_t)(0x5a + i * 7));
    static const uint8_t label[] = "RedFountainVessel-v1";
    crypto_blake2b_ctx ctx;
    crypto_blake2b_init(&ctx, 32);
    crypto_blake2b_update(&ctx, base, sizeof(base));
    crypto_blake2b_update(&ctx, (const uint8_t *)project_id, strlen(project_id));
    crypto_blake2b_update(&ctx, salt, 16);
    crypto_blake2b_update(&ctx, label, sizeof(label) - 1);
    crypto_blake2b_final(&ctx, key);
    crypto_wipe(base, sizeof(base));
}

static bool vessel_directory(const GameContext *ctx, const char *project_id,
                             bool create, char *out, size_t out_size) {
    const char *override = getenv("REDEN_SAVE_DIR");
    char base[VESSEL_PATH_MAX];
#ifdef REDEN_HAVE_SDL3
    if (!override || !*override) {
        char *pref = SDL_GetPrefPath("RedFountainVessels", project_id);
        if (!pref) {
            fprintf(stderr, "[VESSEL] Could not determine save directory: %s\n",
                    SDL_GetError());
            return false;
        }
        int written = snprintf(out, out_size, "%s", pref);
        SDL_free(pref);
        if (written <= 0 || (size_t)written >= out_size) return false;
        if (create) return ensure_directory(out);
        return true;
    }
#endif
    if (override && *override) {
        snprintf(base, sizeof(base), "%s", override);
    } else {
        const char *xdg = getenv("XDG_DATA_HOME");
        const char *home = getenv("HOME");
        const char *appdata = getenv("APPDATA");
#ifdef __APPLE__
        if (home && *home)
            snprintf(base, sizeof(base), "%s/Library/Application Support/RedFountainVessels", home);
        else
#endif
        if (appdata && *appdata)
            snprintf(base, sizeof(base), "%s/RedFountainVessels", appdata);
        else if (xdg && *xdg)
            snprintf(base, sizeof(base), "%s/RedFountainVessels", xdg);
        else if (home && *home)
            snprintf(base, sizeof(base), "%s/.local/share/RedFountainVessels", home);
        else
            snprintf(base, sizeof(base), "RedFountainVessels");
    }
    int written = snprintf(out, out_size, "%s/%s", base, project_id);
    if (written <= 0 || (size_t)written >= out_size) return false;
    if (create) return ensure_directory(out);
    (void)ctx;
    return true;
}

static bool vessel_file_path(const GameContext *ctx, const char *slot,
                             bool create, char *out, size_t out_size) {
    if (!ctx || !ctx->project_id[0]) {
        fprintf(stderr, "[VESSEL] No active project id\n");
        return false;
    }
    if (!valid_name(ctx->project_id, sizeof(ctx->project_id)) ||
        !valid_name(slot, 128)) {
        fprintf(stderr, "[VESSEL] Invalid project id or slot name\n");
        return false;
    }
    char dir[VESSEL_PATH_MAX];
    if (!vessel_directory(ctx, ctx->project_id, create, dir, sizeof(dir)))
        return false;
    size_t dir_len = strlen(dir);
    const char *sep = (dir_len && (dir[dir_len - 1] == '/' || dir[dir_len - 1] == '\\')) ? "" : "/";
    int written = snprintf(out, out_size, "%s%s%s.resvsl", dir, sep, slot);
    return written > 0 && (size_t)written < out_size;
}

static bool write_all(FILE *file, const uint8_t *data, size_t size) {
    return size == 0 || fwrite(data, 1, size, file) == size;
}

static bool vessel_save_file(const GameContext *ctx, const char *slot,
                             const uint8_t *plain, size_t plain_len) {
    char path[VESSEL_PATH_MAX];
    if (!vessel_file_path(ctx, slot, true, path, sizeof(path))) return false;
    if (plain_len > VESSEL_MAX_FILE) {
        fprintf(stderr, "[VESSEL] Save data is too large\n");
        return false;
    }
    const size_t project_len = strlen(ctx->project_id);
    uint8_t header[VESSEL_HEADER_MAX];
    size_t h = 0;
    memcpy(header + h, vessel_magic, sizeof(vessel_magic)); h += sizeof(vessel_magic);
    put_u32(header + h, 1); h += 4;                       /* format version */
    put_u32(header + h, (uint32_t)ctx->project_save_schema); h += 4;
    put_u32(header + h, (uint32_t)project_len); h += 4;
    memcpy(header + h, ctx->project_id, project_len); h += project_len;
    uint8_t salt[16];
    uint8_t nonce[24];
    fill_random(salt, sizeof(salt));
    fill_random(nonce, sizeof(nonce));
    memcpy(header + h, salt, sizeof(salt)); h += sizeof(salt);
    memcpy(header + h, nonce, sizeof(nonce)); h += sizeof(nonce);
    put_u32(header + h, (uint32_t)plain_len); h += 4;

    uint8_t key[32];
    derive_key(ctx->project_id, salt, key);
    uint8_t *cipher = malloc(plain_len ? plain_len : 1);
    if (!cipher) {
        crypto_wipe(key, sizeof(key));
        return false;
    }
    uint8_t mac[16];
    crypto_aead_lock(cipher, mac, key, nonce, header, h, plain, plain_len);
    crypto_wipe(key, sizeof(key));

    char temp_path[VESSEL_PATH_MAX + 8];
    if (snprintf(temp_path, sizeof(temp_path), "%s.tmp", path) >= (int)sizeof(temp_path)) {
        free(cipher);
        return false;
    }
    FILE *file = fopen(temp_path, "wb");
    bool ok = file != NULL;
    if (ok) {
        ok = write_all(file, header, h) && write_all(file, cipher, plain_len) &&
             write_all(file, mac, sizeof(mac));
        if (fflush(file) != 0) ok = false;
#ifndef _WIN32
        if (ok && fsync(fileno(file)) != 0) ok = false;
#endif
        if (fclose(file) != 0) ok = false;
    }
    free(cipher);
    if (!ok) {
        fprintf(stderr, "[VESSEL] Could not write %s\n", temp_path);
        remove(temp_path);
        return false;
    }
#ifndef _WIN32
    chmod(temp_path, 0600);
#else
    remove(path);
#endif
    if (rename(temp_path, path) != 0) {
        fprintf(stderr, "[VESSEL] Could not replace %s\n", path);
        remove(temp_path);
        return false;
    }
    return true;
}

static int vessel_load_file(const GameContext *ctx, const char *slot,
                            char **plain_out, size_t *length_out,
                            bool *missing) {
    *missing = false;
    char path[VESSEL_PATH_MAX];
    if (!vessel_file_path(ctx, slot, false, path, sizeof(path))) return -1;
    FILE *file = fopen(path, "rb");
    if (!file) {
        *missing = true;
        return 1;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return -1;
    }
    long total = ftell(file);
    if (total < 0 || (unsigned long)total > VESSEL_MAX_FILE + VESSEL_HEADER_MAX) {
        fclose(file);
        fprintf(stderr, "[VESSEL] Invalid save size\n");
        return -1;
    }
    rewind(file);
    uint8_t *data = malloc((size_t)total + 1);
    if (!data) {
        fclose(file);
        return -1;
    }
    size_t read = fread(data, 1, (size_t)total, file);
    fclose(file);
    if (read != (size_t)total) {
        free(data);
        return -1;
    }
    size_t pos = 0;
    if (total < 8 + 4 * 4 + 16 + 24 + 16 ||
        memcmp(data, vessel_magic, sizeof(vessel_magic)) != 0) {
        free(data);
        fprintf(stderr, "[VESSEL] Not a valid .resvsl vessel\n");
        return -1;
    }
    pos += sizeof(vessel_magic);
    uint32_t version = get_u32(data + pos); pos += 4;
    uint32_t schema = get_u32(data + pos); pos += 4;
    uint32_t project_len = get_u32(data + pos); pos += 4;
    if (version != 1 || project_len == 0 || project_len >= 128 ||
        pos + project_len + 16 + 24 + 4 > (size_t)total) {
        free(data);
        fprintf(stderr, "[VESSEL] Unsupported or corrupt vessel header\n");
        return -1;
    }
    if (project_len != strlen(ctx->project_id) ||
        memcmp(data + pos, ctx->project_id, project_len) != 0) {
        free(data);
        fprintf(stderr, "[VESSEL] Vessel belongs to another project\n");
        return -1;
    }
    pos += project_len;
    const uint8_t *salt = data + pos; pos += 16;
    const uint8_t *nonce = data + pos; pos += 24;
    uint32_t cipher_len = get_u32(data + pos); pos += 4;
    if ((uint32_t)schema != (uint32_t)ctx->project_save_schema ||
        cipher_len > VESSEL_MAX_FILE ||
        pos + (size_t)cipher_len + 16 != (size_t)total) {
        free(data);
        fprintf(stderr, "[VESSEL] Vessel schema or length is invalid\n");
        return -1;
    }
    const uint8_t *cipher = data + pos;
    const uint8_t *mac = cipher + cipher_len;
    uint8_t *plain = malloc((size_t)cipher_len + 1);
    if (!plain) {
        free(data);
        return -1;
    }
    uint8_t key[32];
    derive_key(ctx->project_id, salt, key);
    int unlock = crypto_aead_unlock(plain, mac, key, nonce, data, pos,
                                    cipher, cipher_len);
    crypto_wipe(key, sizeof(key));
    free(data);
    if (unlock != 0) {
        crypto_wipe(plain, cipher_len);
        free(plain);
        fprintf(stderr, "[VESSEL] Vessel integrity check failed (tampered or corrupt)\n");
        return -1;
    }
    if (memchr(plain, '\0', cipher_len)) {
        crypto_wipe(plain, cipher_len);
        free(plain);
        fprintf(stderr, "[VESSEL] Vessel payload contains NUL bytes\n");
        return -1;
    }
    plain[cipher_len] = '\0';
    *plain_out = (char *)plain;
    *length_out = cipher_len;
    return 0;
}

static lisp_value *builtin_vessel_save(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_CONS ||
        args->data.cons.cdr->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("vessel-save expects (slot data)");
        return lisp_bool(false);
    }
    const char *slot = args->data.cons.car->data.string;
    const char *data = args->data.cons.cdr->data.cons.car->data.string;
    return lisp_bool(vessel_save_file(ctx, slot, (const uint8_t *)data, strlen(data)));
}

static lisp_value *builtin_vessel_load(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("vessel-load expects exactly one slot string");
        return lisp_nil();
    }
    const char *slot = args->data.cons.car->data.string;
    char *plain = NULL;
    size_t length = 0;
    bool missing = false;
    int rc = vessel_load_file(ctx, slot, &plain, &length, &missing);
    if (rc > 0 && missing) return lisp_nil();
    if (rc != 0) {
        lisp_transaction_error("vessel-load: could not load vessel (missing, wrong project/schema or tampered)");
        return lisp_nil();
    }
    lisp_value *result = lisp_string(plain ? plain : "");
    crypto_wipe(plain, length);
    free(plain);
    return result;
}

static lisp_value *builtin_vessel_exists(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("vessel-exists? expects exactly one slot string");
        return lisp_bool(false);
    }
    char path[VESSEL_PATH_MAX];
    if (!vessel_file_path(ctx, args->data.cons.car->data.string, false,
                          path, sizeof(path)))
        return lisp_bool(false);
    FILE *file = fopen(path, "rb");
    if (!file) return lisp_bool(false);
    fclose(file);
    return lisp_bool(true);
}

static lisp_value *builtin_vessel_delete(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("vessel-delete expects exactly one slot string");
        return lisp_bool(false);
    }
    char path[VESSEL_PATH_MAX];
    if (!vessel_file_path(ctx, args->data.cons.car->data.string, false,
                          path, sizeof(path)))
        return lisp_bool(false);
    return lisp_bool(remove(path) == 0);
}

static lisp_value *builtin_vessel_path(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("vessel-path expects exactly one slot string");
        return lisp_nil();
    }
    char path[VESSEL_PATH_MAX];
    if (!vessel_file_path(ctx, args->data.cons.car->data.string, false,
                          path, sizeof(path)))
        return lisp_nil();
    return lisp_string(path);
}

static lisp_value *builtin_vessel_list(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_NIL) {
        lisp_transaction_error("vessel-list expects no arguments");
        return lisp_nil();
    }
    char dir[VESSEL_PATH_MAX];
    if (!vessel_directory(ctx, ctx->project_id, false, dir, sizeof(dir)))
        return lisp_nil();
    lisp_value *result = lisp_nil();
    lisp_gc_pause();
#ifdef _WIN32
    char pattern[VESSEL_PATH_MAX];
    snprintf(pattern, sizeof(pattern), "%s\\*.resvsl", dir);
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(pattern, &data);
    if (handle != INVALID_HANDLE_VALUE) {
        do {
            const char *name = data.cFileName;
            size_t length = strlen(name);
            if (length <= 7 || strcmp(name + length - 7, ".resvsl") != 0) continue;
            char slot[256];
            if (length - 7 >= sizeof(slot)) continue;
            memcpy(slot, name, length - 7);
            slot[length - 7] = '\0';
            lisp_value *text = lisp_string(slot);
            lisp_value *cell = lisp_cons(text, result);
            lisp_release(&text);
            lisp_release(&result);
            result = cell;
        } while (FindNextFileA(handle, &data));
        FindClose(handle);
    }
#else
    DIR *handle = opendir(dir);
    if (handle) {
        struct dirent *item;
        while ((item = readdir(handle)) != NULL) {
            const char *name = item->d_name;
            size_t length = strlen(name);
            if (length <= 7 || strcmp(name + length - 7, ".resvsl") != 0) continue;
            char slot[256];
            if (length - 7 >= sizeof(slot)) continue;
            memcpy(slot, name, length - 7);
            slot[length - 7] = '\0';
            lisp_value *text = lisp_string(slot);
            lisp_value *cell = lisp_cons(text, result);
            lisp_release(&text);
            lisp_release(&result);
            result = cell;
        }
        closedir(handle);
    }
#endif
    lisp_gc_resume();
    return result;
}

void vessel_bindings_register(lisp_env *env) {
    if (!env) return;
    lisp_env_define(env, "vessel-save", lisp_builtin(builtin_vessel_save, "vessel-save"));
    lisp_env_define(env, "vessel-load", lisp_builtin(builtin_vessel_load, "vessel-load"));
    lisp_env_define(env, "vessel-exists?", lisp_builtin(builtin_vessel_exists, "vessel-exists?"));
    lisp_env_define(env, "vessel-delete", lisp_builtin(builtin_vessel_delete, "vessel-delete"));
    lisp_env_define(env, "vessel-path", lisp_builtin(builtin_vessel_path, "vessel-path"));
    lisp_env_define(env, "vessel-list", lisp_builtin(builtin_vessel_list, "vessel-list"));
}
