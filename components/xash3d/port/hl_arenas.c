// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The memory arenas (patch 0012, engine/common/zone.c): PSRAM blocks run by
// ESP-IDF's multi_heap, each for data of one lifetime.
//
// - The level heap holds what one level holds: models, their textures, the
//   client's entity arrays, the file a model is read from. It is nearly
//   empty at each level change, so the next map's big arrays always find
//   room. In the main heap they did not: after a few level changes its
//   largest free block was too small for c0a0c's lighting (builds 9, 13).
// - The sound heap holds the sound cache, which frees and loads sounds of
//   up to 823 KB during play, and the other files read whole.
//
// Each heap is made at its first allocation. When one is full, zone.c uses
// the main heap instead.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "hl_port.h"
#include "multi_heap.h"

static const char* TAG = "halflife";

// zone.c's MEM_ARENA_LEVEL and MEM_ARENA_SOUND
#define ARENAS 3

typedef struct {
    const char*         name;
    size_t              size;
    multi_heap_handle_t heap;
    uint8_t*            base;
    bool                tried;
} arena_t;

static arena_t arenas[ARENAS] = {
    [HL_ARENA_LEVEL] = {.name = "level heap", .size = HL_LEVEL_HEAP_SIZE},
    [HL_ARENA_SOUND] = {.name = "sound heap", .size = HL_SOUND_HEAP_SIZE},
};

static arena_t* arena_get(int index) {
    if (index <= 0 || index >= ARENAS) {
        return NULL;
    }
    arena_t* a = &arenas[index];
    if (a->heap != NULL) {
        return a;
    }
    if (a->tried) {
        return NULL;
    }
    a->tried = true;
    a->base  = heap_caps_malloc(a->size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (a->base == NULL) {
        ESP_LOGE(TAG, "%s: no %u bytes in PSRAM; its data goes in the main heap", a->name, (unsigned)a->size);
        return NULL;
    }
    a->heap = multi_heap_register(a->base, a->size);
    if (a->heap == NULL) {
        heap_caps_free(a->base);
        a->base = NULL;
        return NULL;
    }
    ESP_LOGI(TAG, "%s: %u bytes at %p", a->name, (unsigned)a->size, a->base);
    return a;
}

static arena_t* arena_of(const void* ptr) {
    for (int i = 1; i < ARENAS; i++) {
        const arena_t* a = &arenas[i];
        if (a->base != NULL && (const uint8_t*)ptr >= a->base && (const uint8_t*)ptr < a->base + a->size) {
            return &arenas[i];
        }
    }
    return NULL;
}

// int, as qboolean (common/xash3d_types.h)
int Sys_ArenaOwns(const void* ptr) {
    return arena_of(ptr) != NULL;
}

// What still lives in an arena when a big block does not fit: each live
// block of 4 KB and more, with the file and line that allocated it when it
// is one of zone.c's blocks (common/zone.c, memheader_t: on ILP32 the
// filename at offset 8, the line at 20, the sentinel 0xA1BA at 22), and
// each free block of 64 KB and more.
#define DUMP_BIG_USED (4 * 1024)
#define DUMP_BIG_FREE (64 * 1024)
#define DUMP_MAX      80

typedef struct {
    int    lines;
    size_t small_used, small_used_bytes;
} dump_t;

static bool dump_block(void* ptr, size_t size, int used, void* user) {
    dump_t* d = user;
    if (used && size < DUMP_BIG_USED) {
        d->small_used++;
        d->small_used_bytes += size;
        return true;
    }
    if (!used && size < DUMP_BIG_FREE) {
        return true;
    }
    if (d->lines++ >= DUMP_MAX) {
        return true;
    }
    const uint8_t* b = ptr;
    uint16_t       sentinel, line;
    const char*    file;
    memcpy(&sentinel, b + 22, sizeof(sentinel));
    memcpy(&line, b + 20, sizeof(line));
    memcpy(&file, b + 8, sizeof(file));
    if (used && sentinel == 0xA1BA && (esp_ptr_in_drom(file) || esp_ptr_external_ram(file))) {
        ESP_LOGW(TAG, "  %p %8u used  %s:%u", ptr, (unsigned)size, file, line);
    } else {
        ESP_LOGW(TAG, "  %p %8u %s", ptr, (unsigned)size, used ? "used" : "free");
    }
    return true;
}

static void dump_arena(arena_t* a, size_t wanted) {
    ESP_LOGW(TAG, "%s: no room for %u bytes; live blocks of %u bytes and more, free ones of %u and more:", a->name,
             (unsigned)wanted, DUMP_BIG_USED, DUMP_BIG_FREE);
    dump_t d = {0};
    multi_heap_walk(a->heap, dump_block, &d);
    ESP_LOGW(TAG, "  and %u smaller live blocks, %u bytes", (unsigned)d.small_used, (unsigned)d.small_used_bytes);
}

void* Sys_ArenaAlloc(int index, size_t size) {
    arena_t* a = arena_get(index);
    if (a == NULL) {
        return NULL;
    }
    void* ptr = multi_heap_malloc(a->heap, size);
    if (ptr == NULL && size >= 512 * 1024) {
        dump_arena(a, size);
    }
    return ptr;
}

void Sys_ArenaFree(void* ptr) {
    multi_heap_free(arena_of(ptr)->heap, ptr);
}

// zone.c calls this only for a block an arena holds. When that arena has no
// room for the new size, the block moves to the main heap.
void* Sys_ArenaRealloc(void* ptr, size_t size) {
    arena_t* a     = arena_of(ptr);
    void*    moved = multi_heap_realloc(a->heap, ptr, size);
    if (moved != NULL) {
        return moved;
    }
    moved = malloc(size);
    if (moved == NULL) {
        return NULL;
    }
    const size_t old = multi_heap_get_allocated_size(a->heap, ptr);
    memcpy(moved, ptr, old < size ? old : size);
    multi_heap_free(a->heap, ptr);
    return moved;
}

void hl_arena_stats(int index, size_t* free_bytes, size_t* largest, size_t* least_free) {
    *free_bytes = 0;
    *largest    = 0;
    *least_free = 0;
    if (index <= 0 || index >= ARENAS || arenas[index].heap == NULL) {
        return;
    }
    multi_heap_info_t info;
    multi_heap_get_info(arenas[index].heap, &info);
    *free_bytes = info.total_free_bytes;
    *largest    = info.largest_free_block;
    *least_free = info.minimum_free_bytes;
}
