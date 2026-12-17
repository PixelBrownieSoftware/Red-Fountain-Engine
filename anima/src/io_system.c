#define _POSIX_C_SOURCE 200809L
#include "io_system.h"
#include "file_times.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>
#ifdef _WIN32
#define stat _stat64
#endif

/*
 * IO_SYSTEM.C
 * 
 * File I/O layer for RedFountainEngine.
 * Uses POSIX file I/O (portable across Linux/Windows via POSIX shims).
 */

void io_init(IOSystem* io, const char* base_path) {
    io->assets = NULL;
    io->asset_count = 0;
    io->asset_capacity = 0;
    
    io->watched_files = NULL;
    io->watched_count = 0;
    io->watched_capacity = 0;
    
    io->watch_enabled = false;
    
    strncpy(io->base_path, base_path, sizeof(io->base_path) - 1);
    io->base_path[sizeof(io->base_path) - 1] = '\0';
}

void io_shutdown(IOSystem* io) {
    io_clear_assets(io);
    if (io->assets) {
        free(io->assets);
    }
    if (io->watched_files) {
        free(io->watched_files);
    }
}

FileBuffer* io_load_file(IOSystem* io, const char* path) {
    char full_path[512];
    
    // Resolve path
    if (path[0] != '/') {
        snprintf(full_path, sizeof(full_path), "%s/%s", io->base_path, path);
    } else {
        strncpy(full_path, path, sizeof(full_path) - 1);
    }
    full_path[sizeof(full_path) - 1] = '\0';
    
    // Open and read file
    FILE* file = fopen(full_path, "rb");
    if (!file) {
        fprintf(stderr, "[IO] Failed to open: %s\n", full_path);
        return NULL;
    }
    
    // Get file size
    fseek(file, 0, SEEK_END);
    uint64_t size = ftell(file);
    fseek(file, 0, SEEK_SET);
    
    // Allocate and read
    FileBuffer* buf = (FileBuffer*)malloc(sizeof(FileBuffer));
    buf->data = (char*)malloc(size + 1);
    buf->size = size;
    buf->path = (char*)malloc(strlen(full_path) + 1);
    strcpy(buf->path, full_path);
    
    fread(buf->data, 1, size, file);
    buf->data[size] = '\0';  // Null terminate for text files
    
    buf->last_modified = io_get_file_mtime(full_path);
    
    fclose(file);
    return buf;
}

bool io_save_file(IOSystem* io, const char* path, const char* data, uint64_t size) {
    char full_path[512];
    
    if (path[0] != '/') {
        snprintf(full_path, sizeof(full_path), "%s/%s", io->base_path, path);
    } else {
        strncpy(full_path, path, sizeof(full_path) - 1);
    }
    full_path[sizeof(full_path) - 1] = '\0';
    
    FILE* file = fopen(full_path, "wb");
    if (!file) {
        fprintf(stderr, "[IO] Failed to create: %s\n", full_path);
        return false;
    }
    
    fwrite(data, 1, size, file);
    fclose(file);
    return true;
}

void io_free_buffer(FileBuffer* buf) {
    if (buf) {
        if (buf->path) free(buf->path);
        if (buf->data) free(buf->data);
        free(buf);
    }
}

CachedAsset* io_load_asset(IOSystem* io, const char* asset_name) {
    // Check if already loaded
    for (uint32_t i = 0; i < io->asset_count; i++) {
        if (strcmp(io->assets[i].asset_name, asset_name) == 0) {
            io->assets[i].use_count++;
            return &io->assets[i];
        }
    }
    
    // Need to load
    FileBuffer* buf = io_load_file(io, asset_name);
    if (!buf) return NULL;
    
    // Expand array if needed
    if (io->asset_count >= io->asset_capacity) {
        io->asset_capacity = (io->asset_capacity == 0) ? 16 : io->asset_capacity * 2;
        io->assets = (CachedAsset*)realloc(io->assets, sizeof(CachedAsset) * io->asset_capacity);
    }
    
    // Add asset
    CachedAsset* asset = &io->assets[io->asset_count++];
    asset->asset_name = (char*)malloc(strlen(asset_name) + 1);
    strcpy(asset->asset_name, asset_name);
    asset->buffer = *buf;
    asset->use_count = 1;
    asset->is_dirty = false;
    
    free(buf);
    return asset;
}

void io_unload_asset(IOSystem* io, const char* asset_name) {
    for (uint32_t i = 0; i < io->asset_count; i++) {
        if (strcmp(io->assets[i].asset_name, asset_name) == 0) {
            io->assets[i].use_count--;
            if (io->assets[i].use_count <= 0) {
                io_free_buffer(&io->assets[i].buffer);
                free(io->assets[i].asset_name);
                
                // Swap with last
                if (i < io->asset_count - 1) {
                    io->assets[i] = io->assets[io->asset_count - 1];
                }
                io->asset_count--;
            }
            return;
        }
    }
}

void io_clear_assets(IOSystem* io) {
    for (uint32_t i = 0; i < io->asset_count; i++) {
        io_free_buffer(&io->assets[i].buffer);
        free(io->assets[i].asset_name);
    }
    io->asset_count = 0;
}

char* io_resolve_path(IOSystem* io, const char* relative_path) {
    static char resolved[512];  // Static buffer; caller must copy if needed
    
    if (relative_path[0] == '/') {
        strncpy(resolved, relative_path, sizeof(resolved) - 1);
    } else {
        snprintf(resolved, sizeof(resolved), "%s/%s", io->base_path, relative_path);
    }
    resolved[sizeof(resolved) - 1] = '\0';
    return resolved;
}

static void io_file_snapshot(const char *path, WatchedFile *file) {
    struct stat st;
    file->exists = stat(path, &st) == 0;
    if (file->exists) {
        file->last_mtime_ns = (uint64_t)REAL_STAT_MTIME(&st).tv_sec * 1000000000ULL +
                              (uint64_t)REAL_STAT_MTIME(&st).tv_nsec;
        file->last_ctime_ns = (uint64_t)REAL_STAT_CTIME(&st).tv_sec * 1000000000ULL +
                              (uint64_t)REAL_STAT_CTIME(&st).tv_nsec;
        file->last_inode = (uint64_t)st.st_ino;
        file->last_size = (uint64_t)st.st_size;
    } else {
        file->last_mtime_ns = file->last_ctime_ns = 0;
        file->last_inode = file->last_size = 0;
    }
}

bool io_watch_file(IOSystem* io, const char* path) {
    if (!io || !path || !*path ||
        strlen(path) + (path[0] == '/' ? 0 : strlen(io->base_path) + 1) >= 512) {
        fprintf(stderr, "[IO] Invalid or oversized watch path\n");
        return false;
    }
    char* resolved = io_resolve_path(io, path);
    
    // Check if already watching
    for (uint32_t i = 0; i < io->watched_count; i++) {
        if (strcmp(io->watched_files[i].path, resolved) == 0) {
            return true;  // Already watching
        }
    }
    
    // Expand array if needed
    if (io->watched_count >= io->watched_capacity) {
        if (io->watched_capacity > UINT32_MAX / 2) {
            fprintf(stderr, "[IO] Too many watched files\n");
            return false;
        }
        uint32_t capacity = io->watched_capacity == 0 ? 8 : io->watched_capacity * 2;
        if ((uint64_t)capacity * sizeof(WatchedFile) > SIZE_MAX) {
            fprintf(stderr, "[IO] Watch list is too large\n");
            return false;
        }
        WatchedFile *files = realloc(io->watched_files, sizeof(WatchedFile) * (size_t)capacity);
        if (!files) {
            fprintf(stderr, "[IO] Could not allocate file watch list\n");
            return false;
        }
        io->watched_files = files;
        io->watched_capacity = capacity;
    }
    
    // Add watched file
    WatchedFile* wf = &io->watched_files[io->watched_count++];
    strncpy(wf->path, resolved, sizeof(wf->path) - 1);
    wf->path[sizeof(wf->path) - 1] = '\0';
    io_file_snapshot(resolved, wf);
    wf->is_dirty = false;
    
    io->watch_enabled = true;
    printf("[IO] Watching: %s\n", wf->path);
    return true;
}

void io_unwatch_file(IOSystem* io, const char* path) {
    char* resolved = io_resolve_path(io, path);
    
    for (uint32_t i = 0; i < io->watched_count; i++) {
        if (strcmp(io->watched_files[i].path, resolved) == 0) {
            // Swap with last
            if (i < io->watched_count - 1) {
                io->watched_files[i] = io->watched_files[io->watched_count - 1];
            }
            io->watched_count--;
            printf("[IO] Unwatching: %s\n", resolved);
            return;
        }
    }
}

bool io_check_file_changed(IOSystem* io, const char* path) {
    char* resolved = io_resolve_path(io, path);
    
    // Find in watched files
    for (uint32_t i = 0; i < io->watched_count; i++) {
        if (strcmp(io->watched_files[i].path, resolved) == 0) {
            return io->watched_files[i].is_dirty;
        }
    }
    return false;
}

void io_poll_changes(IOSystem* io) {
    if (!io->watch_enabled) return;
    
    // Scan all watched files for modifications
    for (uint32_t i = 0; i < io->watched_count; i++) {
        WatchedFile *watched = &io->watched_files[i];
        WatchedFile current = {0};
        io_file_snapshot(watched->path, &current);
        if (current.exists != watched->exists ||
            current.last_mtime_ns != watched->last_mtime_ns ||
            current.last_ctime_ns != watched->last_ctime_ns ||
            current.last_inode != watched->last_inode ||
            current.last_size != watched->last_size) {
            watched->is_dirty = true;
            watched->exists = current.exists;
            watched->last_mtime_ns = current.last_mtime_ns;
            watched->last_ctime_ns = current.last_ctime_ns;
            watched->last_inode = current.last_inode;
            watched->last_size = current.last_size;
            printf("[IO] File changed: %s\n", watched->path);
        }
    }
}

void io_clear_file_dirty_flag(IOSystem* io, const char* path) {
    char* resolved = io_resolve_path(io, path);
    
    for (uint32_t i = 0; i < io->watched_count; i++) {
        if (strcmp(io->watched_files[i].path, resolved) == 0) {
            io->watched_files[i].is_dirty = false;
            return;
        }
    }
}

bool io_file_exists(IOSystem* io, const char* path) {
    char* resolved = io_resolve_path(io, path);
    struct stat st;
    return stat(resolved, &st) == 0;
}

uint64_t io_get_file_size(IOSystem* io, const char* path) {
    char* resolved = io_resolve_path(io, path);
    struct stat st;
    if (stat(resolved, &st) == 0) {
        return st.st_size;
    }
    return 0;
}

uint64_t io_get_file_mtime(const char* path) {
    struct stat st;
    if (stat(path, &st) == 0) {
        return (uint64_t)st.st_mtime;
    }
    return 0;
}
