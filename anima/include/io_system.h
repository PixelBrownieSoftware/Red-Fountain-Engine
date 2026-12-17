#pragma once
#ifndef IO_SYSTEM_H
#define IO_SYSTEM_H

#include <stdint.h>
#include <stdbool.h>

/*
 * IO_SYSTEM.H
 * 
 * File I/O abstraction layer for RedFountainEngine.
 * Handles:
 *  - File loading/saving (text, binary)
 *  - Asset registry and caching
 *  - Path resolution
 *  - File watching for hot-reload
 * 
 * Design: Minimal, extensible. Meant to be better than ManEngine's approach.
 */

typedef struct {
    char* path;
    char* data;
    uint64_t size;
    uint64_t last_modified;
} FileBuffer;

typedef struct {
    char* asset_name;
    FileBuffer buffer;
    uint32_t use_count;      // Reference counting
    bool is_dirty;           // For hot-reload detection
} CachedAsset;

typedef struct {
    char path[512];
    uint64_t last_mtime_ns;
    uint64_t last_ctime_ns;
    uint64_t last_inode;
    uint64_t last_size;
    bool exists;
    bool is_dirty;
} WatchedFile;

typedef struct {
    CachedAsset* assets;
    uint32_t asset_count;
    uint32_t asset_capacity;
    
    WatchedFile* watched_files;
    uint32_t watched_count;
    uint32_t watched_capacity;
    
    char base_path[256];     // Root path for relative resolution
    bool watch_enabled;      // File watcher active
} IOSystem;

/*
 * Core I/O Functions
 */

void io_init(IOSystem* io, const char* base_path);
void io_shutdown(IOSystem* io);

/* File Operations */
FileBuffer* io_load_file(IOSystem* io, const char* path);
bool io_save_file(IOSystem* io, const char* path, const char* data, uint64_t size);
void io_free_buffer(FileBuffer* buf);

/* Asset Caching */
CachedAsset* io_load_asset(IOSystem* io, const char* asset_name);
void io_unload_asset(IOSystem* io, const char* asset_name);
void io_clear_assets(IOSystem* io);

/* Path Resolution */
char* io_resolve_path(IOSystem* io, const char* relative_path);

/* File Watching (for hot-reload) */
bool io_watch_file(IOSystem* io, const char* path);
void io_unwatch_file(IOSystem* io, const char* path);
bool io_check_file_changed(IOSystem* io, const char* path);
void io_clear_file_dirty_flag(IOSystem* io, const char* path);
void io_poll_changes(IOSystem* io);  // Called each frame to check for modifications

/* Utilities */
bool io_file_exists(IOSystem* io, const char* path);
uint64_t io_get_file_size(IOSystem* io, const char* path);
uint64_t io_get_file_mtime(const char* path);  // Absolute path

#endif // IO_SYSTEM_H
