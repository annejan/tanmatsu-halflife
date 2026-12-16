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
// The engine's "change game": restart the app with that game (main.c).
void hl_change_game(const char* game) __attribute__((noreturn));

// The memory arenas (port/hl_arenas.c, patch 0012), as zone.c numbers them,
// and their sizes. On the host the level heap peaks at 11.85 MB on the tram
// ride (12.6 MB at c2a5) and the sound heap at 3.03 MB, with more texture
// memory than the badge uses; a peak above the size goes to the main heap.
#define HL_ARENA_LEVEL     1
#define HL_ARENA_SOUND     2
#define HL_ARENA_IMAGE     3
// The image heap (patch 0041) takes ImageLib's decoded pictures out of the
// level heap. On the badge it peaked at 270 KB (a 256 KB sky face, of1a1,
// build 50); a bigger picture goes to the main heap. With 384 KB a sky
// face found no room after a level change (build 51). It also holds the
// file a picture is read from (a sky face's TGA, 192 KB; patch 0043). The
// sound heap never had less than 384 KB of its 1.625 MB free (of1a1 and
// of4a2, build 52). The three together are as big as the level and sound
// heaps were before.
#define HL_LEVEL_HEAP_SIZE (10 * 1024 * 1024 + 768 * 1024)
#define HL_SOUND_HEAP_SIZE (1536 * 1024)
#define HL_IMAGE_HEAP_SIZE (768 * 1024)
// For the heartbeat: free bytes, largest free block and the fewest free
// bytes since the arena was made (all 0 before its first use).
void hl_arena_stats(int arena, size_t* free_bytes, size_t* least_free);

// Called by the engine side once a frame, for the stall detector and the
// heartbeat (main/main.c).
void hl_frame_done(void);
void hl_vid_stop(uint32_t timeout_ms);  // before the restart to the launcher

// Music decoded ahead on core 1 (port/hl_codecs.c): frames decoded by its
// task and by the engine; no more reads before the restart.
void hl_music_stats(uint32_t* task_frames, uint32_t* engine_frames);
void hl_music_stop(uint32_t timeout_ms);
// Times the codec ran past the mixer (port/hl_sound.c), and for how long.
void hl_sound_stats(uint32_t* gap_count, uint32_t* gap_ms);

// Faster SD reads (port/hl_fastread.c): start the sector cache after the
// card is mounted; counters for the heartbeat.
typedef struct {
    uint32_t read_calls, read_bounced, read_kb, read_ms;
    uint32_t cache_hits, cache_misses, cache_bypass;
} hl_fastread_stats_t;
void hl_fastread_init(void);
void hl_fastread_stats(hl_fastread_stats_t* stats);

// open() and stat() through port/hl_cwd.c: calls and time spent.
typedef struct {
    uint32_t open_calls, open_ms, stat_calls, stat_ms, stat_cached;
} hl_open_stats_t;
void hl_open_stats(hl_open_stats_t* stats);

#ifdef __cplusplus
}
#endif
