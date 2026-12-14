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
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "hl_port.h"
#include "tpk_crashlog.h"

#define CWD_MAX 256

static char cwd[CWD_MAX] = "/";

// Counters for the heartbeat (hl_open_stats); an open slower than
// SLOW_OPEN_US is logged with its path.
#define SLOW_OPEN_US 20000
static uint32_t open_calls, stat_calls;
static int64_t  open_us, stat_us;

void hl_open_stats(hl_open_stats_t* s) {
    s->open_calls = open_calls;
    s->open_ms    = (uint32_t)(open_us / 1000);
    s->stat_calls = stat_calls;
    s->stat_ms    = (uint32_t)(stat_us / 1000);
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
    return __real_fopen(p, mode);
}

int __real_stat(const char* path, struct stat* st);
int __wrap_stat(const char* path, struct stat* st) {
    tpk_crashlog_progress();
    RESOLVE(p, path);
    const int64_t start = esp_timer_get_time();
    const int     rc    = __real_stat(p, st);
    stat_calls++;
    stat_us += esp_timer_get_time() - start;
    return rc;
}

int __real_mkdir(const char* path, mode_t mode);
int __wrap_mkdir(const char* path, mode_t mode) {
    RESOLVE(p, path);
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
