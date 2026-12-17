#ifndef REAL_FILE_TIMES_H
#define REAL_FILE_TIMES_H

#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
typedef struct _stat64 real_stat_struct;
#else
typedef struct stat real_stat_struct;
#endif

static inline struct timespec real_stat_mtime_timespec(const real_stat_struct *st) {
#ifdef _WIN32
    struct timespec ts = { (time_t)st->st_mtime, 0 };
    return ts;
#elif defined(__APPLE__)
    return st->st_mtimespec;
#else
    return st->st_mtim;
#endif
}

static inline struct timespec real_stat_ctime_timespec(const real_stat_struct *st) {
#ifdef _WIN32
    struct timespec ts = { (time_t)st->st_ctime, 0 };
    return ts;
#elif defined(__APPLE__)
    return st->st_ctimespec;
#else
    return st->st_ctim;
#endif
}

#define REAL_STAT_MTIME(st) real_stat_mtime_timespec(st)
#define REAL_STAT_CTIME(st) real_stat_ctime_timespec(st)

#endif
