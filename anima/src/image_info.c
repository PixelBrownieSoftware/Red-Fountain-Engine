#define _POSIX_C_SOURCE 200809L
#include "renderer_2d.h"
#include "file_times.h"
#include "stb_image.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#define stat _stat64
#endif

/* Shared image metadata/pixel reader used by REAL renderer bindings on every
 * platform/render backend. Caches the last decoded image and validates file
 * metadata before reuse. */

static struct {
    char *path;
    stbi_uc *pixels;
    int width;
    int height;
    struct stat file_version;
} image_pixel_cache;

static bool same_image_version(const struct stat *a, const struct stat *b) {
#ifdef _WIN32
    return a->st_size == b->st_size &&
           REAL_STAT_MTIME(a).tv_sec == REAL_STAT_MTIME(b).tv_sec &&
           REAL_STAT_CTIME(a).tv_sec == REAL_STAT_CTIME(b).tv_sec;
#else
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino &&
           a->st_size == b->st_size &&
           REAL_STAT_MTIME(a).tv_sec == REAL_STAT_MTIME(b).tv_sec &&
           REAL_STAT_MTIME(a).tv_nsec == REAL_STAT_MTIME(b).tv_nsec &&
           REAL_STAT_CTIME(a).tv_sec == REAL_STAT_CTIME(b).tv_sec &&
           REAL_STAT_CTIME(a).tv_nsec == REAL_STAT_CTIME(b).tv_nsec;
#endif
}

static void clear_image_pixel_cache(void) {
    free(image_pixel_cache.path);
    stbi_image_free(image_pixel_cache.pixels);
    memset(&image_pixel_cache, 0, sizeof(image_pixel_cache));
}

bool renderer_2d_image_pixel(const char *path, int x, int y, uint8_t rgba[4]) {
    if (!path || !rgba) {
        fprintf(stderr, "[IMAGE] Image pixel requires a path and output buffer\n");
        return false;
    }
    struct stat current;
    if (stat(path, &current) != 0) {
        fprintf(stderr, "[IMAGE] Cannot stat image %s: %s\n", path, strerror(errno));
        clear_image_pixel_cache();
        return false;
    }
    if (!image_pixel_cache.path || strcmp(image_pixel_cache.path, path) != 0 ||
        !same_image_version(&image_pixel_cache.file_version, &current)) {
        clear_image_pixel_cache();
        int width, height, channels;
        stbi_uc *pixels = stbi_load(path, &width, &height, &channels, 4);
        if (!pixels) {
            fprintf(stderr, "[IMAGE] Cannot read image %s: %s\n", path, stbi_failure_reason());
            return false;
        }
        struct stat after;
        if (stat(path, &after) != 0 || !same_image_version(&current, &after)) {
            fprintf(stderr, "[IMAGE] Image changed while reading: %s\n", path);
            stbi_image_free(pixels);
            return false;
        }
        size_t length = strlen(path) + 1;
        char *copy = malloc(length);
        if (!copy) {
            fprintf(stderr, "[IMAGE] Cannot cache image path: out of memory\n");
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
        fprintf(stderr, "[IMAGE] Image pixel out of bounds: %s (%d, %d)\n", path, x, y);
        return false;
    }
    memcpy(rgba, image_pixel_cache.pixels +
                 ((size_t)y * (size_t)image_pixel_cache.width + (size_t)x) * 4, 4);
    return true;
}

bool renderer_2d_image_size(const char *path, int *width, int *height) {
    int channels;
    if (!stbi_info(path, width, height, &channels)) {
        fprintf(stderr, "[IMAGE] Cannot read image %s: %s\n", path, stbi_failure_reason());
        return false;
    }
    return true;
}
