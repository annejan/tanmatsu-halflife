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
// - The image heap holds ImageLib's pool: pictures decoded on their way to
//   the renderer, a sky face 256 KB of RGBA, freed when the renderer has
//   its copy (patch 0041).
//
// Each heap is made at its first allocation. When one is full, zone.c uses
// the main heap instead.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_memory_utils.h"
#include "hl_port.h"
#include "multi_heap.h"

static const char* TAG = "halflife";

// zone.c's MEM_ARENA_LEVEL, MEM_ARENA_SOUND and MEM_ARENA_IMAGE
#define ARENAS 4

// The level heap starts with a slot for the client's entity array
// (cl_game.c, CL_InitEdicts: 900 cl_entity_t, 1490425 bytes with zone.c's
// header). The array is made again at every level, while the previous
// level's data is still loaded; on its own in the heap it landed in the
// middle and cut the free space in two (c5a1 on the badge, build 30). In
// its slot it stays at one address. A bigger request goes to the heap.
#define EDICTS_SLOT_MIN  (1024 * 1024)
#define EDICTS_SLOT_SIZE (1500 * 1024)

typedef struct {
    const char*         name;
    size_t              size;
    size_t              slot_size;  // at base, before the heap
    multi_heap_handle_t heap;
    uint8_t*            base;
    bool                tried, slot_used;
} arena_t;

static arena_t arenas[ARENAS] = {
    [HL_ARENA_LEVEL] = {.name = "level heap", .size = HL_LEVEL_HEAP_SIZE, .slot_size = EDICTS_SLOT_SIZE},
    [HL_ARENA_SOUND] = {.name = "sound heap", .size = HL_SOUND_HEAP_SIZE},
    [HL_ARENA_IMAGE] = {.name = "image heap", .size = HL_IMAGE_HEAP_SIZE},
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
    a->heap = multi_heap_register(a->base + a->slot_size, a->size - a->slot_size);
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

// Off unless built with -DHL_ARENA_DUMP=1: the walk over the main heap keeps
// interrupts off for 18 to 32 ms, and the panel then starts its refresh late,
// a light-blue blink (build 59: two at each level load of Opposing Force).
#ifndef HL_ARENA_DUMP
#define HL_ARENA_DUMP 0
#endif

#if HL_ARENA_DUMP
// What still lives in an arena when a big block does not fit. Every live
// block is one of zone.c's (common/zone.c): a big header (ILP32: the file
// name at offset 8, the pool at 16, the line at 20, sentinel 0xA1BA at 22)
// or a compact one (the pool at 8, sentinel 0xAD1E at 14, no file). The
// live blocks are counted by pool and allocation site; free blocks of
// 64 KB and more are listed with the live blocks between them.
#define DUMP_BIG_FREE (64 * 1024)
#define DUMP_SITES    96
#define DUMP_LINES    12

const char* Sys_ArenaPoolName(uint32_t poolptr);  // zone.c, patch 0027

typedef struct {
    const char* pool;
    const char* file;
    uint16_t    line;
    uint32_t    count;
    size_t      bytes;
} dump_site_t;

typedef struct {
    dump_site_t sites[DUMP_SITES];
    int         nsites, lines;
    uint32_t    other_count;
    size_t      other_bytes;
    uint32_t    used_run;  // live blocks since the last big free block
    size_t      used_run_bytes;
} dump_t;

static void dump_site(dump_t* d, const char* pool, const char* file, uint16_t line, size_t size) {
    for (int i = 0; i < d->nsites; i++) {
        dump_site_t* s = &d->sites[i];
        if (s->pool == pool && s->file == file && s->line == line) {
            s->count++;
            s->bytes += size;
            return;
        }
    }
    if (d->nsites < DUMP_SITES) {
        d->sites[d->nsites++] = (dump_site_t){pool, file, line, 1, size};
        return;
    }
    d->other_count++;
    d->other_bytes += size;
}

static void dump_used(dump_t* d, const uint8_t* b, size_t size) {
    uint16_t    big, small, line;
    uint32_t    pool;
    const char* file;
    memcpy(&big, b + 22, sizeof(big));
    memcpy(&small, b + 14, sizeof(small));
    if (big == 0xA1BA) {
        memcpy(&file, b + 8, sizeof(file));
        memcpy(&pool, b + 16, sizeof(pool));
        memcpy(&line, b + 20, sizeof(line));
        if (!esp_ptr_in_drom(file) && !esp_ptr_external_ram(file)) {
            file = "?";
        }
        dump_site(d, Sys_ArenaPoolName(pool), file, line, size);
    } else if (small == 0xAD1E) {
        memcpy(&pool, b + 8, sizeof(pool));
        dump_site(d, Sys_ArenaPoolName(pool), "(small)", 0, size);
    } else {
        dump_site(d, "not zone.c", "", 0, size);
    }
}

static bool dump_block(void* ptr, size_t size, int used, void* user) {
    dump_t*        d = user;
    const uint8_t* b = ptr;
    if (used) {
        dump_used(d, b, size);
        d->used_run++;
        d->used_run_bytes += size;
        return true;
    }
    if (size < DUMP_BIG_FREE) {
        return true;
    }
    if (d->lines++ < DUMP_LINES) {
        ESP_LOGW(TAG, "  %u live blocks, %u bytes; then %p: %u free", (unsigned)d->used_run,
                 (unsigned)d->used_run_bytes, ptr, (unsigned)size);
    }
    d->used_run       = 0;
    d->used_run_bytes = 0;
    return true;
}

static void dump_sites(const char* what, dump_t* d) {
    // Biggest first (a selection sort over at most DUMP_SITES entries).
    for (int i = 0; i < d->nsites; i++) {
        int best = i;
        for (int j = i + 1; j < d->nsites; j++) {
            if (d->sites[j].bytes > d->sites[best].bytes) {
                best = j;
            }
        }
        const dump_site_t t = d->sites[i];
        d->sites[i]         = d->sites[best];
        d->sites[best]      = t;
    }
    size_t total = d->other_bytes;
    for (int i = 0; i < d->nsites; i++) {
        total += d->sites[i].bytes;
    }
    ESP_LOGW(TAG, "%s: %u bytes live, by pool and site:", what, (unsigned)total);
    for (int i = 0; i < d->nsites && i < 40; i++) {
        const dump_site_t* s = &d->sites[i];
        ESP_LOGW(TAG, "  %5u blocks %8u bytes  %s  %s:%u", (unsigned)s->count, (unsigned)s->bytes,
                 s->pool ? s->pool : "?", s->file, s->line);
    }
    if (d->other_count) {
        ESP_LOGW(TAG, "  %5u blocks %8u bytes  other sites", (unsigned)d->other_count, (unsigned)d->other_bytes);
    }
}

static bool dump_main_block(walker_heap_into_t heap, walker_block_info_t block, void* user) {
    (void)heap;
    if (block.used && esp_ptr_external_ram(block.ptr) && arena_of(block.ptr) == NULL) {
        dump_used(user, block.ptr, block.size);
    }
    return true;
}

static dump_t dump;  // 2 KB, off the engine's stack

static void dump_arena(arena_t* a, size_t wanted) {
    // At most once every 20 s: a full heap fails many allocations in a row.
    static int64_t last;
    const int64_t  now = esp_timer_get_time();
    if (last != 0 && now - last < 20 * 1000000) {
        return;
    }
    last = now;
    ESP_LOGW(TAG, "%s: no room for %u bytes. Free blocks of %u bytes and more:", a->name, (unsigned)wanted,
             DUMP_BIG_FREE);
    memset(&dump, 0, sizeof(dump));
    multi_heap_walk(a->heap, dump_block, &dump);
    ESP_LOGW(TAG, "  %u live blocks, %u bytes at the end", (unsigned)dump.used_run, (unsigned)dump.used_run_bytes);
    dump_sites(a->name, &dump);
    // The main heap in PSRAM: what lives there besides the arenas.
    memset(&dump, 0, sizeof(dump));
    heap_caps_walk(MALLOC_CAP_SPIRAM, dump_main_block, &dump);
    dump_sites("main heap (PSRAM)", &dump);
}
#else
static void dump_arena(const arena_t* a, size_t wanted) {
    ESP_LOGD(TAG, "%s: no room for %u bytes, to the main heap", a->name, (unsigned)wanted);
}
#endif

void* Sys_ArenaAlloc(int index, size_t size) {
    arena_t* a = arena_get(index);
    if (a == NULL) {
        return NULL;
    }
    if (a->slot_size && !a->slot_used && size >= EDICTS_SLOT_MIN && size <= a->slot_size) {
        a->slot_used = true;
        return a->base;
    }
    void* ptr = multi_heap_malloc(a->heap, size);
    if (ptr == NULL && (size >= 512 * 1024 || (index == HL_ARENA_LEVEL && size >= 4096))) {
        dump_arena(a, size);
    }
    return ptr;
}

void Sys_ArenaFree(void* ptr) {
    arena_t* a = arena_of(ptr);
    if (a->slot_size && ptr == a->base) {
        a->slot_used = false;
        return;
    }
    multi_heap_free(a->heap, ptr);
}

// zone.c calls this only for a block an arena holds. When that arena has no
// room for the new size, the block moves to the main heap.
void* Sys_ArenaRealloc(void* ptr, size_t size) {
    arena_t* a = arena_of(ptr);
    if (a->slot_size && ptr == a->base) {
        if (size <= a->slot_size) {
            return ptr;
        }
        void* moved = malloc(size);
        if (moved != NULL) {
            memcpy(moved, ptr, a->slot_size);
            a->slot_used = false;
        }
        return moved;
    }
    void* moved = multi_heap_realloc(a->heap, ptr, size);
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

void hl_arena_stats(int index, size_t* free_bytes, size_t* least_free) {
    *free_bytes = 0;
    *least_free = 0;
    if (index <= 0 || index >= ARENAS || arenas[index].heap == NULL) {
        return;
    }
    // Both kept by the heap as it goes: no walk (see main.c, heartbeat).
    *free_bytes = multi_heap_free_size(arenas[index].heap);
    *least_free = multi_heap_minimum_free_size(arenas[index].heap);
}
