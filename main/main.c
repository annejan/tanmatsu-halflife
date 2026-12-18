// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Half-Life on the Tanmatsu: Xash3D FWGS with its software renderer and the
// game code of hlsdk-portable (components/xash3d).
//
// Start-up as in tanmatsu-port-kit's examples/minimal: the crash record, the
// SD log in /sd/halflife, the build stamp, a report of the previous crash or
// stall. Then the game data is looked for and the engine runs on a task of
// its own with a large stack in PSRAM. A heartbeat line every 5 s gives
// frames, free memory and the panel's statistics.
//
// The game data: /sd/halflife/valve (tools/make-pak.py). The engine's own
// console log: /sd/halflife/engine.log; ours: /sd/halflife/log.txt.

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hl_port.h"
#include "tpk_profiler.h"
#include "nvs_flash.h"
#include "tpk_audio.h"
#include "tpk_crashlog.h"
#include "refresh_watch.h"
#include "tpk_display.h"
#include "tpk_sdlog.h"

static char const TAG[] = "halflife";

#define SD_ROOT  "/sd"
#define DATA_DIR SD_ROOT "/halflife"  // the user sees /halflife on the card

// The engine's stack, in PSRAM. Xash3D keeps big arrays on it: ref_soft's
// R_EdgeDrawing alone has 4000 edges and 2000 surfaces there, about 256 KB.
// 256 KB (tanmatsu-quake2's size) overflowed on the first frame of a map
// (build 6: "Stack protection fault" in R_EdgeDrawing).
#define ENGINE_STACK (512 * 1024)

static atomic_uint frames_done;

void hl_frame_done(void) {
    atomic_fetch_add(&frames_done, 1);
    tpk_crashlog_progress();
}

static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        // The engine keeps every WAD file open (ten in valve/), the pak
        // and its log; the default mount allows 10 files. Never format.
        err = bsp_storage_mount_advanced(BSP_STORAGE_TYPE_SDCARD, SD_ROOT, 32, false);
        if (err == ESP_OK) {
            hl_fastread_init();
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

// Leave to the launcher in the order the SNES port worked out.
// With /sd/halflife/profile.on on the card, not empty, the engine task is sampled
// and the last minute before leaving goes to PROFILE_FILE, for
// port-kit/tools/profile_report.py (with build/tanmatsu/valve.ovl.elf for
// the game code).
#define PROFILE_TRIGGER SD_ROOT "/halflife/profile.on"
#define PROFILE_FILE    SD_ROOT "/halflife/profile.bin"
static bool profiling;

void hl_leave(void) {
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Leaving");
    if (profiling) {
        profiling = false;
        tpk_profiler_stop(PROFILE_FILE);
        ESP_LOGI(TAG, "Profile written to " PROFILE_FILE);
    }
    tpk_sdlog_flush();
    tpk_audio_stop();
    hl_music_stop(500);
    hl_vid_stop(500);
    if (!tpk_display_present_wait_ms(500)) {
        ESP_LOGW(TAG, "The last picture did not finish in 500 ms");
    }
    if (badge_hid_deinit() == ESP_OK) {
        bsp_power_set_usb_host_boost_enabled(false);
    }
    ESP_LOGI(TAG, "To the launcher");
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

// The engine's exit() (-Wl,--wrap=exit): back to the launcher, not a reset
// into the same app.
void __real_exit(int status);
void __wrap_exit(int status) {
    ESP_LOGI(TAG, "The engine quit (%d)", status);
    hl_leave();
}

// A screen with text, for what stops the game before it starts. The font is
// the public-domain font8x8 (font/font8x8.c): pax-gfx would cost 156K of the
// app's 50 AppFS pages.
extern const uint8_t font8x8_basic[128][8];

static void draw_text(uint16_t* pic, int w, int x, int y, uint16_t colour, const char* text) {
    for (; *text != '\0' && x + 8 <= w; text++, x += 8) {
        const uint8_t* glyph = font8x8_basic[(uint8_t)*text & 0x7f];
        for (int row = 0; row < 8; row++) {
            for (int col = 0; col < 8; col++) {
                if (glyph[row] & (1 << col)) {
                    pic[(y + row) * w + x + col] = colour;
                }
            }
        }
    }
}

static void show_message(const char* lines[], int count) {
    const int w   = 400;
    const int h   = 240;
    uint16_t* pic = tpk_display_alloc_buffer(w, h);
    if (pic == NULL || tpk_display_init(w, h) != ESP_OK) {
        return;
    }
    memset(pic, 0, (size_t)w * h * sizeof(uint16_t));
    for (int i = 0; i < count && 10 + i * 14 + 8 <= h; i++) {
        draw_text(pic, w, 10, 10 + i * 14, i == 0 ? 0xfc00 : 0xffff, lines[i]);
    }
    tpk_display_present(pic);
}

static bool have_file(const char* path) {
    struct stat st;
    return stat(path, &st) == 0;
}

// ---- Which game ----
//
// Half-Life (valve), Opposing Force (gearbox) and Blue Shift (bshift): each
// needs its data folder on the card and its game code (<game>.ovl, from
// this build: port/hl_overlay.c looks in the app's folder, then here).
#define NEXT_GAME_FILE DATA_DIR "/nextgame.txt"  // the engine's "change game"
#define LAST_GAME_FILE DATA_DIR "/game.txt"      // the last one picked
#define APP_DIR        SD_ROOT "/apps/com.annejan.halflife"

typedef struct {
    const char* folder;
    const char* title;
} hl_game_t;

static const hl_game_t games[] = {
    {"valve", "Half-Life"},
    {"gearbox", "Opposing Force"},
    {"bshift", "Blue Shift"},
};
#define GAME_COUNT (int)(sizeof(games) / sizeof(games[0]))

static bool game_installed(const char* folder) {
    char path[96];
    snprintf(path, sizeof(path), DATA_DIR "/%s/pak0.pak", folder);
    if (!have_file(path)) {
        return false;
    }
    snprintf(path, sizeof(path), APP_DIR "/%s.ovl", folder);
    if (have_file(path)) {
        return true;
    }
    snprintf(path, sizeof(path), DATA_DIR "/%s.ovl", folder);
    return have_file(path);
}

static bool read_word(const char* path, char* out, size_t size) {
    FILE* f = fopen(path, "r");
    if (f == NULL) {
        return false;
    }
    const bool ok = fgets(out, (int)size, f) != NULL;
    fclose(f);
    out[strcspn(out, " \r\n")] = '\0';
    return ok && out[0] != '\0';
}

static void write_word(const char* path, const char* word) {
    FILE* f = fopen(path, "w");
    if (f != NULL) {
        fprintf(f, "%s\n", word);
        fclose(f);
    }
}

static int game_index(const char* folder) {
    for (int i = 0; i < GAME_COUNT; i++) {
        if (strcmp(games[i].folder, folder) == 0) {
            return i;
        }
    }
    return -1;
}

static void draw_picker(uint16_t* pic, const int* list, int count, int selected) {
    const int w = 400;
    memset(pic, 0, (size_t)w * 240 * sizeof(uint16_t));
    draw_text(pic, w, 10, 10, 0xfc00, "Which game?");
    for (int i = 0; i < count; i++) {
        const int y = 40 + i * 20;
        if (i == selected) {
            for (int row = y - 4; row < y + 12; row++) {
                for (int x = 6; x < 250; x++) {
                    pic[row * w + x] = 0x3186;
                }
            }
            draw_text(pic, w, 10, y, 0xfc00, ">");
        }
        draw_text(pic, w, 26, y, 0xffff, games[list[i]].title);
    }
    draw_text(pic, w, 10, 220, 0x8410, "Up and down, Enter to start, Esc to go back");
    tpk_display_present(pic);
}

// Up to three games on the card: the player picks one. The game the engine
// asked for (its "change game" menu, which restarts the app) goes first.
static const char* choose_game(void) {
    char word[32];
    if (read_word(NEXT_GAME_FILE, word, sizeof(word))) {
        remove(NEXT_GAME_FILE);
        const int i = game_index(word);
        if (i >= 0 && game_installed(games[i].folder)) {
            write_word(LAST_GAME_FILE, games[i].folder);
            return games[i].folder;
        }
    }
    int list[GAME_COUNT];
    int count = 0;
    for (int i = 0; i < GAME_COUNT; i++) {
        if (game_installed(games[i].folder)) {
            list[count++] = i;
        }
    }
    if (count <= 1) {
        return "valve";
    }
    int selected = 0;
    if (read_word(LAST_GAME_FILE, word, sizeof(word))) {
        for (int i = 0; i < count; i++) {
            if (strcmp(games[list[i]].folder, word) == 0) {
                selected = i;
            }
        }
    }
    uint16_t*     pic   = tpk_display_alloc_buffer(400, 240);
    QueueHandle_t input = NULL;
    bsp_input_get_queue(&input);
    if (pic == NULL || input == NULL || tpk_display_init(400, 240) != ESP_OK) {
        return games[list[selected]].folder;
    }
    xQueueReset(input);
    draw_picker(pic, list, count, selected);
    bsp_input_event_t event;
    while (xQueueReceive(input, &event, portMAX_DELAY) == pdTRUE) {
        if (event.type != INPUT_EVENT_TYPE_NAVIGATION || !event.args_navigation.state) {
            continue;
        }
        switch (event.args_navigation.key) {
            case BSP_INPUT_NAVIGATION_KEY_UP:
                selected = (selected + count - 1) % count;
                break;
            case BSP_INPUT_NAVIGATION_KEY_DOWN:
                selected = (selected + 1) % count;
                break;
            case BSP_INPUT_NAVIGATION_KEY_RETURN:
            case BSP_INPUT_NAVIGATION_KEY_START:
            case BSP_INPUT_NAVIGATION_KEY_SELECT:
                write_word(LAST_GAME_FILE, games[list[selected]].folder);
                memset(pic, 0, (size_t)400 * 240 * sizeof(uint16_t));
                tpk_display_present(pic);
                return games[list[selected]].folder;
            case BSP_INPUT_NAVIGATION_KEY_ESC:
                hl_leave();
                break;
            default:
                continue;
        }
        draw_picker(pic, list, count, selected);
    }
    return games[list[selected]].folder;
}

// The engine's "change game" (Sys_NewInstance, through execv in
// port/hl_libc.c): start this app again with that game. A restart without
// clearing the launcher's boot selection boots the same app.
void hl_change_game(const char* game) {
    ESP_LOGI(TAG, "Change to %s", game);
    write_word(NEXT_GAME_FILE, game);
    tpk_crashlog_pause(true);
    tpk_sdlog_flush();
    tpk_audio_stop();
    hl_music_stop(500);
    hl_vid_stop(500);
    tpk_display_present_wait_ms(500);
    if (badge_hid_deinit() == ESP_OK) {
        bsp_power_set_usb_host_boost_enabled(false);
    }
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    esp_restart();
}

static const char* game_folder = "valve";

static void engine_task(void* arg) {
    (void)arg;
    // The engine finds its data through XASH3D_BASEDIR
    // (engine/common/filesystem_engine.c).
    setenv("XASH3D_BASEDIR", DATA_DIR, 1);
    // -noip -noip6: no sockets, single player runs over the loopback.
    // -dev 1 keeps the developer messages ("level loaded at") in the log.
    // con_notifytime 0: no console lines over the top of the picture; with
    // -dev 2 the messages ("Firing: (doorbars)") covered it (build 10).
    static char* argv[] = {"xash3d", "-log", "-dev", "1", "-noip", "-noip6", "+con_notifytime", "0", "-game", NULL, NULL};
    argv[9]             = (char*)game_folder;
    ESP_LOGI(TAG, "Game: %s", game_folder);
    const int rc = hl_run_engine(10, argv);
    ESP_LOGI(TAG, "Host_Main returned %d", rc);
    hl_leave();
}

// Written by port/hl_spans.c (debug builds): cycles of the engine's core
// waiting for a full queue, for surface pixels still in use, helping and
// spinning at the end of the walls; lists pushed; lists it drew itself.
uint32_t hl_spans_counts[6];

#if CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS
// Debug builds: how busy each task and each core was since the last line,
// from FreeRTOS's run-time counters (esp_timer microseconds). The busiest
// tasks in % of one core; the cores' idle time from IDLE0 and IDLE1.
static void task_load_log(void) {
    enum { MAX_TASKS = 48 };
    static TaskStatus_t  now[MAX_TASKS];
    static TaskHandle_t  last_task[MAX_TASKS];
    static uint32_t      last_time[MAX_TASKS];
    static int           last_count;
    static uint32_t      last_total;
    uint32_t             total = 0;
    const int            count = (int)uxTaskGetSystemState(now, MAX_TASKS, &total);
    const uint32_t       span  = total - last_total;
    if (last_total != 0 && span > 0) {
        char line[200];
        int  len = 0;
        // the delta of each task, then the six biggest
        uint32_t delta[MAX_TASKS];
        for (int i = 0; i < count; i++) {
            delta[i] = 0;
            for (int j = 0; j < last_count; j++) {
                if (last_task[j] == now[i].xHandle) {
                    delta[i] = now[i].ulRunTimeCounter - last_time[j];
                    break;
                }
            }
        }
        for (int i = 0; i < count; i++) {
            if (strncmp(now[i].pcTaskName, "IDLE", 4) == 0) {
                len += snprintf(line + len, sizeof(line) - len, "%s %lu%%, ", now[i].pcTaskName,
                                (unsigned long)((uint64_t)delta[i] * 100 / span));
            }
        }
        for (int k = 0; k < 6 && len < (int)sizeof(line) - 30; k++) {
            int best = -1;
            for (int i = 0; i < count; i++) {
                if (strncmp(now[i].pcTaskName, "IDLE", 4) != 0 && delta[i] > 0 &&
                    (best < 0 || delta[i] > delta[best])) {
                    best = i;
                }
            }
            if (best < 0) {
                break;
            }
            len += snprintf(line + len, sizeof(line) - len, "%s %lu%%%s", now[best].pcTaskName,
                            (unsigned long)((uint64_t)delta[best] * 100 / span), k < 5 ? ", " : "");
            delta[best] = 0;
        }
        ESP_LOGI(TAG, "load: %s", line);
    }
    for (int i = 0; i < count; i++) {
        last_task[i] = now[i].xHandle;
        last_time[i] = now[i].ulRunTimeCounter;
    }
    last_count = count;
    last_total = total;
}
#endif

static void heartbeat(void) {
    unsigned last_frames = 0;
    uint32_t last_shown  = 0;
    int64_t  last_us     = esp_timer_get_time();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        const int64_t       now    = esp_timer_get_time();
        const unsigned      frames = atomic_load(&frames_done);
        tpk_display_stats_t shown;
        tpk_display_get_stats(&shown);
        const float secs = (float)(now - last_us) / 1e6f;
        // Only counters that cost nothing. The largest free block walks the
        // whole heap under its lock, interrupts off: with 20 000 blocks that
        // made the DPI refresh late, a light-blue flash of the panel (the
        // fault of tanmatsu-fallout's heartbeat too). The dump of
        // hl_arenas.c still gives the free blocks when an allocation fails.
        size_t level_free, level_least, sound_free, sound_least, image_free, image_least;
        hl_arena_stats(HL_ARENA_LEVEL, &level_free, &level_least);
        hl_arena_stats(HL_ARENA_SOUND, &sound_free, &sound_least);
        hl_arena_stats(HL_ARENA_IMAGE, &image_free, &image_least);
        ESP_LOGI(TAG,
                 "alive: %.1f frames/s, %.1f shown, %lu replaced; internal %u free, PSRAM %u free; level heap %u "
                 "free (least %u); sound heap %u free (least %u); image heap %u free (least %u)",
                 (frames - last_frames) / secs, (shown.presented - last_shown) / secs, (unsigned long)shown.replaced,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)level_free, (unsigned)level_least,
                 (unsigned)sound_free, (unsigned)sound_least, (unsigned)image_free, (unsigned)image_least);
        hl_fastread_stats_t io;
        hl_fastread_stats(&io);
        ESP_LOGI(TAG, "reads: %lu calls (%lu bounced), %lu KB in %lu ms; sector cache %lu hits, %lu misses, %lu large",
                 (unsigned long)io.read_calls, (unsigned long)io.read_bounced, (unsigned long)io.read_kb,
                 (unsigned long)io.read_ms, (unsigned long)io.cache_hits, (unsigned long)io.cache_misses,
                 (unsigned long)io.cache_bypass);
        hl_open_stats_t op;
        hl_open_stats(&op);
        ESP_LOGI(TAG, "opens: %lu in %lu ms; stats: %lu in %lu ms, %lu answered from the missing-path cache",
                 (unsigned long)op.open_calls, (unsigned long)op.open_ms, (unsigned long)op.stat_calls,
                 (unsigned long)op.stat_ms, (unsigned long)op.stat_cached);
        uint32_t music_task, music_engine, gap_count, gap_ms;
        hl_music_stats(&music_task, &music_engine);
        hl_sound_stats(&gap_count, &gap_ms);
        ESP_LOGI(TAG, "sound: %lu gaps, %lu ms; music frames: %lu by its task, %lu by the engine",
                 (unsigned long)gap_count, (unsigned long)gap_ms, (unsigned long)music_task,
                 (unsigned long)music_engine);
#if !CONFIG_LOG_DEFAULT_LEVEL_NONE
        refresh_watch_log();
#endif
#if CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS
        task_load_log();
#endif
#if !CONFIG_LOG_DEFAULT_LEVEL_NONE
        {
            static uint32_t last[6];
            uint32_t        d[6];
            for (int i = 0; i < 6; i++) {
                d[i]    = hl_spans_counts[i] - last[i];
                last[i] = hl_spans_counts[i];
            }
            // cycles at 360 MHz in % of the interval
            const float cyc = secs * 360e6f / 100.0f;
            ESP_LOGI(TAG, "spans: full %.1f%%, reuse %.1f%%, end help %.1f%% spin %.1f%%; %lu lists, %lu by core 0",
                     d[0] / cyc, d[1] / cyc, d[2] / cyc, d[3] / cyc, (unsigned long)d[4], (unsigned long)d[5]);
        }
#endif
        last_frames = frames;
        last_shown  = shown.presented;
        last_us     = now;
    }
}

void app_main(void) {
    const bool crashed = tpk_crashlog_pending();

    esp_err_t res = nvs_flash_init();
    if (res == ESP_ERR_NVS_NO_FREE_PAGES || res == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize the BSP: %s", esp_err_to_name(res));
        return;
    }

    const bool have_card = mount_sd_card() == ESP_OK;
    if (have_card) {
        mkdir(DATA_DIR, 0777);
        tpk_sdlog_start(DATA_DIR "/log.txt", DATA_DIR "/log.old.txt");
    }
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);

    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "Half-Life %s, ELF %s", app->version, elf);
    ESP_LOGI(TAG, "At start: internal %u free (largest %u), PSRAM %u free (largest %u)",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));

    tpk_crashlog_report();
    tpk_crashlog_report_stall();
    tpk_sdlog_flush();
    if (crashed) {
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }

    if (!have_card || !have_file(DATA_DIR "/valve/pak0.pak") || !have_file(DATA_DIR "/valve/halflife.wad")) {
        ESP_LOGE(TAG, "No game data in " DATA_DIR "/valve");
        tpk_sdlog_flush();
        static const char* lines[] = {
            "Half-Life: game data not found",
            "",
            "Put your own copy of Half-Life on the SD card:",
            "  /halflife/valve/pak0.pak and the .wad files.",
            "tools/make-pak.py in the source makes them from",
            "the valve folder of a Steam install.",
            "",
            "Press any key to go back.",
        };
        show_message(lines, sizeof(lines) / sizeof(lines[0]));
        QueueHandle_t input = NULL;
        bsp_input_get_queue(&input);
        if (input != NULL) {
            xQueueReset(input);
            bsp_input_event_t event;
            while (xQueueReceive(input, &event, portMAX_DELAY) == pdTRUE &&
                   !(event.type == INPUT_EVENT_TYPE_NAVIGATION && event.args_navigation.state)) {
            }
        }
        hl_leave();
    }

#if !CONFIG_LOG_DEFAULT_LEVEL_NONE
    // Debug builds: the speaker's volume for a quiet test, 0-100.
    FILE* quiet = fopen(DATA_DIR "/volume.txt", "r");
    if (quiet != NULL) {
        int percent = 0;
        if (fscanf(quiet, "%d", &percent) == 1) {
            tpk_audio_set_volume(percent);
            ESP_LOGI(TAG, "Speaker volume %d from volume.txt", percent);
        }
        fclose(quiet);
    }
#endif

    game_folder = choose_game();
    tpk_crashlog_watch();
    TaskHandle_t engine = NULL;
    if (xTaskCreatePinnedToCoreWithCaps(engine_task, "hl-engine", ENGINE_STACK, NULL, 5, &engine, 0,
                                        MALLOC_CAP_SPIRAM) != pdPASS) {
        ESP_LOGE(TAG, "No memory for the engine's task");
        hl_leave();
    }
    struct stat trigger;
    if (stat(PROFILE_TRIGGER, &trigger) == 0 && trigger.st_size > 0) {  // emptied: off
        profiling = true;
        tpk_profiler_start(engine, 0);
        ESP_LOGI(TAG, "Profiling the engine task (" PROFILE_TRIGGER ")");
    }
    heartbeat();
}
