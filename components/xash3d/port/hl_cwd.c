// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A current directory for the engine. ESP-IDF's VFS has none: chdir() fails
// with ENOSYS, and a relative path does not resolve. Xash3D's file system
// changes to its base folder (filesystem/sys.c, FS_SetCurrentDirectory) and
// then opens "./", "valve/" and "valve/pak0.pak". These wrappers
// (-Wl,--wrap, components/xash3d/CMakeLists.txt) keep the directory and put
// it in front of every relative path. Absolute paths pass unchanged, so the
// rest of the app is not affected.
//
// An open or a stat also counts as progress for the stall detector: the
// engine loads its menu and its maps before it draws a frame, and on the
// card that can take longer than the detector's 30 s.

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <sys/lock.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "hl_port.h"
#include "tpk_crashlog.h"

#define CWD_MAX 256

static char cwd[CWD_MAX] = "/";

// Counters for the heartbeat (hl_open_stats); an open slower than
// SLOW_OPEN_US is logged with its path.
#define SLOW_OPEN_US 20000
static uint32_t open_calls, stat_calls, stat_cached;
static int64_t  open_us, stat_us;

void hl_open_stats(hl_open_stats_t* s) {
    s->open_calls  = open_calls;
    s->open_ms     = (uint32_t)(open_us / 1000);
    s->stat_calls  = stat_calls;
    s->stat_ms     = (uint32_t)(stat_us / 1000);
    s->stat_cached = stat_cached;
}

// Paths that stat() found missing. The engine looks for each resource as
// a loose file before the PAK: a c2a1 load made 3792 stat calls, 0.7 s,
// nearly all for files that are only in the PAK. A path can only appear
// through a call that creates a file or folder (open or fopen for
// writing, mkdir, rename), and each of those empties the set. The set
// holds 64-bit FNV-1a hashes of the full path, 0 for an empty slot; at
// three quarters full it is emptied.
int __real_stat(const char* path, struct stat* st);

#define MISSING_SLOTS 8192
static uint64_t* missing;
static uint32_t  missing_count;
static _lock_t   missing_lock;

static uint64_t path_hash(const char* p) {
    uint64_t h = 1469598103934665603ULL;
    for (; *p; p++) {
        h = (h ^ (uint8_t)*p) * 1099511628211ULL;
    }
    return h != 0 ? h : 1;
}

static bool missing_has(uint64_t h) {
    bool found = false;
    _lock_acquire(&missing_lock);
    if (missing != NULL) {
        for (uint32_t i = (uint32_t)h & (MISSING_SLOTS - 1); missing[i] != 0; i = (i + 1) & (MISSING_SLOTS - 1)) {
            if (missing[i] == h) {
                found = true;
                break;
            }
        }
    }
    _lock_release(&missing_lock);
    return found;
}

static void missing_add(uint64_t h) {
    _lock_acquire(&missing_lock);
    if (missing == NULL) {
        missing = heap_caps_calloc(MISSING_SLOTS, sizeof(*missing), MALLOC_CAP_SPIRAM);
    }
    if (missing != NULL) {
        if (missing_count >= MISSING_SLOTS * 3 / 4) {
            memset(missing, 0, MISSING_SLOTS * sizeof(*missing));
            missing_count = 0;
        }
        uint32_t i = (uint32_t)h & (MISSING_SLOTS - 1);
        while (missing[i] != 0 && missing[i] != h) {
            i = (i + 1) & (MISSING_SLOTS - 1);
        }
        if (missing[i] == 0) {
            missing[i] = h;
            missing_count++;
        }
    }
    _lock_release(&missing_lock);
}

// Whether a folder above `p` is known to be missing: each lookup is for a
// different file, but most are in folders that the card does not have
// (valve/models, valve/sound/...: only the PAK has them).
static bool missing_above(const char* p) {
    uint64_t h = 1469598103934665603ULL;
    for (const char* c = p; *c; c++) {
        if (*c == '/' && c != p && missing_has(h != 0 ? h : 1)) {
            return true;
        }
        h = (h ^ (uint8_t)*c) * 1099511628211ULL;
    }
    return false;
}

// After a stat of `p` found it missing: add each folder above it that is
// missing too, from the nearest up, until one exists.
static void missing_add_above(const char* p) {
    char   dir[CWD_MAX + 256];
    size_t n = strlen(p);
    if (n >= sizeof(dir)) {
        return;
    }
    memcpy(dir, p, n + 1);
    for (;;) {
        char* slash = strrchr(dir, '/');
        if (slash == NULL || slash == dir) {
            return;
        }
        *slash = '\0';
        const uint64_t h = path_hash(dir);
        if (missing_has(h)) {
            return;
        }
        struct stat st;
        const int   saved = errno;
        const int   rc    = __real_stat(dir, &st);
        stat_calls++;
        errno = saved;
        if (rc == 0) {
            return;
        }
        missing_add(h);
    }
}

// Something may be created: forget every missing path.
static void missing_clear(void) {
    _lock_acquire(&missing_lock);
    if (missing != NULL && missing_count != 0) {
        memset(missing, 0, MISSING_SLOTS * sizeof(*missing));
        missing_count = 0;
    }
    _lock_release(&missing_lock);
}

// The path to give the VFS: `path` itself when it is absolute, otherwise
// the current directory and `path` joined in `buf`, without "./" parts.
static const char* resolve(const char* path, char* buf, size_t size) {
    if (path == NULL || path[0] == '/') {
        return path;
    }
    while (path[0] == '.' && path[1] == '/') {
        path += 2;
    }
    if (strcmp(path, ".") == 0) {
        path = "";
    }
    const size_t len = strlen(cwd);
    const char*  sep = (len > 0 && cwd[len - 1] == '/') ? "" : "/";
    if ((size_t)snprintf(buf, size, "%s%s%s", cwd, sep, path) >= size) {
        return NULL;
    }
    // "/sd/halflife/" would not open as a folder: drop a trailing slash.
    const size_t out = strlen(buf);
    if (out > 1 && buf[out - 1] == '/') {
        buf[out - 1] = '\0';
    }
    return buf;
}

#define RESOLVE(name, path)                                      \
    char        name##_buf[CWD_MAX + 256];                       \
    const char* name = resolve(path, name##_buf, sizeof(name##_buf)); \
    if (name == NULL && path != NULL) {                          \
        errno = ENAMETOOLONG;                                    \
        return -1;                                               \
    }

int __real_open(const char* path, int flags, ...);
int __wrap_open(const char* path, int flags, ...) {
    int mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    tpk_crashlog_progress();
    RESOLVE(p, path);
    if (flags & (O_CREAT | O_WRONLY | O_RDWR)) {
        missing_clear();
    }
    const int64_t start = esp_timer_get_time();
    const int     fd    = __real_open(p, flags, mode);
    const int64_t took  = esp_timer_get_time() - start;
    open_calls++;
    open_us += took;
    if (took > SLOW_OPEN_US) {
        ESP_LOGI("halflife", "slow open: %s, %lld ms", p, (long long)(took / 1000));
    }
    return fd;
}

FILE* __real_fopen(const char* path, const char* mode);
FILE* __wrap_fopen(const char* path, const char* mode) {
    char        buf[CWD_MAX + 256];
    const char* p = resolve(path, buf, sizeof(buf));
    if (p == NULL && path != NULL) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    if (mode != NULL && strpbrk(mode, "wa+") != NULL) {
        missing_clear();
    }
    return __real_fopen(p, mode);
}

int __wrap_stat(const char* path, struct stat* st) {
    tpk_crashlog_progress();
    RESOLVE(p, path);
    const uint64_t h = path_hash(p);
    if (missing_has(h) || missing_above(p)) {
        stat_cached++;
        errno = ENOENT;
        return -1;
    }
    const int64_t start = esp_timer_get_time();
    const int     rc    = __real_stat(p, st);
    stat_calls++;
    stat_us += esp_timer_get_time() - start;
    if (rc != 0 && errno == ENOENT) {
        const int saved = errno;
        missing_add(h);
        missing_add_above(p);
        errno = saved;
    }
    return rc;
}

int __real_mkdir(const char* path, mode_t mode);
int __wrap_mkdir(const char* path, mode_t mode) {
    RESOLVE(p, path);
    missing_clear();
    return __real_mkdir(p, mode);
}

DIR* __real_opendir(const char* path);
DIR* __wrap_opendir(const char* path) {
    char        buf[CWD_MAX + 256];
    const char* p = resolve(path, buf, sizeof(buf));
    if (p == NULL && path != NULL) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    return __real_opendir(p);
}

int __real_remove(const char* path);
int __wrap_remove(const char* path) {
    RESOLVE(p, path);
    return __real_remove(p);
}

int __real_rename(const char* from, const char* to);
int __wrap_rename(const char* from, const char* to) {
    RESOLVE(f, from);
    RESOLVE(t, to);
    missing_clear();
    return __real_rename(f, t);
}

int __wrap_chdir(const char* path) {
    RESOLVE(p, path);
    struct stat st;
    if (__real_stat(p, &st) != 0) {
        return -1;
    }
    if (!S_ISDIR(st.st_mode)) {
        errno = ENOTDIR;
        return -1;
    }
    if (strlen(p) >= sizeof(cwd)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    strcpy(cwd, p);
    return 0;
}

char* __wrap_getcwd(char* buf, size_t size) {
    if (buf == NULL || size <= strlen(cwd)) {
        errno = ERANGE;
        return NULL;
    }
    strcpy(buf, cwd);
    return buf;
}
