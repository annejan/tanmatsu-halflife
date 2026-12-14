// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The rest of the platform layer of Xash3D FWGS for the Tanmatsu, and the
// engine's entry (engine/common/launcher.c does the same on a PC).

#include "common.h"
#include "platform/platform.h"

#include "hl_port.h"

void ESPIDF_Init(void) {
    hl_input_start();
}

void ESPIDF_Shutdown(void) {
    hl_input_stop();
}

// There is no executable file to find (engine/common/whereami.c): the
// engine then does not try to start itself again.
int wai_getExecutablePath(char* out, int capacity, int* dirname_length) {
    (void)out;
    (void)capacity;
    (void)dirname_length;
    return -1;
}

int wai_getModulePath(char* out, int capacity, int* dirname_length) {
    (void)out;
    (void)capacity;
    (void)dirname_length;
    return -1;
}

static void change_game(const char* progname) {
    (void)progname;  // one game per start; a new start picks another
}

int hl_run_engine(int argc, char** argv) {
    return Host_Main(argc, argv, XASH_GAMEDIR, 0, change_game);
}
