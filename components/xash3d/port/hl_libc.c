// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the engine asks of a POSIX system that newlib on ESP-IDF does not
// have, and the few things a host build gets from its build system.

#include "common.h"
#include "platform/platform.h"

#include <errno.h>
#include <string.h>
#include <pwd.h>
#include <time.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hl_port.h"

// Host_Autosleep, NET_SendLong
int nanosleep(const struct timespec* req, struct timespec* rem) {
    if (rem != NULL) {
        rem->tv_sec  = 0;
        rem->tv_nsec = 0;
    }
    const uint64_t us = (uint64_t)req->tv_sec * 1000000u + (uint64_t)req->tv_nsec / 1000u;
    if (us >= 1000u * portTICK_PERIOD_MS) {
        vTaskDelay((TickType_t)(us / (1000u * portTICK_PERIOD_MS)));
    } else if (us > 0) {
        usleep((useconds_t)us);
    }
    return 0;
}

// NET_DetermineLocalAddress
int gethostname(char* name, size_t len) {
    if (len < 9) {
        errno = ENAMETOOLONG;
        return -1;
    }
    strcpy(name, "tanmatsu");
    return 0;
}

// Sys_GetCurrentUser: no users here
uid_t geteuid(void) {
    return 0;
}

struct passwd* getpwuid(uid_t uid) {
    (void)uid;
    return NULL;
}

// Sys_NewInstance: the engine's "change game" starts itself again with
// -game <folder>, after it has shut down. Here the app restarts with that
// game (main.c). Platform_ShellExecute: no other programs to start.
int execv(const char* path, char* const argv[]) {
    (void)path;
    for (int i = 0; argv != NULL && argv[i] != NULL; i++) {
        if (strcmp(argv[i], "-game") == 0 && argv[i + 1] != NULL) {
            hl_change_game(argv[i + 1]);
        }
    }
    errno = ENOSYS;
    return -1;
}

int execvp(const char* file, char* const argv[]) {
    (void)file;
    (void)argv;
    errno = ENOSYS;
    return -1;
}

// in_gyro.c asks; the badge has no gyroscope and is held one way
platform_orientation_t Platform_GetDisplayOrientation(void) {
    return ORIENTATION_LANDSCAPE;
}

#if !XASH_GAME_OVERLAY
// hlsdk-portable's game_shared/vcs_info.c, which its build compiles into a
// library of its own. In the overlay: overlay/hl_overlay_head.c.
const char* g_VCSInfo_Commit = "b562490";
const char* g_VCSInfo_Branch = "master";
#endif
