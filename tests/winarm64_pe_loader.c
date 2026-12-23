/*
 * Minimal AArch64 Linux PE32+ ARM64 loader used by the Red Stone Forge test
 * harness. It maps a generated Windows ARM64 PE image at 0x140000000,
 * resolves the kernel32 import table to small POSIX-backed Win32 stubs, and
 * calls the PE entry point for headless CLI/runtime validation under
 * qemu-aarch64 when an ARM64 Windows/Wine runtime is unavailable.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0x4000
#endif

static char *g_cmdline = NULL;
static char *g_envblock = NULL;

static uint16_t rd16(const unsigned char *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const unsigned char *p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

static void fill_find_data(unsigned char *data, const char *name, int is_dir) {
    memset(data, 0, 512);
    uint32_t attr = is_dir ? 0x10u : 0x80u;
    data[0] = (unsigned char)attr;
    data[1] = (unsigned char)(attr >> 8);
    data[2] = (unsigned char)(attr >> 16);
    data[3] = (unsigned char)(attr >> 24);
    size_t len = strlen(name);
    if (len > 259) len = 259;
    memcpy(data + 44, name, len);
    data[44 + len] = 0;
}

typedef struct LoaderDir {
    DIR *dir;
} LoaderDir;

static void *stub_GetStdHandle(uint32_t which) {
    if (which == (uint32_t)-10) return (void *)(intptr_t)0;
    if (which == (uint32_t)-11) return (void *)(intptr_t)1;
    if (which == (uint32_t)-12) return (void *)(intptr_t)2;
    return (void *)(intptr_t)-1;
}
static int stub_WriteFile(void *handle, const void *buf, uint32_t count,
                          uint32_t *written, void *overlapped) {
    (void)overlapped;
    ssize_t n = write((int)(intptr_t)handle, buf, count);
    if (n < 0) { if (written) *written = 0; return 0; }
    if (written) *written = (uint32_t)n;
    return 1;
}
static int stub_ReadFile(void *handle, void *buf, uint32_t count,
                         uint32_t *readn, void *overlapped) {
    (void)overlapped;
    ssize_t n = read((int)(intptr_t)handle, buf, count);
    if (n < 0) { if (readn) *readn = 0; return 0; }
    if (readn) *readn = (uint32_t)n;
    return 1;
}
static void stub_ExitProcess(uint32_t code) {
    fflush(stdout);
    fflush(stderr);
    exit((int)code);
}
static void *stub_VirtualAlloc(void *addr, size_t size, uint32_t alloc,
                               uint32_t protect) {
    (void)addr; (void)alloc; (void)protect;
    if (size == 0) size = 4096;
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}
static void *stub_CreateFileA(const char *path, uint32_t access,
                              uint32_t share, void *sec, uint32_t creation,
                              uint32_t flags, void *tmpl) {
    (void)share; (void)sec; (void)creation; (void)flags; (void)tmpl;
    int oflags = 0;
    if (access & 0x40000000u) oflags = O_WRONLY | O_CREAT | O_TRUNC;
    else oflags = O_RDONLY;
    int fd = open(path, oflags, 0666);
    return fd < 0 ? (void *)(intptr_t)-1 : (void *)(intptr_t)fd;
}
static int stub_CloseHandle(void *handle) {
    return close((int)(intptr_t)handle) == 0 ? 1 : 0;
}
static int stub_GetFileSizeEx(void *handle, int64_t *size) {
    struct stat st;
    if (fstat((int)(intptr_t)handle, &st) != 0) return 0;
    if (size) *size = (int64_t)st.st_size;
    return 1;
}
static uint32_t stub_GetFileAttributesA(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return 0xFFFFFFFFu;
    if (S_ISDIR(st.st_mode)) return 0x10u;
    return 0x80u;
}
static int stub_CreateDirectoryA(const char *path, void *sec) {
    (void)sec;
    return mkdir(path, 0777) == 0 ? 1 : 0;
}
static int stub_DeleteFileA(const char *path) {
    return unlink(path) == 0 ? 1 : 0;
}
static char *stub_GetCommandLineA(void) { return g_cmdline; }
static char *stub_GetEnvironmentStringsA(void) { return g_envblock; }
static void *stub_FindFirstFileA(const char *pattern, void *data) {
    char dirpath[2048];
    size_t len = strlen(pattern);
    if (len >= sizeof(dirpath)) return (void *)(intptr_t)-1;
    memcpy(dirpath, pattern, len + 1);
    for (size_t i = 0; i < len; i++) if (dirpath[i] == '\\') dirpath[i] = '/';
    char *slash = strrchr(dirpath, '/');
    if (slash) *slash = '\0';
    else strcpy(dirpath, ".");
    if (dirpath[0] == '\0') strcpy(dirpath, "/");
    DIR *d = opendir(dirpath);
    if (!d) return (void *)(intptr_t)-1;
    struct dirent *ent = readdir(d);
    if (!ent) { closedir(d); return (void *)(intptr_t)-1; }
    int is_dir = ent->d_type == DT_DIR;
    if (ent->d_type == DT_UNKNOWN) {
        char full[2200];
        struct stat st;
        snprintf(full, sizeof(full), "%s/%s", dirpath, ent->d_name);
        is_dir = stat(full, &st) == 0 && S_ISDIR(st.st_mode);
    }
    fill_find_data((unsigned char *)data, ent->d_name, is_dir);
    LoaderDir *h = (LoaderDir *)malloc(sizeof(LoaderDir));
    if (!h) { closedir(d); return (void *)(intptr_t)-1; }
    h->dir = d;
    return h;
}
static int stub_FindNextFileA(void *handle, void *data) {
    LoaderDir *h = (LoaderDir *)handle;
    if (!h || !h->dir) return 0;
    struct dirent *ent = readdir(h->dir);
    if (!ent) return 0;
    fill_find_data((unsigned char *)data, ent->d_name, ent->d_type == DT_DIR);
    return 1;
}
static int stub_FindClose(void *handle) {
    LoaderDir *h = (LoaderDir *)handle;
    if (!h) return 0;
    if (h->dir) closedir(h->dir);
    free(h);
    return 1;
}

typedef struct ImportStub {
    const char *name;
    void *fn;
} ImportStub;
static const ImportStub g_stubs[] = {
    {"GetStdHandle", (void *)stub_GetStdHandle},
    {"WriteFile", (void *)stub_WriteFile},
    {"ReadFile", (void *)stub_ReadFile},
    {"ExitProcess", (void *)stub_ExitProcess},
    {"VirtualAlloc", (void *)stub_VirtualAlloc},
    {"CreateFileA", (void *)stub_CreateFileA},
    {"CloseHandle", (void *)stub_CloseHandle},
    {"GetFileSizeEx", (void *)stub_GetFileSizeEx},
    {"GetFileAttributesA", (void *)stub_GetFileAttributesA},
    {"CreateDirectoryA", (void *)stub_CreateDirectoryA},
    {"DeleteFileA", (void *)stub_DeleteFileA},
    {"GetCommandLineA", (void *)stub_GetCommandLineA},
    {"GetEnvironmentStringsA", (void *)stub_GetEnvironmentStringsA},
    {"FindFirstFileA", (void *)stub_FindFirstFileA},
    {"FindNextFileA", (void *)stub_FindNextFileA},
    {"FindClose", (void *)stub_FindClose},
};

static void *find_stub(const char *name) {
    for (size_t i = 0; i < sizeof(g_stubs) / sizeof(g_stubs[0]); i++) {
        if (strcmp(name, g_stubs[i].name) == 0) return g_stubs[i].fn;
    }
    return NULL;
}

extern char **environ;

static void build_cmdline(int argc, char **argv) {
    size_t cap = 8192;
    g_cmdline = (char *)calloc(1, cap);
    if (!g_cmdline) exit(2);
    size_t used = 0;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (used + 4 < cap) g_cmdline[used++] = '"';
        for (const char *p = arg; *p && used + 4 < cap; p++) {
            if (*p == '"' && used + 2 < cap) g_cmdline[used++] = '\\';
            g_cmdline[used++] = *p;
        }
        if (used + 4 < cap) {
            g_cmdline[used++] = '"';
            if (i + 1 < argc) g_cmdline[used++] = ' ';
        }
    }
    g_cmdline[used] = 0;
}

static void build_envblock(void) {
    size_t total = 1;
    if (environ) {
        for (char **e = environ; *e; e++) total += strlen(*e) + 1;
        total += 1;
    }
    g_envblock = (char *)calloc(1, total);
    if (!g_envblock) exit(2);
    size_t used = 0;
    if (environ) {
        for (char **e = environ; *e; e++) {
            size_t len = strlen(*e) + 1;
            memcpy(g_envblock + used, *e, len);
            used += len;
        }
    }
    g_envblock[used] = 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s payload.exe [args...]\n", argv[0]);
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("fopen"); return 2; }
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsize < 512) { fprintf(stderr, "file too small\n"); return 2; }
    unsigned char *file = (unsigned char *)malloc((size_t)fsize);
    if (!file || fread(file, 1, (size_t)fsize, f) != (size_t)fsize) {
        fprintf(stderr, "read failed\n"); return 2;
    }
    fclose(f);
    uint32_t peoff = rd32(file + 60);
    if (memcmp(file + peoff, "PE\0\0", 4) != 0) {
        fprintf(stderr, "bad PE signature\n"); return 2;
    }
    const unsigned char *coff = file + peoff + 4;
    const unsigned char *opt = coff + 20;
    uint16_t machine = rd16(coff);
    if (machine != 0xAA64) { fprintf(stderr, "not ARM64 PE: %u\n", machine); return 2; }
    uint16_t nsec = rd16(coff + 2);
    uint16_t optsize = rd16(coff + 16);
    uint64_t imagebase = rd64(opt + 24);
    uint32_t entry = rd32(opt + 16);
    uint32_t imagesize = rd32(opt + 56);
    uint32_t headersize = rd32(opt + 60);
    uint32_t import_rva = rd32(opt + 120);
    if (rd16(opt) != 0x20b) { fprintf(stderr, "bad optional magic\n"); return 2; }
    if (imagesize < headersize || imagesize < 4096) {
        fprintf(stderr, "bad image size\n"); return 2;
    }
    void *mapped = mmap((void *)(uintptr_t)imagebase, imagesize,
                        PROT_READ | PROT_WRITE | PROT_EXEC,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                        -1, 0);
    if (mapped == MAP_FAILED) {
        fprintf(stderr, "mmap at 0x%llx failed: %s\n",
                (unsigned long long)imagebase, strerror(errno));
        return 2;
    }
    memcpy(mapped, file, headersize < (uint32_t)fsize ? headersize : (uint32_t)fsize);
    const unsigned char *sect = opt + optsize;
    for (uint16_t i = 0; i < nsec; i++, sect += 40) {
        uint32_t vsize = rd32(sect + 8);
        uint32_t vaddr = rd32(sect + 12);
        uint32_t rsize = rd32(sect + 16);
        uint32_t roff = rd32(sect + 20);
        if (vaddr + rsize > imagesize) { fprintf(stderr, "section out of range\n"); return 2; }
        if (rsize > 0 && roff + rsize <= (uint32_t)fsize) {
            memcpy((unsigned char *)mapped + vaddr, file + roff, rsize);
        }
        uint32_t clear_to = vaddr + (vsize > rsize ? vsize : rsize);
        if (clear_to > vaddr + rsize && clear_to <= imagesize)
            memset((unsigned char *)mapped + vaddr + rsize, 0, clear_to - vaddr - rsize);
    }
    if (import_rva) {
        unsigned char *desc = (unsigned char *)mapped + import_rva;
        while (1) {
            uint32_t ilt = rd32(desc);
            uint32_t name_rva = rd32(desc + 12);
            uint32_t iat = rd32(desc + 16);
            if (!ilt && !name_rva && !iat) break;
            const char *dll = (const char *)mapped + name_rva;
            (void)dll;
            uint32_t thunk_rva = ilt ? ilt : iat;
            uint64_t *iltp = (uint64_t *)((unsigned char *)mapped + thunk_rva);
            uint64_t *iatp = (uint64_t *)((unsigned char *)mapped + iat);
            for (size_t idx = 0; iltp[idx] != 0; idx++) {
                uint64_t ent = iltp[idx];
                if (ent & 0x8000000000000000ull) continue;
                const char *fname = (const char *)mapped + (uint32_t)(ent & 0x7fffffffull) + 2;
                void *fn = find_stub(fname);
                if (!fn) {
                    fprintf(stderr, "unresolved import: %s\n", fname);
                    return 2;
                }
                iatp[idx] = (uint64_t)(uintptr_t)fn;
            }
            desc += 20;
        }
    }
    build_cmdline(argc, argv);
    build_envblock();
    void (*entry_fn)(void) = (void (*)(void))(uintptr_t)(imagebase + entry);
    entry_fn();
    return 0;
}
