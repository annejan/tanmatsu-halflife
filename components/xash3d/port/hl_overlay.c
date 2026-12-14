// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The game code from the SD card (patch 0013, engine/platform/misc/
// lib_static.c). hlsdk-portable's server and client are under Valve's
// Half-Life 1 SDK licence, which does not go with the GPL: they are not in
// the app, but in one file per game, <game>.ovl (components/xash3d/overlay/).
// It is linked to run at the address of hl_overlay_area, against the app's
// own symbols, so loading it is a copy, a cache sync and its constructors.
// After tanmatsu-scummvm's port/tanmatsu_plugins.cpp.

#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_heap_caps_init.h"
#include "esp_log.h"
#include "hl_overlay_head.h"
#include "hl_port.h"

static const char* TAG = "halflife";

// The image's code, data and .bss: the overlay link checks that it fits.
EXT_RAM_BSS_ATTR __attribute__((aligned(128))) uint8_t hl_overlay_area[HL_OVERLAY_AREA_KB * 1024];

static const hl_overlay_head_t* loaded;
static bool                     tried;

// The functions a save file can name, after the image in the file
// (overlay/link_overlay.py): "HFNT", a count, then (address, FNV-1a of the
// mangled name) pairs sorted by address. A save keeps "hl:<hash>", so it
// still loads after the code has moved (patch 0029).
#define TABLE_MAGIC 0x544E4648u
typedef struct {
    uint32_t address, hash;
} save_name_t;
static save_name_t* save_names;
static uint32_t     save_name_count;

static void load_save_names(FILE* f, const char* path) {
    uint32_t head[2];
    if (fread(head, sizeof(head), 1, f) != 1 || head[0] != TABLE_MAGIC || head[1] == 0 || head[1] > 65536) {
        ESP_LOGW(TAG, "%s: no table of function names: saves name functions by offset", path);
        return;
    }
    save_name_t* table = heap_caps_malloc(head[1] * sizeof(save_name_t), MALLOC_CAP_SPIRAM);
    if (table == NULL || fread(table, sizeof(save_name_t), head[1], f) != head[1]) {
        ESP_LOGE(TAG, "%s: table of function names unreadable", path);
        heap_caps_free(table);
        return;
    }
    save_names      = table;
    save_name_count = head[1];
}

const char* Sys_OverlayNameForFunction(void* function) {
    const uint32_t address = (uint32_t)function;
    uint32_t       lo = 0, hi = save_name_count;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (save_names[mid].address < address) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo == save_name_count || save_names[lo].address != address) {
        return NULL;
    }
    static char name[16];
    snprintf(name, sizeof(name), "hl:%08" PRIx32, save_names[lo].hash);
    return name;
}

// int, as qboolean (common/xash3d_types.h)
int Sys_OverlayFunctionFromName(const char* name, void** function) {
    *function = NULL;
    if (save_names == NULL) {
        return false;
    }
    if (strncmp(name, "hl:", 3) == 0) {
        const uint32_t hash = (uint32_t)strtoul(name + 3, NULL, 16);
        for (uint32_t i = 0; i < save_name_count; i++) {
            if (save_names[i].hash == hash) {
                *function = (void*)save_names[i].address;
                return true;
            }
        }
        ESP_LOGW(TAG, "save names a function this game code does not have: %s", name);
        return true;
    }
    if (strncmp(name, "ofs:", 4) == 0) {
        // An offset from the build that wrote the save: with other code it
        // lands anywhere, often in the middle of a function.
        static bool told;
        if (!told) {
            told = true;
            ESP_LOGW(TAG, "this save is from an older build: its entities lose their functions (%s)", name);
        }
        return true;
    }
    return false;
}

static void app_sha(char out[65]) {
    const uint8_t* sha = esp_app_get_description()->app_elf_sha256;
    for (int i = 0; i < 32; i++) {
        snprintf(out + 2 * i, 3, "%02x", sha[i]);
    }
}

// Reads <path> into the overlay area and checks it against this app.
static bool load_file(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return false;
    }
    hl_overlay_head_t head;
    bool              ok = fread(&head, sizeof(head), 1, f) == 1;
    char              sha[65];
    app_sha(sha);
    if (!ok || head.magic != HL_OVERLAY_MAGIC || head.head_version != HL_OVERLAY_HEAD_VERSION) {
        ESP_LOGE(TAG, "%s: not a game overlay", path);
        ok = false;
    } else if (memcmp(head.app_elf_sha256, sha, 64) != 0) {
        ESP_LOGE(TAG, "%s: made for app %.16s, this is %.16s: install the overlay of this build", path,
                 head.app_elf_sha256, sha);
        ok = false;
    } else if (head.link_address != (uint32_t)hl_overlay_area || head.file_end > head.end ||
               head.end - head.link_address > sizeof(hl_overlay_area)) {
        ESP_LOGE(TAG, "%s: does not fit the overlay area at %p (%u bytes)", path, hl_overlay_area,
                 (unsigned)sizeof(hl_overlay_area));
        ok = false;
    }
    const size_t file_size = head.file_end - head.link_address;
    const size_t mem_size  = head.end - head.link_address;
    if (ok) {
        memcpy(hl_overlay_area, &head, sizeof(head));
        ok = fread(hl_overlay_area + sizeof(head), 1, file_size - sizeof(head), f) == file_size - sizeof(head);
        if (!ok) {
            ESP_LOGE(TAG, "%s: shorter than its head says (%u bytes)", path, (unsigned)file_size);
        } else {
            load_save_names(f, path);
        }
    }
    fclose(f);
    if (!ok) {
        memset(hl_overlay_area, 0, sizeof(head));
        return false;
    }
    memset(hl_overlay_area + file_size, 0, mem_size - file_size);
    // The code went in through the data cache: write it out to PSRAM, and
    // drop whatever the instruction cache holds of that range. The size is
    // rounded up to 128 bytes, which fits either L2 cache line.
    const size_t sync_size = (mem_size + 127) & ~(size_t)127;
    if (esp_cache_msync(hl_overlay_area, sync_size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA) !=
            ESP_OK ||
        esp_cache_msync(hl_overlay_area, sync_size, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_INST) !=
            ESP_OK) {
        ESP_LOGE(TAG, "%s: cache sync of the overlay area failed", path);
        memset(hl_overlay_area, 0, sizeof(head));
        return false;
    }
    loaded = (const hl_overlay_head_t*)hl_overlay_area;
    for (const hl_overlay_func_t* ctor = loaded->ctors; ctor < loaded->ctors_end; ctor++) {
        (*ctor)();
    }
    ESP_LOGI(TAG, "%s: game code loaded, %u bytes (%u in memory)", path, (unsigned)file_size, (unsigned)mem_size);
    // The area fits the biggest game (Opposing Force); the rest of it goes
    // to the PSRAM heap. One game per run: the engine restarts the app for
    // another one.
    const uintptr_t tail = (uintptr_t)hl_overlay_area + sync_size;
    const uintptr_t end  = (uintptr_t)hl_overlay_area + sizeof(hl_overlay_area);
    if (end > tail && end - tail >= 16 * 1024) {
        const uint32_t caps[] = {MALLOC_CAP_SPIRAM | MALLOC_CAP_DEFAULT, 0,
                                 MALLOC_CAP_8BIT | MALLOC_CAP_32BIT | MALLOC_CAP_SIMD};
        if (heap_caps_add_region_with_caps(caps, tail, end) == ESP_OK) {
            ESP_LOGI(TAG, "%u bytes of the overlay area to the heap", (unsigned)(end - tail));
        }
    }
    return true;
}

// The engine's table of a library that is not in the app (patch 0013):
// "server" or "client", from the overlay of the game it runs.
void* Sys_OverlayLibrary(const char* name) {
    if (!tried) {
        tried                = true;
        const char* game     = GI->gamefolder;
        const char* base     = getenv("XASH3D_BASEDIR");
        char        path[160];
        // Where the app repository puts the app's files, then next to the game data.
        snprintf(path, sizeof(path), "/sd/apps/%s/%s.ovl", HL_APP_SLUG, game);
        if (!load_file(path)) {
            snprintf(path, sizeof(path), "%s/%s.ovl", base != NULL ? base : "/sd/halflife", game);
            if (!load_file(path)) {
                ESP_LOGE(TAG, "No game code for %s: put %s.ovl of this build in /sd/apps/%s or %s", game, game,
                         HL_APP_SLUG, base != NULL ? base : "/sd/halflife");
            }
        }
    }
    if (loaded == NULL) {
        return NULL;
    }
    if (strcmp(name, "server") == 0) {
        return (void*)loaded->server_exports;
    }
    if (strcmp(name, "client") == 0) {
        return (void*)loaded->client_exports;
    }
    return NULL;
}
