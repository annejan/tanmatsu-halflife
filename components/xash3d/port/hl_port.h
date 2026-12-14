// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the badge side (main/) and the engine side (port/hl_*.c) of the
// Half-Life port tell each other.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The size the software renderer draws at. The panel is 800x480, so the
// picture is doubled in both directions by the PPA (tpk_display).
// The app's slug: the app repository puts its files in /sd/apps/<slug>.
#define HL_APP_SLUG "com.annejan.halflife"

#define HL_RENDER_WIDTH  400
#define HL_RENDER_HEIGHT 240

// The rate the engine mixes at and the codec plays (CONFIG_TPK_AUDIO_SAMPLE_RATE):
// Half-Life's own sounds are 22050 and 11025 Hz.
#define HL_SOUND_RATE 22050

// Runs the engine until it quits. argv as on a PC.
int hl_run_engine(int argc, char** argv);

// Keyboard and USB events: start the task that empties the BSP's queue.
void hl_input_start(void);
void hl_input_stop(void);

// Back to the launcher (main/main.c), from the power button or the engine's
// quit.
void hl_leave(void) __attribute__((noreturn));

// The level heap (port/hl_levelheap.c, patch 0012): its size, and for the
// heartbeat its free bytes, largest free block and the fewest free bytes
// since it was made (0 before the first level).
// c0a0b, the largest level measured on the host, holds 6.23 MB in it.
#define HL_LEVEL_HEAP_SIZE (7 * 1024 * 1024)
void hl_level_heap_stats(size_t* free_bytes, size_t* largest, size_t* least_free);

// Called by the engine side once a frame, for the stall detector and the
// heartbeat (main/main.c).
void hl_frame_done(void);

#ifdef __cplusplus
}
#endif
