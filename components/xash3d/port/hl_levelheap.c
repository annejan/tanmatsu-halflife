// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The level heap (patch 0012, engine/common/zone.c): one PSRAM block, kept
// for the data of one level only, the world model's pool and the textures
// ref_soft makes while the world loads. It is empty again after each level
// change, so the next map's big arrays always find room. In the main heap
// they did not: after two level changes its largest free block was 1.7 MB,
// and c0a0c's lighting needs 806 KB in one piece (build 9).
//
// The heap is made at the first allocation. When it is full, zone.c uses
// the main heap instead.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "hl_port.h"
#include "multi_heap.h"

static const char* TAG = "halflife";

static multi_heap_handle_t level_heap;
static uint8_t*            level_base;
static size_t              level_size;
static bool                level_tried;

static bool level_heap_init(void) {
    if (level_heap != NULL) {
        return true;
    }
    if (level_tried) {
        return false;
    }
    level_tried = true;
    level_base  = heap_caps_malloc(HL_LEVEL_HEAP_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (level_base == NULL) {
        ESP_LOGE(TAG, "level heap: no %u bytes in PSRAM; levels go in the main heap", (unsigned)HL_LEVEL_HEAP_SIZE);
        return false;
    }
    level_heap = multi_heap_register(level_base, HL_LEVEL_HEAP_SIZE);
    if (level_heap == NULL) {
        heap_caps_free(level_base);
        level_base = NULL;
        return false;
    }
    level_size = HL_LEVEL_HEAP_SIZE;
    ESP_LOGI(TAG, "level heap: %u bytes at %p", (unsigned)level_size, level_base);
    return true;
}

// int, as qboolean (common/xash3d_types.h)
int Sys_LevelHeapOwns(const void* ptr) {
    return level_base != NULL && (const uint8_t*)ptr >= level_base && (const uint8_t*)ptr < level_base + level_size;
}

void* Sys_LevelHeapAlloc(size_t size) {
    if (!level_heap_init()) {
        return NULL;
    }
    return multi_heap_malloc(level_heap, size);
}

void Sys_LevelHeapFree(void* ptr) {
    multi_heap_free(level_heap, ptr);
}

// zone.c calls this only for a block the level heap holds. When the level
// heap has no room for the new size, the block moves to the main heap.
void* Sys_LevelHeapRealloc(void* ptr, size_t size) {
    void* moved = multi_heap_realloc(level_heap, ptr, size);
    if (moved != NULL) {
        return moved;
    }
    moved = malloc(size);
    if (moved == NULL) {
        return NULL;
    }
    const size_t old = multi_heap_get_allocated_size(level_heap, ptr);
    memcpy(moved, ptr, old < size ? old : size);
    multi_heap_free(level_heap, ptr);
    return moved;
}

void hl_level_heap_stats(size_t* free_bytes, size_t* largest, size_t* least_free) {
    if (level_heap == NULL) {
        *free_bytes = 0;
        *largest    = 0;
        *least_free = 0;
        return;
    }
    multi_heap_info_t info;
    multi_heap_get_info(level_heap, &info);
    *free_bytes = info.total_free_bytes;
    *largest    = info.largest_free_block;
    *least_free = info.minimum_free_bytes;
}
