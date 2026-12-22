#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <errno.h>
#include <time.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <direct.h>
#define open _open
#define close _close
#define fdopen _fdopen
#define getpid _getpid
#ifndef O_BINARY
#define O_BINARY 0
#endif
#else
#include <unistd.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

/* Anima (C backend) */
#include "game_context.h"
#include "io_system.h"
#include "input_manager.h"

/* Platform module system */
#include "platform_module.h"
#include "platform_driver.h"

/* Math builtins (stateless — registered directly, not via PlatformModule) */
#include "math_bindings.h"

/* Input builtins (stateless — registered directly, not via PlatformModule) */
#include "input_bindings.h"

/* Console builtins for the Arbiter Reden Command terminal mode. */
#include "console_bindings.h"
#include "host_bindings.h"
#include "native_runtime_host.h"

/* Arbiter (Lisp layer) */
#include "lisp.h"
#include "reload.h"
#include "project.h"
#include "file_times.h"
#include "vessel.h"
#include "real_vm.h"

static const char *engine_bootstrap = "red_fountain_pull.real";
static const char *real_runtime_bootstrap = "arbiter/real/runtime.real";
static char pending_launch_path[2048] = "";
static const char *engine_bootstrap_watch_files[] = {
    "examples/config/keybindings.real",
    "examples/lib/global_command.real",
    "examples/lib/redstone_cli.real",
    "red_fountain_pull.real",
    "arbiter/real/runtime.real",
    "arbiter/real/runtime_host.real",
};

typedef struct {
    FILE *file;
    FILE *project_map;
    char session[128];
    uint64_t started_ns, sample_ns;
    uint64_t project;
    uint64_t events, mouse_events, keyboard_events, other_events, overflows;
    uint64_t updates, update_ns, update_max_ns, update_gc_ns;
    uint64_t update_16ms, update_50ms;
    uint64_t update_allocated, update_freed;
    uint64_t renders, render_ns, render_max_ns, render_gc_ns;
    uint64_t render_16ms, render_50ms, render_real_ns;
    uint64_t render_allocated, render_freed;
    uint64_t input_started_ns, input_to_present_count, input_to_present_ns;
    uint64_t input_to_present_max_ns;
} PerformanceLog;

typedef struct {
    uint64_t started_ns, gc_ns, overhead_ns;
    size_t live;
} PerformanceProjectStart;

static PerformanceLog performance_log;

static uint64_t performance_now_ns(void) {
#ifdef _WIN32
    static LARGE_INTEGER frequency;
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!frequency.QuadPart) return 0;
    return (uint64_t)((double)now.QuadPart * 1000000000.0 / (double)frequency.QuadPart);
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        static bool reported;
        if (!reported) {
            fprintf(stderr, "[PROFILE] Monotonic clock failed: %s\n", strerror(errno));
            reported = true;
        }
        return 0;
    }
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
#endif
}

static uint64_t performance_elapsed(uint64_t start, uint64_t end) {
    return start && end >= start ? end - start : 0;
}

static void performance_stop(void) {
    if (performance_log.file) fclose(performance_log.file);
    if (performance_log.project_map) fclose(performance_log.project_map);
    performance_log.file = NULL;
    performance_log.project_map = NULL;
    lisp_gc_profile_enable(NULL);
}

static void performance_write_failure(void) {
    fprintf(stderr, "[PROFILE] Could not write performance log: %s\n", strerror(errno));
    performance_stop();
}

static bool performance_open_project_map(const char *log_path) {
    static const char suffix[] = ".projects.log";
    size_t length = strlen(log_path);
    if (length > SIZE_MAX - sizeof(suffix)) {
        fprintf(stderr, "[PROFILE] Project map path is too long\n");
        return false;
    }
    char *path = malloc(length + sizeof(suffix));
    if (!path) {
        fprintf(stderr, "[PROFILE] Could not allocate project map path\n");
        return false;
    }
    memcpy(path, log_path, length);
    memcpy(path + length, suffix, sizeof(suffix));
#ifdef _WIN32
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_BINARY, _S_IREAD | _S_IWRITE);
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW | O_NONBLOCK, 0600);
#endif
    if (fd < 0) {
        fprintf(stderr, "[PROFILE] Cannot open project map '%s': %s\n", path, strerror(errno));
        free(path);
        return false;
    }
#ifndef _WIN32
    struct stat info;
    if (fstat(fd, &info) != 0) {
        fprintf(stderr, "[PROFILE] Cannot inspect project map '%s': %s\n", path, strerror(errno));
        close(fd);
        free(path);
        return false;
    }
    if (!S_ISREG(info.st_mode) || info.st_uid != geteuid() ||
        (info.st_mode & (S_IRWXG | S_IRWXO))) {
        fprintf(stderr, "[PROFILE] Project map '%s' must be owned by this user with no group/other access\n", path);
        close(fd);
        free(path);
        return false;
    }
#endif
    performance_log.project_map = fdopen(fd, "a");
    if (!performance_log.project_map) {
        fprintf(stderr, "[PROFILE] Cannot open project map stream '%s': %s\n", path, strerror(errno));
        close(fd);
        free(path);
        return false;
    }
    fprintf(stderr, "[PROFILE] Private project map: %s\n", path);
    free(path);
    return true;
}

static bool performance_write_path(FILE *file, const char *path) {
    if (fputc('"', file) == EOF) return false;
    for (const unsigned char *p = (const unsigned char *)path; *p; p++) {
        if (*p == '"' || *p == '\\') {
            if (fputc('\\', file) == EOF || fputc(*p, file) == EOF) return false;
        } else if (*p < 32 || *p >= 127) {
            if (fprintf(file, "\\x%02x", (unsigned)*p) < 0) return false;
        } else if (fputc(*p, file) == EOF) return false;
    }
    return fputc('"', file) != EOF;
}

static bool performance_open(void) {
    const char *path = getenv("REDEN_PROFILE_LOG");
    if (!path || !*path) return true;
    performance_log.file = fopen(path, "a");
    if (!performance_log.file) {
        fprintf(stderr, "[PROFILE] Cannot open log '%s': %s\n", path, strerror(errno));
        return false;
    }
    performance_log.started_ns = performance_now_ns();
    if (!performance_log.started_ns) {
        fclose(performance_log.file);
        performance_log.file = NULL;
        return false;
    }
#ifdef _WIN32
    FILETIME wall_ft;
    GetSystemTimeAsFileTime(&wall_ft);
    ULARGE_INTEGER wall_ticks;
    wall_ticks.LowPart = wall_ft.dwLowDateTime;
    wall_ticks.HighPart = wall_ft.dwHighDateTime;
    uint64_t unix_100ns = wall_ticks.QuadPart - UINT64_C(116444736000000000);
    intmax_t wall_sec = (intmax_t)(unix_100ns / UINT64_C(10000000));
    long wall_nsec = (long)((unix_100ns % UINT64_C(10000000)) * 100);
    unsigned long session_pid = (unsigned long)GetCurrentProcessId();
#else
    struct timespec wall;
    if (timespec_get(&wall, TIME_UTC) != TIME_UTC) {
        fprintf(stderr, "[PROFILE] Cannot identify profiling session: %s\n", strerror(errno));
        performance_stop();
        return false;
    }
    intmax_t wall_sec = (intmax_t)wall.tv_sec;
    long wall_nsec = wall.tv_nsec;
    unsigned long session_pid = (unsigned long)getpid();
#endif
    snprintf(performance_log.session, sizeof(performance_log.session), "%jd-%ld-%lu",
             wall_sec, wall_nsec, session_pid);
    performance_log.sample_ns = performance_log.started_ns;
    lisp_gc_profile_enable(performance_now_ns);
    if (fprintf(performance_log.file, "phase=session version=2 session=%s\n",
                performance_log.session) < 0 ||
        fflush(performance_log.file) != 0) {
        performance_write_failure();
        return true;
    }
    if (!performance_open_project_map(path)) {
        performance_stop();
        return false;
    }
    fprintf(stderr, "[PROFILE] Logging to %s\n", path);
    return true;
}

static void performance_overhead(const char *operation, uint64_t duration) {
    PerformanceLog *p = &performance_log;
    if (!p->file) return;
    uint64_t now = performance_now_ns();
    int written = fprintf(p->file,
        "phase=profiler project=%" PRIu64 " operation=%s elapsed_ms=%.3f overhead_ms=%.3f\n",
        p->project, operation, performance_elapsed(p->started_ns, now) / 1000000.0,
        duration / 1000000.0);
    if (written < 0 || fflush(p->file) != 0) performance_write_failure();
}

static void performance_sample(const char *phase) {
    PerformanceLog *p = &performance_log;
    if (!p->file) return;
    uint64_t now = performance_now_ns();
    lisp_gc_profile gc = lisp_gc_profile_take();
    lisp_gc_census live = lisp_gc_census_snapshot();
    int written = fprintf(p->file,
        "phase=%s project=%" PRIu64 " elapsed_ms=%.3f interval_ms=%.3f"
        " events=%" PRIu64 " mouse=%" PRIu64 " keyboard=%" PRIu64
        " other=%" PRIu64 " input_overflows=%" PRIu64
        " updates=%" PRIu64 " update_ms=%.3f update_max_ms=%.3f update_gc_ms=%.3f"
        " update_ge_16ms=%" PRIu64 " update_ge_50ms=%" PRIu64
        " update_allocated=%" PRIu64 " update_freed=%" PRIu64
        " renders=%" PRIu64 " render_ms=%.3f render_max_ms=%.3f render_gc_ms=%.3f"
        " render_real_ms=%.3f render_ge_16ms=%" PRIu64 " render_ge_50ms=%" PRIu64
        " render_allocated=%" PRIu64 " render_freed=%" PRIu64
        " input_to_present_count=%" PRIu64 " input_to_present_ms=%.3f input_to_present_max_ms=%.3f"
        " gc_scans=%" PRIu64 " gc_failed=%" PRIu64 " gc_empty=%" PRIu64
        " gc_scanned=%" PRIu64 " gc_reclaimed=%" PRIu64 " allocated=%" PRIu64 " freed=%" PRIu64
        " gc_ms=%.3f gc_max_ms=%.3f gc_lt_1ms=%" PRIu64 " gc_1_5ms=%" PRIu64
        " gc_5_20ms=%" PRIu64 " gc_ge_20ms=%" PRIu64
        " live_objects=%zu live_bool=%zu live_number=%zu live_string=%zu"
        " live_symbol=%zu live_cons=%zu live_function=%zu live_builtin=%zu"
        " live_entity_value=%zu live_env=%zu live_entity=%zu live_other=%zu\n",
        phase, p->project, performance_elapsed(p->started_ns, now) / 1000000.0,
        performance_elapsed(p->sample_ns, now) / 1000000.0,
        p->events, p->mouse_events, p->keyboard_events, p->other_events, p->overflows,
        p->updates, p->update_ns / 1000000.0, p->update_max_ns / 1000000.0,
        p->update_gc_ns / 1000000.0, p->update_16ms, p->update_50ms,
        p->update_allocated, p->update_freed,
        p->renders, p->render_ns / 1000000.0, p->render_max_ns / 1000000.0,
        p->render_gc_ns / 1000000.0, p->render_real_ns / 1000000.0,
        p->render_16ms, p->render_50ms, p->render_allocated, p->render_freed,
        p->input_to_present_count,
        p->input_to_present_ns / 1000000.0, p->input_to_present_max_ns / 1000000.0,
        gc.collections, gc.failed, gc.empty, gc.scanned, gc.reclaimed, gc.allocated, gc.freed,
        gc.elapsed_ns / 1000000.0, gc.max_ns / 1000000.0,
        gc.under_1ms, gc.under_5ms, gc.under_20ms, gc.at_least_20ms,
        live.total, live.values[LISP_BOOL], live.values[LISP_NUMBER], live.values[LISP_STRING],
        live.values[LISP_SYMBOL], live.values[LISP_CONS], live.values[LISP_FUNCTION],
        live.values[LISP_BUILTIN], live.values[LISP_ENTITY], live.environments,
        live.entities, live.other_values + live.values[LISP_NIL]);
    if (written < 0 || fflush(p->file) != 0) {
        performance_write_failure();
        return;
    }
    performance_overhead("sample", performance_elapsed(now, performance_now_ns()));
    if (!p->file) return;
    p->sample_ns = now;
    p->events = p->mouse_events = p->keyboard_events = p->other_events = p->overflows = 0;
    p->updates = p->update_ns = p->update_max_ns = 0;
    p->renders = p->render_ns = p->render_max_ns = 0;
    p->update_gc_ns = p->render_gc_ns = 0;
    p->update_16ms = p->update_50ms = p->render_16ms = p->render_50ms = 0;
    p->update_allocated = p->update_freed = p->render_allocated = p->render_freed = 0;
    p->render_real_ns = 0;
    p->input_to_present_count = p->input_to_present_ns = p->input_to_present_max_ns = 0;
}

static PerformanceProjectStart performance_project_start(void) {
    PerformanceProjectStart start = {0};
    if (performance_log.file) {
        uint64_t overhead_start = performance_now_ns();
        start.live = lisp_gc_live_objects();
        start.gc_ns = lisp_gc_profile_elapsed_ns();
        start.started_ns = performance_now_ns();
        start.overhead_ns = performance_elapsed(overhead_start, start.started_ns);
    }
    return start;
}

static void performance_project_finish(PerformanceProjectStart start, bool success,
                                       const char *path) {
    PerformanceLog *p = &performance_log;
    if (!p->file) return;
    uint64_t now = performance_now_ns();
    uint64_t gc = lisp_gc_profile_elapsed_ns() - start.gc_ns;
    size_t live = lisp_gc_live_objects();
    if (success) p->project++;
    int mapped = fprintf(p->project_map, "session=%s project=%" PRIu64 " status=%s path=",
                         p->session, p->project, success ? "loaded" : "failed");
    if (mapped < 0 || !performance_write_path(p->project_map, path) ||
        fputc('\n', p->project_map) == EOF || fflush(p->project_map) != 0) {
        fprintf(stderr, "[PROFILE] Could not write private project map: %s\n", strerror(errno));
        performance_stop();
        return;
    }
    int written = fprintf(p->file,
        "phase=project project=%" PRIu64 " status=%s elapsed_ms=%.3f"
        " launch_ms=%.3f launch_gc_ms=%.3f live_before=%zu live_after=%zu\n",
        p->project, success ? "loaded" : "failed",
        performance_elapsed(p->started_ns, now) / 1000000.0,
        performance_elapsed(start.started_ns, now) / 1000000.0, gc / 1000000.0,
        start.live, live);
    if (written < 0 || fflush(p->file) != 0) {
        performance_write_failure();
        return;
    }
    performance_overhead("project", start.overhead_ns +
                         performance_elapsed(now, performance_now_ns()));
}

static void performance_input(const InputState *input, uint32_t previous_count) {
    PerformanceLog *p = &performance_log;
    if (!p->file) return;
    if (!p->input_started_ns) p->input_started_ns = performance_now_ns();
    if (previous_count > input->event_count) previous_count = input->event_count;
    p->events += input->event_count - previous_count;
    if (input->event_overflowed) p->overflows++;
    for (uint32_t i = previous_count; i < input->event_count; i++) {
        InputEventType type = input->events[i].type;
        if (type >= INPUT_EVENT_MOUSE_MOVED && type <= INPUT_EVENT_MOUSE_WHEEL)
            p->mouse_events++;
        else if (type >= INPUT_EVENT_KEY_PRESSED && type <= INPUT_EVENT_TEXT_INPUT)
            p->keyboard_events++;
        else
            p->other_events++;
    }
}

static void performance_record(uint64_t start, lisp_gc_profile gc_start, uint64_t *count,
                               uint64_t *total, uint64_t *maximum, uint64_t *gc_total,
                               uint64_t *slow16, uint64_t *slow50,
                               uint64_t *allocated, uint64_t *freed) {
    if (!performance_log.file) return;
    uint64_t elapsed = performance_elapsed(start, performance_now_ns());
    (*count)++;
    *total += elapsed;
    if (elapsed > *maximum) *maximum = elapsed;
    lisp_gc_profile gc = lisp_gc_profile_current();
    *gc_total += gc.elapsed_ns - gc_start.elapsed_ns;
    *allocated += gc.allocated - gc_start.allocated;
    *freed += gc.freed - gc_start.freed;
    if (elapsed >= UINT64_C(16000000)) (*slow16)++;
    if (elapsed >= UINT64_C(50000000)) (*slow50)++;
}

static void performance_input_presented(void) {
    PerformanceLog *p = &performance_log;
    if (!p->file || !p->input_started_ns) return;
    uint64_t elapsed = performance_elapsed(p->input_started_ns, performance_now_ns());
    p->input_to_present_count++;
    p->input_to_present_ns += elapsed;
    if (elapsed > p->input_to_present_max_ns) p->input_to_present_max_ns = elapsed;
    p->input_started_ns = 0;
}

static void performance_maybe_sample(void) {
    if (!performance_log.file) return;
    uint64_t now = performance_now_ns();
    if (performance_elapsed(performance_log.sample_ns, now) >= UINT64_C(1000000000))
        performance_sample("activity");
}

static void performance_close(void) {
    if (!performance_log.file) return;
    performance_sample("shutdown");
    lisp_gc_profile_enable(NULL);
    if (performance_log.file && fclose(performance_log.file) != 0)
        fprintf(stderr, "[PROFILE] Could not close performance log: %s\n", strerror(errno));
    if (performance_log.project_map && fclose(performance_log.project_map) != 0)
        fprintf(stderr, "[PROFILE] Could not close project map: %s\n", strerror(errno));
    performance_log.file = NULL;
    performance_log.project_map = NULL;
}

/*
 * MAIN.C - RedFountainEngine Game Loop
 *
 * Demonstrates:
 *  - File watcher for hot-reload
 *  - Game loop with input polling
 *  - Lisp environment persistence
 *  - Live editing of .real files
 *  - Pluggable platform modules (renderer, file-io, etc.) loaded from config
 *
 * main.c knows nothing about renderer, file-io or any specific module.
 * It iterates the platform module registry and loads modules selected
 * by examples/config/engine.real.
 */

static lisp_value *headless_random(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || !args || args->type != LISP_NIL) {
        lisp_transaction_error("random-u32 expects no arguments and a game context");
        return lisp_nil();
    }
    ctx->rng_state = ctx->rng_state * UINT32_C(1664525) + UINT32_C(1013904223);
    return lisp_number((double)ctx->rng_state);
}

static lisp_value *simulation_time(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || !args || args->type != LISP_NIL) {
        lisp_transaction_error("simulation-time-us expects no arguments and a game context");
        return lisp_nil();
    }
    return lisp_number((double)ctx->simulation_time_us);
}

static lisp_value *simulation_step(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || !args || args->type != LISP_NIL) {
        lisp_transaction_error("simulation-step-us expects no arguments and a game context");
        return lisp_nil();
    }
    return lisp_number((double)ctx->step_us);
}

/* --- Config helpers --- */

/* Find a top-level entry in the config S-expression by key symbol. */
static lisp_value *config_find_entry(lisp_value *config, const char *key) {
    if (!config || config->type != LISP_CONS) return NULL;
    for (lisp_value *cur = config; cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *entry = cur->data.cons.car;
        if (entry->type == LISP_CONS &&
            entry->data.cons.car->type == LISP_SYMBOL &&
            strcmp(entry->data.cons.car->data.symbol, key) == 0) {
            return entry;
        }
    }
    return NULL;
}

/* Return the list of module names from the (modules ...) config entry.
 * Each entry is either a bare symbol (renderer) or a list ((renderer "sdl3")). */
static lisp_value *config_get_modules(lisp_value *config) {
    lisp_value *mod_entry = config_find_entry(config, "modules");
    if (!mod_entry) return NULL;
    if (mod_entry->data.cons.cdr->type != LISP_CONS) return NULL;
    return mod_entry->data.cons.cdr; /* the list of module specifiers */
}

/* Check whether a module name appears in the modules list. */
static bool config_module_enabled(lisp_value *modules, const char *name) {
    if (!modules || modules->type != LISP_CONS) return false;
    for (lisp_value *cur = modules; cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        lisp_value *entry = cur->data.cons.car;
        const char *entry_name = NULL;
        if (entry->type == LISP_SYMBOL) {
            entry_name = entry->data.symbol;
        } else if (entry->type == LISP_CONS &&
                   entry->data.cons.car->type == LISP_SYMBOL) {
            entry_name = entry->data.cons.car->data.symbol;
        }
        if (entry_name && strcmp(entry_name, name) == 0) return true;
    }
    return false;
}

/* Call an optional zero-argument REAL entry point. Errors are reported but do
 * not stop the loop; lisp_eval clears its error flag at the next top-level
 * call, so the game keeps running with the previous bindings. */
static bool game_call_real(GameContext *ctx, const char *name) {
    if (!ctx || !name || !lisp_env_contains(ctx->game_env, name, false)) return false;
    lisp_value *fn = lisp_env_lookup(ctx->game_env, name);
    if (!fn || !lisp_is_callable(fn)) {
        fprintf(stderr, "[GAME] %s must be callable\n", name);
        return false;
    }
    /* Release the retained callable and result at the same GC safe point. */
    lisp_gc_pause();
    lisp_retain(fn);
    lisp_value *result = lisp_apply(ctx->game_env, fn, lisp_nil());
    lisp_release(&result);
    lisp_release(&fn);
    lisp_gc_resume();
    bool ok = !lisp_error_occurred();
    if (!ok)
        fprintf(stderr, "[GAME] REAL %s failed\n", name);
    return ok;
}

static lisp_value *launch_project(lisp_env *env, lisp_value *args);

static bool game_call_world_hook(GameContext *ctx, const char *name) {
    if (!ctx || !name) return false;
    lisp_value *result = NULL;
    lisp_gc_pause();
    bool ok = real_vm_world_call_hook(ctx->game_env, name, &result);
    if (result) lisp_release(&result);
    lisp_gc_resume();
    if (!ok) fprintf(stderr, "[GAME] compiled world %s failed\n", name);
    return ok;
}

/* Run the project-owned terminal entry point once for the Arbiter Reden
 * Command. Console I/O primitives are in C; the reading loop and all command
 * policy stay in the project's REAL code. */
static bool game_run_console(GameContext *ctx) {
    if (!ctx) return false;
    if (real_vm_world_active()) {
        if (!real_vm_world_has_label("console-main")) {
            fprintf(stderr,
                    "[ARC] Arbiter Reden Command: project does not define console-main\n");
            return false;
        }
        return game_call_world_hook(ctx, "console-main");
    }
    if (!lisp_env_contains(ctx->game_env, "console-main", false)) {
        fprintf(stderr,
                "[ARC] Arbiter Reden Command: project does not define console-main\n");
        return false;
    }
    lisp_value *fn = lisp_env_lookup(ctx->game_env, "console-main");
    if (!fn || !lisp_is_callable(fn)) {
        fprintf(stderr,
                "[ARC] Arbiter Reden Command: console-main must be callable\n");
        return false;
    }
    return game_call_real(ctx, "console-main");
}

void game_process_pending_launch(GameContext *ctx) {
    if (!ctx || !pending_launch_path[0]) return;
    char path[sizeof(pending_launch_path)];
    snprintf(path, sizeof(path), "%s", pending_launch_path);
    pending_launch_path[0] = '\0';
    real_vm_world_stop();
    lisp_value *value = lisp_string(path);
    lisp_value *args = lisp_cons(value, lisp_nil());
    lisp_release(&value);
    lisp_gc_pause();
    lisp_value *result = launch_project(ctx->game_env, args);
    lisp_release(&result);
    lisp_release(&args);
    lisp_gc_resume();
}

/* The only lifecycle calls made by C into project/bootstrap REAL are the
 * bootstrap-defined hooks. */
static bool game_bootstrap_start_project(GameContext *ctx) {
    if (!ctx) return false;
    const char *hook = "engine-start";
    if (lisp_env_contains(ctx->game_env, "runtime-bootstrap", false))
        hook = "runtime-bootstrap";
    else if (!lisp_env_contains(ctx->game_env, "engine-start", false))
        return false;
    lisp_value *start = lisp_env_lookup(ctx->game_env, hook);
    if (!lisp_is_callable(start)) return false;
    lisp_gc_pause();
    lisp_retain(start);
    lisp_value *result = lisp_apply(ctx->game_env, start, lisp_nil());
    bool ok = !lisp_error_occurred() && result && result->type == LISP_BOOL &&
              result->data.boolean;
    lisp_release(&result);
    lisp_release(&start);
    lisp_gc_resume();
    return ok && !lisp_error_occurred();
}

static void game_clear_project_watches(GameContext *ctx) {
    if (!ctx) return;
    if (ctx->io) {
        for (int i = 0; i < ctx->project_watched_count; i++)
            io_unwatch_file(ctx->io, ctx->project_watched[i]);
    }
    ctx->project_watched_count = 0;
}

static bool game_add_project_watch(GameContext *ctx, const char *path) {
    if (!ctx || !path) return false;
    if (ctx->io && !io_watch_file(ctx->io, path)) return false;
    if (ctx->project_watched_count >= PROJECT_FILES_MAX) {
        fprintf(stderr, "[GAME] Too many watched project files\n");
        return false;
    }
    snprintf(ctx->project_watched[ctx->project_watched_count++],
             sizeof(ctx->project_watched[0]), "%s", path);
    return true;
}

static void game_clear_project_context(GameContext *ctx) {
    if (!ctx) return;
    ctx->project_root[0] = '\0';
    ctx->project_id[0] = '\0';
    ctx->project_title[0] = '\0';
    ctx->project_manifest[0] = '\0';
    ctx->project_save_schema = 1;
    ctx->project_pinned = false;
}

static bool game_load_manifest_project(GameContext *ctx, const char *manifest_path,
                                       ProjectManifest *manifest,
                                       char *project_root, size_t root_size) {
    (void)ctx;
    if (!project_read_manifest(manifest_path, manifest)) return false;
    if (!project_manifest_root(manifest_path, project_root, root_size)) {
        fprintf(stderr, "[GAME] Could not resolve project root: %s\n", manifest_path);
        return false;
    }
    return true;
}

static bool game_try_compiled_launch(GameContext *ctx, const char *manifest_path) {
    if (!ctx || !manifest_path || !ctx->game_env) return false;
    if (!lisp_env_contains(ctx->game_env, "engine-compiled-launch", false))
        return false;
    lisp_value *fn = lisp_env_lookup(ctx->game_env, "engine-compiled-launch");
    if (!fn || !lisp_is_callable(fn)) return false;
    lisp_value *path = lisp_string(manifest_path);
    lisp_value *arglist = lisp_cons(path, lisp_nil());
    lisp_release(&path);
    lisp_gc_pause();
    lisp_retain(fn);
    lisp_value *result = lisp_apply(ctx->game_env, fn, arglist);
    bool ok = !lisp_error_occurred() && result &&
              result->type == LISP_BOOL && result->data.boolean;
    lisp_release(&result);
    lisp_release(&fn);
    lisp_release(&arglist);
    if (lisp_error_occurred()) {
        lisp_clear_error();
        ok = false;
    }
    lisp_gc_resume();
    return ok;
}

/* Metal: switch the running game to another REAL file or project manifest. The
 * launcher (which is REAL) computes the path; C only swaps watched files and
 * reloads them. Legacy single-file projects keep working. */
static lisp_value *launch_project(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_CONS || args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("launch-project expects exactly one string path");
        return lisp_nil();
    }
    const char *path = args->data.cons.car->data.string;
    if (strlen(path) >= sizeof(ctx->game_file)) {
        lisp_transaction_error("launch-project: path is too long");
        return lisp_nil();
    }
    if (real_vm_world_active()) {
        snprintf(pending_launch_path, sizeof(pending_launch_path), "%s", path);
        return lisp_bool(true);
    }
    PerformanceProjectStart profile_start = performance_project_start();
    char previous_path[sizeof(ctx->game_file)];
    char previous_root[sizeof(ctx->project_root)];
    char previous_id[sizeof(ctx->project_id)];
    char previous_title[sizeof(ctx->project_title)];
    char previous_manifest[sizeof(ctx->project_manifest)];
    int previous_schema = ctx->project_save_schema;
    bool previous_pinned = ctx->project_pinned;
    char previous_watched[PROJECT_FILES_MAX][PROJECT_PATH_MAX];
    int previous_watched_count = ctx->project_watched_count;
    memcpy(previous_path, ctx->game_file, sizeof(previous_path));
    memcpy(previous_root, ctx->project_root, sizeof(previous_root));
    memcpy(previous_id, ctx->project_id, sizeof(previous_id));
    memcpy(previous_title, ctx->project_title, sizeof(previous_title));
    memcpy(previous_manifest, ctx->project_manifest, sizeof(previous_manifest));
    if (previous_watched_count > 0)
        memcpy(previous_watched, ctx->project_watched,
               (size_t)previous_watched_count * sizeof(previous_watched[0]));

    char manifest_path[PROJECT_PATH_MAX];
    bool is_manifest = project_spec_to_manifest(path, manifest_path, sizeof(manifest_path));
    game_clear_project_watches(ctx);
    lisp_value *result = NULL;
    bool ok = false;
    if (is_manifest) {
        ProjectManifest manifest;
        char root[PROJECT_PATH_MAX];
        if (!game_load_manifest_project(ctx, manifest_path, &manifest, root, sizeof(root))) {
            performance_project_finish(profile_start, false, path);
            lisp_transaction_error("launch-project: invalid project manifest");
            return lisp_nil();
        }
        snprintf(ctx->project_root, sizeof(ctx->project_root), "%s", root);
        snprintf(ctx->project_id, sizeof(ctx->project_id), "%s", manifest.id);
        snprintf(ctx->project_title, sizeof(ctx->project_title), "%s", manifest.title);
        snprintf(ctx->project_manifest, sizeof(ctx->project_manifest), "%s", manifest_path);
        ctx->project_save_schema = manifest.save_schema;
        const char *paths[PROJECT_FILES_MAX];
        char resolved[PROJECT_FILES_MAX][PROJECT_PATH_MAX];
        for (int i = 0; i < manifest.file_count; i++) {
            if (!project_join_path(root, manifest.files[i], resolved[i], sizeof(resolved[i]))) {
                fprintf(stderr, "[GAME] Project file path is too long: %s\n", manifest.files[i]);
                snprintf(ctx->project_root, sizeof(ctx->project_root), "%s", previous_root);
                snprintf(ctx->project_id, sizeof(ctx->project_id), "%s", previous_id);
                snprintf(ctx->project_title, sizeof(ctx->project_title), "%s", previous_title);
                snprintf(ctx->project_manifest, sizeof(ctx->project_manifest), "%s", previous_manifest);
                ctx->project_save_schema = previous_schema;
                ctx->project_pinned = previous_pinned;
                for (int j = 0; j < previous_watched_count; j++)
                    game_add_project_watch(ctx, previous_watched[j]);
                performance_project_finish(profile_start, false, path);
                lisp_transaction_error("launch-project: project file path is too long");
                return lisp_nil();
            }
            paths[i] = resolved[i];
        }
        if (game_try_compiled_launch(ctx, manifest_path)) {
            result = lisp_bool(true);
            ok = true;
        } else {
            result = lisp_reload_files(ctx->game_env, paths,
                                       (size_t)manifest.file_count, NULL, NULL);
        }
        if (result) {
            ok = game_add_project_watch(ctx, manifest_path);
            for (int i = 0; ok && i < manifest.file_count; i++)
                ok = game_add_project_watch(ctx, resolved[i]);
            if (!ok) {
                lisp_release(&result);
                result = NULL;
                game_clear_project_watches(ctx);
            }
        }
        if (result) {
            snprintf(ctx->game_file, sizeof(ctx->game_file), "%s", manifest_path);
            ctx->project_pinned = false;
        }
    } else if (ctx->project_pinned) {
        result = lisp_reload_file(ctx->game_env, path);
        if (result) {
            snprintf(ctx->game_file, sizeof(ctx->game_file), "%s", path);
            ok = game_add_project_watch(ctx, ctx->game_file);
            if (!ok) {
                lisp_release(&result);
                result = NULL;
            }
        }
    } else {
        game_clear_project_context(ctx);
        snprintf(ctx->game_file, sizeof(ctx->game_file), "%s", path);
        result = lisp_reload_file(ctx->game_env, ctx->game_file);
        if (result) {
            ok = game_add_project_watch(ctx, ctx->game_file);
            if (!ok) {
                lisp_release(&result);
                result = NULL;
            }
        }
    }
    if (!result || !ok) {
        if (result) lisp_release(&result);
        game_clear_project_watches(ctx);
        snprintf(ctx->game_file, sizeof(ctx->game_file), "%s", previous_path);
        snprintf(ctx->project_root, sizeof(ctx->project_root), "%s", previous_root);
        snprintf(ctx->project_id, sizeof(ctx->project_id), "%s", previous_id);
        snprintf(ctx->project_title, sizeof(ctx->project_title), "%s", previous_title);
        snprintf(ctx->project_manifest, sizeof(ctx->project_manifest), "%s", previous_manifest);
        ctx->project_save_schema = previous_schema;
        ctx->project_pinned = previous_pinned;
        for (int j = 0; j < previous_watched_count; j++)
            game_add_project_watch(ctx, previous_watched[j]);
        performance_project_finish(profile_start, false, path);
        lisp_transaction_error("launch-project: could not load the project");
        return lisp_nil();
    }
    lisp_release(&result);
    performance_project_finish(profile_start, true, path);
    printf("[GAME] Launched project: %s\n", path);
    return lisp_bool(true);
}

/* Load a REAL source file into the persistent game environment. Unlike the
 * ordinary load-file builtin this deliberately targets ctx->game_env, so a
 * bootstrap helper may lazily install modules from inside a function call. */
static lisp_value *game_load_engine_file(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || !ctx->game_env || args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("engine-load-file expects exactly one string path");
        return lisp_nil();
    }
    lisp_value *loaded = lisp_load_file_into_env(ctx->game_env,
                                                 args->data.cons.car->data.string);
    if (!loaded) return lisp_nil();
    lisp_release(&loaded);
    return lisp_bool(true);
}

static bool game_ensure_directory(const char *path) {
    if (!path || !*path) return false;
    char temp[2048];
    if (strlen(path) >= sizeof(temp)) return false;
    snprintf(temp, sizeof(temp), "%s", path);
    size_t length = strlen(temp);
    while (length > 1 && (temp[length - 1] == '/' || temp[length - 1] == '\\'))
        temp[--length] = '\0';
    for (char *p = temp + 1; *p; p++) {
        if (*p != '/' && *p != '\\') continue;
        char saved = *p;
        *p = '\0';
#ifdef _WIN32
        _mkdir(temp);
#else
        mkdir(temp, 0700);
#endif
        *p = saved;
    }
#ifdef _WIN32
    if (_mkdir(temp) == 0) return true;
#else
    if (mkdir(temp, 0700) == 0) return true;
#endif
    struct stat st;
    return stat(temp, &st) == 0 && (st.st_mode & S_IFDIR);
}

static uint64_t game_hash_text(const char *text) {
    uint64_t hash = 1469598103934665603ULL;
    for (const unsigned char *p = (const unsigned char *)text; p && *p; p++) {
        hash ^= (uint64_t)*p;
        hash *= 1099511628211ULL;
    }
    return hash;
}

static lisp_value *game_cache_path(lisp_env *env, lisp_value *args) {
    (void)env;
    if (!args || args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("engine-cache-path expects one string key");
        return lisp_nil();
    }
    char base[1536] = "";
    const char *override = getenv("REDEN_CACHE_DIR");
    if (override && *override) {
        snprintf(base, sizeof(base), "%s", override);
    } else {
#ifdef _WIN32
        const char *local = getenv("LOCALAPPDATA");
        if (local && *local)
            snprintf(base, sizeof(base), "%s\\RedFountainEngine\\Cache", local);
#else
        const char *xdg = getenv("XDG_CACHE_HOME");
        if (xdg && *xdg) {
            snprintf(base, sizeof(base), "%s/RedFountainEngine", xdg);
        } else {
            const char *home = getenv("HOME");
            if (home && *home)
                snprintf(base, sizeof(base), "%s/.cache/RedFountainEngine", home);
        }
#endif
    }
    if (!base[0]) snprintf(base, sizeof(base), ".redenfountain-cache");
    if (!game_ensure_directory(base)) {
        lisp_transaction_error("engine-cache-path: could not create cache directory");
        return lisp_nil();
    }
    uint64_t hash = game_hash_text(args->data.cons.car->data.string);
    char path[2048];
    int written = snprintf(path, sizeof(path), "%s/world-%016" PRIx64 ".rvm",
                           base, hash);
    if (written <= 0 || (size_t)written >= sizeof(path)) {
        lisp_transaction_error("engine-cache-path: cache path is too long");
        return lisp_nil();
    }
    return lisp_string(path);
}

static bool game_safe_config_name(const char *name) {
    if (!name || !*name || strlen(name) > 128) return false;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return false;
    for (const char *p = name; *p; p++) {
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' ||
              *p == '.'))
            return false;
    }
    return true;
}

static lisp_value *game_user_config_path(lisp_env *env, lisp_value *args) {
    (void)env;
    if (!args || args->type != LISP_CONS ||
        args->data.cons.car->type != LISP_STRING) {
        lisp_transaction_error("engine-user-config-path expects (name [create])");
        return lisp_nil();
    }
    const char *name = args->data.cons.car->data.string;
    if (!game_safe_config_name(name)) {
        lisp_transaction_error("engine-user-config-path: invalid config file name");
        return lisp_nil();
    }
    bool create_dir = false;
    lisp_value *rest = args->data.cons.cdr;
    if (rest->type == LISP_CONS) {
        if (rest->data.cons.car->type != LISP_BOOL ||
            rest->data.cons.cdr->type != LISP_NIL) {
            lisp_transaction_error("engine-user-config-path: create flag must be a boolean");
            return lisp_nil();
        }
        create_dir = rest->data.cons.car->data.boolean;
    } else if (rest->type != LISP_NIL) {
        lisp_transaction_error("engine-user-config-path expects (name [create])");
        return lisp_nil();
    }
    char base[1536] = "";
    const char *override = getenv("REDEN_CONFIG_DIR");
    if (override && *override) {
        snprintf(base, sizeof(base), "%s", override);
    } else {
#ifdef _WIN32
        const char *appdata = getenv("APPDATA");
        if (appdata && *appdata)
            snprintf(base, sizeof(base), "%s/RedFountainEngine", appdata);
        else {
            const char *home = getenv("USERPROFILE");
            if (home && *home)
                snprintf(base, sizeof(base), "%s/.config/RedFountainEngine", home);
        }
#elif defined(__APPLE__)
        const char *home = getenv("HOME");
        if (home && *home)
            snprintf(base, sizeof(base),
                     "%s/Library/Application Support/RedFountainEngine", home);
#else
        const char *xdg = getenv("XDG_CONFIG_HOME");
        if (xdg && *xdg)
            snprintf(base, sizeof(base), "%s/RedFountainEngine", xdg);
        else {
            const char *home = getenv("HOME");
            if (home && *home)
                snprintf(base, sizeof(base), "%s/.config/RedFountainEngine", home);
        }
#endif
    }
    if (!base[0]) snprintf(base, sizeof(base), ".redenfountain-config");
    if (create_dir && !game_ensure_directory(base)) {
        lisp_transaction_error("engine-user-config-path: could not create config directory");
        return lisp_nil();
    }
    char path[2048];
    int written = snprintf(path, sizeof(path), "%s/%s", base, name);
    if (written <= 0 || (size_t)written >= sizeof(path)) {
        lisp_transaction_error("engine-user-config-path: config path is too long");
        return lisp_nil();
    }
    return lisp_string(path);
}

static lisp_value *game_source_stamp(lisp_env *env, lisp_value *args) {
    (void)env;
    if (!args || args->type != LISP_CONS ||
        args->data.cons.cdr->type != LISP_NIL) {
        lisp_transaction_error("engine-source-stamp expects one path list");
        return lisp_nil();
    }
    lisp_value *paths = args->data.cons.car;
    if (!paths || (paths->type != LISP_CONS && paths->type != LISP_NIL)) {
        lisp_transaction_error("engine-source-stamp expects a path list");
        return lisp_nil();
    }
    size_t count = 0;
    for (lisp_value *cur = paths; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        if (cur->data.cons.car->type != LISP_STRING) {
            lisp_transaction_error("engine-source-stamp expects a list of paths");
            return lisp_nil();
        }
        count++;
    }
    size_t capacity = (count + 1) * (PROJECT_PATH_MAX + 96);
    char *buffer = malloc(capacity);
    if (!buffer) {
        lisp_transaction_error("engine-source-stamp: out of memory");
        return lisp_nil();
    }
    size_t offset = 0;
    buffer[0] = '\0';
    for (lisp_value *cur = paths; cur && cur->type == LISP_CONS;
         cur = cur->data.cons.cdr) {
        const char *path = cur->data.cons.car->data.string;
        real_stat_struct st;
#ifdef _WIN32
        int rc = _stat64(path, &st);
#else
        int rc = stat(path, &st);
#endif
        int written;
        if (rc != 0) {
            written = snprintf(buffer + offset, capacity - offset,
                               "%s:missing;", path);
        } else {
            struct timespec mtime = REAL_STAT_MTIME(&st);
            written = snprintf(buffer + offset, capacity - offset,
                               "%s:%lld:%ld:%lld;", path,
                               (long long)mtime.tv_sec, mtime.tv_nsec,
                               (long long)st.st_size);
        }
        if (written < 0 || offset + (size_t)written >= capacity) {
            free(buffer);
            lisp_transaction_error("engine-source-stamp: stamp is too large");
            return lisp_nil();
        }
        offset += (size_t)written;
    }
    lisp_value *result = lisp_string(buffer);
    free(buffer);
    return result;
}

static lisp_value *current_project(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_NIL) {
        lisp_transaction_error("engine-current-project expects no arguments and a game context");
        return lisp_nil();
    }
    return lisp_string(ctx->game_file);
}

/* Metal event effect: REAL decides when the application should exit; C
 * performs the underlying window/game-loop state change. */
static lisp_value *request_quit(lisp_env *env, lisp_value *args) {
    GameContext *ctx = lisp_env_host_data(env);
    if (!ctx || args->type != LISP_NIL) {
        lisp_transaction_error("request-quit expects no arguments and a game context");
        return lisp_nil();
    }
    ctx->running = false;
    return lisp_bool(true);
}

/* Run the REAL update hook; only headless ticks advance simulation time. */
static bool game_run_update(GameContext *ctx, bool advance_time) {
    if (!ctx) return false;
    uint64_t started = performance_log.file ? performance_now_ns() : 0;
    lisp_gc_profile gc_started = performance_log.file ? lisp_gc_profile_current() : (lisp_gc_profile){0};
    bool ok = true;
    if (real_vm_world_active() &&
        real_vm_world_has_label("engine-update")) {
        ok = game_call_world_hook(ctx, "engine-update");
        game_process_pending_launch(ctx);
    } else if (!lisp_env_contains(ctx->game_env, "engine-update", false)) {
        fprintf(stderr, "[GAME] Bootstrap does not define engine-update\n");
        ok = false;
    } else {
        lisp_value *update = lisp_env_lookup(ctx->game_env, "engine-update");
        if (!lisp_is_callable(update)) {
            fprintf(stderr, "[GAME] engine-update must be callable\n");
            ok = false;
        } else {
            lisp_gc_pause();
            lisp_retain(update);
            lisp_value *result = lisp_apply(ctx->game_env, update, lisp_nil());
            lisp_release(&result);
            lisp_release(&update);
            lisp_gc_resume();
            if (lisp_error_occurred()) {
                fprintf(stderr, "[GAME] engine-update failed\n");
                ok = false;
            }
        }
    }
    if (ok && advance_time) ctx->simulation_time_us += ctx->step_us;
    performance_record(started, gc_started, &performance_log.updates, &performance_log.update_ns,
                       &performance_log.update_max_ns, &performance_log.update_gc_ns,
                       &performance_log.update_16ms, &performance_log.update_50ms,
                       &performance_log.update_allocated, &performance_log.update_freed);
    return ok;
}

GameContext *game_create(const char *game_file_path, const char *project_manifest,
                         bool headless, bool cli, uint32_t seed, uint32_t step_us) {
    GameContext *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) {
        fprintf(stderr, "[GAME] Could not allocate game context\n");
        return NULL;
    }
    if (strlen(game_file_path) >= sizeof(ctx->game_file)) {
        fprintf(stderr, "[GAME] Game file path is too long\n");
        free(ctx);
        return NULL;
    }
    strncpy(ctx->game_file, game_file_path, sizeof(ctx->game_file) - 1);
    ctx->game_file[sizeof(ctx->game_file) - 1] = '\0';
    ctx->project_save_schema = 1;
    if (project_manifest && *project_manifest) {
        ProjectManifest manifest;
        if (!game_load_manifest_project(ctx, project_manifest, &manifest,
                                        ctx->project_root, sizeof(ctx->project_root))) {
            free(ctx);
            return NULL;
        }
        snprintf(ctx->project_id, sizeof(ctx->project_id), "%s", manifest.id);
        snprintf(ctx->project_title, sizeof(ctx->project_title), "%s", manifest.title);
        snprintf(ctx->project_manifest, sizeof(ctx->project_manifest), "%s", project_manifest);
        ctx->project_save_schema = manifest.save_schema;
        ctx->project_pinned = strcmp(game_file_path, project_manifest) != 0;
    }
    ctx->rng_state = seed;
    ctx->step_us = headless ? (step_us ? step_us : 16667) : 0;
    ctx->platform = platform_create_default();
    if (!ctx->platform) {
        fprintf(stderr, "[GAME] Could not create platform backend\n");
        free(ctx);
        return NULL;
    }
    bool no_host_runtime = headless || cli;
    
    if (!no_host_runtime) {
        ctx->io = malloc(sizeof(*ctx->io));
        if (!ctx->io) {
            fprintf(stderr, "[GAME] Could not allocate I/O context\n");
            free(ctx);
            return NULL;
        }
        io_init(ctx->io, ".");
    
        input_init(&ctx->input);
    }
    
    // Create global Lisp environment
    ctx->game_env = lisp_env_create(lisp_global_env());
    if (!ctx->game_env) {
        game_destroy(ctx);
        return NULL;
    }
    lisp_env_set_host_data(ctx->game_env, ctx);
    /* Deterministic simulation clocks belong to the bounded headless runner;
     * interactive projects are strictly event-driven. */
    lisp_value *random = lisp_builtin(headless_random, "random-u32");
    lisp_env_define(ctx->game_env, "random-u32", random);
    lisp_release(&random);
    if (headless) {
        lisp_value *clock = lisp_builtin(simulation_time, "simulation-time-us");
        lisp_env_define(ctx->game_env, "simulation-time-us", clock);
        lisp_release(&clock);
        clock = lisp_builtin(simulation_step, "simulation-step-us");
        lisp_env_define(ctx->game_env, "simulation-step-us", clock);
        lisp_release(&clock);
    }
    lisp_value *launch = lisp_builtin(launch_project, "launch-project");
    lisp_env_define(ctx->game_env, "launch-project", launch);
    lisp_release(&launch);
    lisp_value *current_project_fn = lisp_builtin(current_project, "engine-current-project");
    lisp_env_define(ctx->game_env, "engine-current-project", current_project_fn);
    lisp_release(&current_project_fn);
    lisp_value *engine_load_fn = lisp_builtin(game_load_engine_file, "engine-load-file");
    lisp_env_define(ctx->game_env, "engine-load-file", engine_load_fn);
    lisp_release(&engine_load_fn);
    lisp_value *cache_fn = lisp_builtin(game_cache_path, "engine-cache-path");
    lisp_env_define(ctx->game_env, "engine-cache-path", cache_fn);
    lisp_release(&cache_fn);
    lisp_value *stamp_fn = lisp_builtin(game_source_stamp, "engine-source-stamp");
    lisp_env_define(ctx->game_env, "engine-source-stamp", stamp_fn);
    lisp_release(&stamp_fn);
    lisp_value *config_path_fn =
        lisp_builtin(game_user_config_path, "engine-user-config-path");
    lisp_env_define(ctx->game_env, "engine-user-config-path", config_path_fn);
    lisp_release(&config_path_fn);
    lisp_value *quit = lisp_builtin(request_quit, "request-quit");
    lisp_env_define(ctx->game_env, "request-quit", quit);
    lisp_release(&quit);
    project_bindings_register(ctx->game_env);
    vessel_bindings_register(ctx->game_env);
    console_bindings_register(ctx->game_env);
    host_bindings_register(ctx->game_env);
    real_vm_bindings_register(ctx->game_env);
    if (lisp_error_occurred()) {
        game_destroy(ctx);
        return NULL;
    }

    // Load engine config as S-expressions (no C YAML parser)
    lisp_value *config = lisp_read_data_file("examples/config/engine.real");
    if (!config) {
        fprintf(stderr, "[GAME] Could not load config: examples/config/engine.real\n");
        game_destroy(ctx);
        return NULL;
    }
    lisp_env_define(ctx->game_env, "engine-config", config);
    lisp_release(&config);

    /* Register stateless math builtins (sin, cos, tan, atan2, sqrt, pow). */
    math_bindings_register(ctx->game_env);

    /* Register stateless input builtins (keyboard, mouse, clipboard). */
    input_bindings_register(ctx->game_env);
    /* Headless/console compiles still need the renderer host API names
     * discoverable by the compiler; the builtins report clean errors if called
     * without a backend. */
    if (headless || cli) {
        extern void renderer_bindings_register(lisp_env *env);
        renderer_bindings_register(ctx->game_env);
    }

    // Load platform modules selected by config.
    // main.c knows nothing about individual modules; it iterates the registry
    // and loads whatever modules the config lists.
    lisp_value *modules = config_get_modules(lisp_env_lookup(ctx->game_env, "engine-config"));
    if (modules && modules->type == LISP_CONS) {
        size_t nmods = platform_module_count();
        for (size_t i = 0; i < nmods; i++) {
            const PlatformModule *mod = platform_module_at(i);
            if (!mod || !mod->name) continue;

            // In headless/console mode, skip graphics modules.
            if ((headless || cli) && strcmp(mod->name, "renderer") == 0) {
                continue;
            }

            // Only load modules listed in config.
            if (!config_module_enabled(modules, mod->name)) continue;

            void *backend = NULL;
            if (!mod->init(&backend, ctx)) {
                fprintf(stderr, "[GAME] Module '%s': init() failed\n", mod->name);
                if (backend && mod->destroy) mod->destroy(&backend);
                continue;
            }
            if (!backend) {
                fprintf(stderr, "[GAME] Module '%s': init() returned no backend\n", mod->name);
                continue;
            }

            if (ctx->module_count >= 16) {
                fprintf(stderr, "[GAME] Too many modules loaded\n");
                mod->destroy(&backend);
                continue;
            }

            ctx->modules[ctx->module_count].backend = backend;
            ctx->modules[ctx->module_count].module = mod;
            ctx->module_count++;

            mod->register_bindings(backend, ctx->game_env);
            printf("[GAME] Module loaded: %s\n", mod->name);
        }
    }

    /* Watch bootstrap/key-config source, but let the REAL bootstrap load and
     * dispatch the selected project. */
    for (size_t i = 0;
         i < sizeof(engine_bootstrap_watch_files) / sizeof(engine_bootstrap_watch_files[0]);
         i++) {
        if (ctx->io && !io_watch_file(ctx->io, engine_bootstrap_watch_files[i])) {
            game_destroy(ctx);
            return NULL;
        }
    }

    printf("[GAME] Loading REAL bootstrap: %s\n", engine_bootstrap);
    lisp_value *bootstrap = lisp_reload_file(ctx->game_env, engine_bootstrap);
    if (!bootstrap) {
        fprintf(stderr, "[GAME] Bootstrap load failed: %s\n", engine_bootstrap);
        game_destroy(ctx);
        return NULL;
    }
    lisp_release(&bootstrap);

    if (!game_bootstrap_start_project(ctx)) {
        fprintf(stderr, "[GAME] Bootstrap failed to launch initial project: %s\n",
                ctx->game_file);
        game_destroy(ctx);
        return NULL;
    }
    
    ctx->running = true;
    
    return ctx;
}

void game_destroy(GameContext *ctx) {
    if (!ctx) return;
    
    // Shut down modules in reverse order.
    for (int i = ctx->module_count - 1; i >= 0; i--) {
        LoadedModule *lm = &ctx->modules[i];
        if (lm->module && lm->module->shutdown) {
            lm->module->shutdown(lm->backend, ctx);
        }
        if (lm->module && lm->module->destroy) {
            lm->module->destroy(&lm->backend);
        }
    }
    ctx->module_count = 0;
    if (ctx->game_env) {
        lisp_env_release(&ctx->game_env);
    }
    if (ctx->io) input_shutdown(&ctx->input);
    if (ctx->io) {
        io_shutdown(ctx->io);
        free(ctx->io);
    }
    platform_destroy(&ctx->platform);
    
    free(ctx);
}

static bool game_update(GameContext *ctx, bool input_activity) {
    if (!ctx) return false;
    bool redraw = false;
    
    if (ctx->io) {
        // Poll for file changes
        io_poll_changes(ctx->io);

        for (size_t i = 0;
             i < sizeof(engine_bootstrap_watch_files) /
                     sizeof(engine_bootstrap_watch_files[0]); i++) {
            const char *path = engine_bootstrap_watch_files[i];
            if (io_check_file_changed(ctx->io, path)) {
                lisp_value *result = lisp_reload_file(ctx->game_env, engine_bootstrap);
                io_clear_file_dirty_flag(ctx->io, path);
                if (result) {
                    lisp_release(&result);
                    if (!game_bootstrap_start_project(ctx))
                        fprintf(stderr, "[GAME] Bootstrap could not restart project after: %s\n",
                                path);
                    redraw = true;
                } else {
                    fprintf(stderr, "[GAME] Core REAL reload failed: %s\n", path);
                }
            }
        }
    
        // Check if the current project (manifest/files or single file) changed.
        bool project_dirty = false;
        for (int i = 0; i < ctx->project_watched_count; i++) {
            const char *watched = ctx->project_watched[i];
            if (io_check_file_changed(ctx->io, watched)) {
                project_dirty = true;
                io_clear_file_dirty_flag(ctx->io, watched);
            }
        }
        if (project_dirty) {
            printf("[GAME] ========== RELOADING GAME FILE ==========\n");
            bool ok = (real_vm_world_active() &&
                       real_vm_world_has_label("engine-reload-project"))
                          ? game_call_world_hook(ctx, "engine-reload-project")
                          : game_call_real(ctx, "engine-reload-project");
            game_process_pending_launch(ctx);
            if (ok) printf("[GAME] ========== RELOAD COMPLETE ==========\n");
            else fprintf(stderr, "[GAME] Bootstrap reload hook failed\n");
            redraw = true;
        }
    }

    if (input_activity) {
        /* Interactive projects update only after input; simulation advances
         * only in the bounded headless runner. */
        game_run_update(ctx, false);
        redraw = true;
    }
    return redraw;
}

void game_render(GameContext *ctx) {
    if (!ctx) return;
    uint64_t started = performance_log.file ? performance_now_ns() : 0;
    lisp_gc_profile gc_started = performance_log.file ? lisp_gc_profile_current() : (lisp_gc_profile){0};

    for (int i = 0; i < ctx->module_count; i++) {
        if (ctx->modules[i].module && ctx->modules[i].module->frame_begin) {
            ctx->modules[i].module->frame_begin(ctx->modules[i].backend);
        }
    }

    /* REAL bootstrap dispatches project rendering and the global overlay. */
    uint64_t real_started = performance_log.file ? performance_now_ns() : 0;
    if (real_vm_world_active() &&
        real_vm_world_has_label("engine-render"))
        game_call_world_hook(ctx, "engine-render");
    else
        game_call_real(ctx, "engine-render");
    game_process_pending_launch(ctx);
    if (performance_log.file)
        performance_log.render_real_ns += performance_elapsed(real_started, performance_now_ns());

    for (int i = 0; i < ctx->module_count; i++) {
        if (ctx->modules[i].module && ctx->modules[i].module->render) {
            ctx->modules[i].module->render(ctx->modules[i].backend);
        }
    }

    for (int i = 0; i < ctx->module_count; i++) {
        if (ctx->modules[i].module && ctx->modules[i].module->frame_end) {
            ctx->modules[i].module->frame_end(ctx->modules[i].backend);
        }
    }
    performance_record(started, gc_started, &performance_log.renders, &performance_log.render_ns,
                       &performance_log.render_max_ns, &performance_log.render_gc_ns,
                       &performance_log.render_16ms, &performance_log.render_50ms,
                       &performance_log.render_allocated, &performance_log.render_freed);
}

static bool headless_tick(GameContext *ctx, uint32_t tick) {
    printf("[TICK %" PRIu32 "]\n", tick);
    if (!game_run_update(ctx, true)) {
        fprintf(stderr, "[GAME] Update failed on tick %" PRIu32 "\n", tick);
        return false;
    }
    return true;
}

static bool parse_u32(const char *text, uint32_t *value) {
    if (!text || !*text) return false;
    for (const char *p = text; *p; p++)
        if (*p < '0' || *p > '9') return false;
    errno = 0;
    char *end;
    unsigned long number = strtoul(text, &end, 10);
    if (errno == ERANGE || *end || number > UINT32_MAX) return false;
    *value = (uint32_t)number;
    return true;
}

#ifdef _WIN32
#define ARC_DUP _dup
#define ARC_DUP2 _dup2
#define ARC_CLOSE _close
static int arc_stdout_fd(void) { return _fileno(stdout); }
static int arc_stderr_fd(void) { return _fileno(stderr); }
#else
#define ARC_DUP dup
#define ARC_DUP2 dup2
#define ARC_CLOSE close
static int arc_stdout_fd(void) { return STDOUT_FILENO; }
static int arc_stderr_fd(void) { return STDERR_FILENO; }
#endif

/* Keep engine boot/reload diagnostics on stderr while the Arbiter Reden
 * Command initializes; project output alone owns stdout in console mode. */
static int cli_redirect_stdout_to_stderr(void) {
    fflush(stdout);
    int saved = ARC_DUP(arc_stdout_fd());
    if (saved < 0) return -1;
    if (ARC_DUP2(arc_stderr_fd(), arc_stdout_fd()) < 0) {
        ARC_CLOSE(saved);
        return -1;
    }
    return saved;
}

static void cli_restore_stdout(int saved) {
    if (saved < 0) return;
    fflush(stdout);
    ARC_DUP2(saved, arc_stdout_fd());
    ARC_CLOSE(saved);
}

#ifdef __EMSCRIPTEN__
static void browser_frame(void *context) {
    GameContext *game = context;
    uint32_t previous_count = game->input.event_count;
    bool activity = platform_poll_events(game->platform, &game->input);
    if (activity) performance_input(&game->input, previous_count);
    bool redraw = game_update(game, activity);
    if (redraw) {
        game_render(game);
        performance_input_presented();
    }
    if (activity || redraw) performance_maybe_sample();
    if (!game->running) {
        emscripten_cancel_main_loop();
        performance_close();
        game_destroy(game);
    }
}
#endif

int main(int argc, char *argv[]) {
    // Check for editor mode
    int editor_mode = 0;
    const char *game_file = "examples/launcher.real";
    bool headless = false, cli = false, file_given = false, headless_options = false;
    bool real_runtime = false;
    bool real_host_loop = false;
    bool legacy_host_loop = false;
    bool native_runtime = false;
    bool ticks_given = false, duration_given = false;
    const char *project_arg = NULL;
    uint32_t ticks = 1, seed = 1, step_us = 16667, duration_us = 0;
    
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--editor") == 0) {
            editor_mode = 1;
        } else if (strcmp(argv[i], "--cli") == 0 ||
                   strcmp(argv[i], "--arc") == 0) {
            cli = true;
        } else if (strcmp(argv[i], "--headless") == 0) {
            headless = true;
        } else if (strcmp(argv[i], "--real-runtime") == 0) {
            real_runtime = true;
        } else if (strcmp(argv[i], "--real-host-loop") == 0) {
            real_runtime = true;
            real_host_loop = true;
        } else if (strcmp(argv[i], "--c-host-loop") == 0 ||
                   strcmp(argv[i], "--legacy-host-loop") == 0) {
            legacy_host_loop = true;
        } else if (strcmp(argv[i], "--native-runtime") == 0) {
            native_runtime = true;
        } else if (strcmp(argv[i], "--ticks") == 0 || strcmp(argv[i], "--seed") == 0 ||
                   strcmp(argv[i], "--step-us") == 0 || strcmp(argv[i], "--duration-us") == 0) {
            bool is_ticks = strcmp(argv[i], "--ticks") == 0;
            bool is_step = strcmp(argv[i], "--step-us") == 0;
            bool is_duration = strcmp(argv[i], "--duration-us") == 0;
            uint32_t *target = is_ticks ? &ticks : is_step ? &step_us :
                               is_duration ? &duration_us : &seed;
            if (i + 1 >= argc || !parse_u32(argv[++i], target)) {
                fprintf(stderr, "[GAME] Tick, seed, step and duration values must be unsigned 32-bit integers\n");
                return 1;
            }
            if (is_ticks) ticks_given = true;
            if (is_duration) duration_given = true;
            headless_options = true;
        } else if (strcmp(argv[i], "--project") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[GAME] --project expects a project folder or manifest.real path\n");
                return 1;
            }
            project_arg = argv[++i];
        } else if (argv[i][0] != '-' && !file_given) {
            game_file = argv[i];
            file_given = true;
        } else {
            fprintf(stderr,
                    "Usage: %s [--headless [--ticks N | --duration-us N] [--step-us N] [--seed N]] [--real-runtime] [--real-host-loop] [--c-host-loop] [--native-runtime] [--project DIR|manifest.real] [file.real]\n"
                    "       %s --cli [--project DIR|manifest.real] [file.real]  (Arbiter Reden Command; --arc alias)\n",
                    argv[0], argv[0]);
            return 1;
        }
    }
    if (cli && (headless || headless_options)) {
        fprintf(stderr,
                "[ARC] Arbiter Reden Command cannot be combined with --headless or simulation options\n");
        return 1;
    }
    if (cli && editor_mode) {
        fprintf(stderr, "[ARC] --editor is separate from Arbiter Reden Command\n");
        return 1;
    }
    if ((!headless && headless_options) || (headless && editor_mode)) {
        fprintf(stderr, "[GAME] Simulation options require --headless; --editor is separate\n");
        return 1;
    }
    if (native_runtime && (headless || cli || editor_mode)) {
        fprintf(stderr,
                "[GAME] --native-runtime is an interactive windowed mode and cannot be combined with --headless, --cli or --editor\n");
        return 1;
    }
    if ((native_runtime ? 1 : 0) +
        (((real_runtime || real_host_loop) ? 1 : 0)) +
        (legacy_host_loop ? 1 : 0) > 1) {
        fprintf(stderr,
                "[GAME] --native-runtime, --real-host-loop/--real-runtime and --c-host-loop are mutually exclusive\n");
        return 1;
    }
    char project_manifest[PROJECT_PATH_MAX] = "";
#ifdef REDEN_WEB_DEFAULT_PROJECT
    if (!project_arg && !file_given) project_arg = REDEN_WEB_DEFAULT_PROJECT;
#endif
#ifndef __EMSCRIPTEN__
    if (!headless && !cli && !editor_mode && !legacy_host_loop) {
        if (real_runtime || real_host_loop) {
            real_runtime = true;
            real_host_loop = true;
        } else if (!native_runtime) {
            if (native_runtime_supported()) {
                native_runtime = true;
            } else {
                real_runtime = true;
                real_host_loop = true;
            }
        }
    }
#endif
    if (real_runtime) engine_bootstrap = real_runtime_bootstrap;
    if (project_arg) {
        if (!project_spec_to_manifest(project_arg, project_manifest, sizeof(project_manifest))) {
            size_t length = strlen(project_arg);
            if (length + strlen("/manifest.real") >= sizeof(project_manifest)) {
                fprintf(stderr, "[GAME] Project path is too long\n");
                return 1;
            }
            snprintf(project_manifest, sizeof(project_manifest), "%s/manifest.real", project_arg);
        }
        if (!file_given) game_file = project_manifest;
    }
    if (headless && (step_us == 0 || step_us > 1000000)) {
        fprintf(stderr, "[GAME] --step-us must be between 1 and 1000000\n");
        return 1;
    }
    if (duration_given) {
        if (ticks_given || duration_us % step_us != 0) {
            fprintf(stderr, "[GAME] --duration-us requires whole steps and cannot be combined with --ticks\n");
            return 1;
        }
        ticks = duration_us / step_us;
    }

    int saved_stdout = -1;
    if (cli) {
        saved_stdout = cli_redirect_stdout_to_stderr();
        if (saved_stdout < 0) {
            fprintf(stderr, "[ARC] Could not isolate console output: %s\n",
                    strerror(errno));
            return 1;
        }
        fprintf(stderr, "[ARC] Arbiter Reden Command\n");
    } else {
        printf("[GAME] RedFountainEngine v0.3.0 (Phase 3a - Visual Editor)\n");
    }

    if (editor_mode) {
        if (cli) cli_restore_stdout(saved_stdout);
        fprintf(stderr, "[EDITOR] The legacy C editor was retired; use the REAL workflow.\n");
        return 1;
    }
    if (!performance_open()) {
        if (cli) cli_restore_stdout(saved_stdout);
        return 1;
    }
    
    printf("[GAME] Game file: %s\n\n", game_file);

    if (native_runtime) {
        if (!native_runtime_supported()) {
            fprintf(stderr, "[GAME] The native REAL runtime backend is not supported on this platform\n");
            performance_close();
            return 1;
        }
        printf("[GAME] Running native REAL runtime host loop.\n");
        bool native_ok = native_runtime_host_run(
            game_file, project_manifest[0] ? project_manifest : NULL, argv[0]);
        printf("\n[GAME] Shutting down...\n");
        performance_close();
        if (native_ok) printf("[GAME] Goodbye!\n");
        return native_ok ? 0 : 1;
    }
    
    // Create game context
    GameContext *game = game_create(game_file, project_manifest[0] ? project_manifest : NULL,
                                    headless, cli, seed, step_us);
    if (cli) cli_restore_stdout(saved_stdout);
    if (!game) {
        fprintf(stderr, "[ERROR] Failed to initialize game\n");
        performance_sample("startup_failed");
        performance_close();
        return 1;
    }
    performance_sample("startup");

    if (cli) {
        bool ok = game_run_console(game);
        performance_close();
        game_destroy(game);
        return ok ? 0 : 1;
    }
    
    if (headless) {
        bool ok = true;
        for (uint32_t i = 0; i < ticks; i++) {
            if (!headless_tick(game, i)) {
                ok = false;
                break;
            }
            performance_maybe_sample();
        }
        performance_close();
        game_destroy(game);
        return ok ? 0 : 1;
    }

    if (real_host_loop) {
        printf("[GAME] Running REAL host loop.\n");
        bool host_ok = game_call_real(game, "runtime-host-loop");
        printf("\n[GAME] Shutting down...\n");
        performance_close();
        game_destroy(game);
        printf("[GAME] Goodbye!\n");
        return host_ok ? 0 : 1;
    }

    printf("[GAME] Running. Press Escape to quit.\n");
#ifdef __EMSCRIPTEN__
    game_render(game);
    emscripten_set_main_loop_arg(browser_frame, game, 0, 1);
#else
    printf("[GAME] Edit %s and save to see changes instantly.\n\n", game_file);

    /* Interactive execution is event-driven. File watching still wakes at
     * most every 100ms; no continuous simulation tick is scheduled here. */
    bool redraw = true;
    while (game->running) {
        if (redraw) {
            game_render(game);
            redraw = false;
            performance_input_presented();
            performance_maybe_sample();
        }

        uint32_t previous_count = game->input.event_count;
        bool input_activity = platform_wait_events(game->platform, &game->input, 100);
        if (input_activity) performance_input(&game->input, previous_count);
        if (game_update(game, input_activity)) redraw = true;
    }
    
    printf("\n[GAME] Shutting down...\n");
    performance_close();
    game_destroy(game);
    
    printf("[GAME] Goodbye!\n");
#endif
    return 0;
}
