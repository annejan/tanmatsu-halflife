// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The solid surfaces of the software renderer drawn by both cores (patch
// 0048). D_SolidSurf finds a surface's pixels in the surface cache and its
// gradients, then hands its span list over instead of drawing it. A task on
// core 1 draws the lists while the engine's core goes on with the next
// surface; at the end of D_DrawSurfaces the engine's core helps until the
// queue is empty.
//
// No locks are needed between surfaces: the edge scan gives each pixel of the
// picture to one surface only, so no two lists write the same pixel. Two
// things must wait for the queue: new surface pixels that land on a block a
// queued list still reads (R_SolidSpansReuseHook), and the code after
// D_DrawSurfaces, which reuses the spans (R_SolidSpansFinishHook).
//
// With r_core1 1 (patch 0061) the engine does not wait at the end of the
// walls: it prepares the models meanwhile, and their opaque triangles go in a
// second queue. Those start when all walls are drawn, because they read and
// write the depth buffer, and are drawn in their own order by one core at a
// time (hl_triangles.c).
//
// The two loops below are D_DrawSpans16 and D_DrawZSpans (ref/soft/r_scan.c)
// with their globals in a job. With HL_SPANS_CHECK (PC only) the engine draws
// as upstream does and this file checks each queued list against the picture.

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "r_local.h"
#include "hl_triangles.h"

#ifdef ESP_PLATFORM
#include "esp_attr.h"  // DRAM_ATTR: linker.lf puts the renderer's .bss in PSRAM
#else
#define DRAM_ATTR
#endif

// A power of two. c2a1 has about 270 lists a frame: with 64 the engine's core
// drew walls because the queue was full, while core 1 had time left.
#define JOBS 256

typedef struct {
    const espan_t* spans;
    const pixel_t* texels;
    int            width;
    float          sdivzstepu, tdivzstepu, zistepu;
    float          sdivzstepv, tdivzstepv, zistepv;
    float          sdivzorigin, tdivzorigin, ziorigin;
    fixed16_t      sadjust, tadjust, bbextents, bbextentt;
    pixel_t*       view;
    short*         depth;
    int            view_width, depth_width;
    uint32_t       busy;  // 1 from the push until the list is drawn
} span_job_t;

static span_job_t           jobs[JOBS];  // 29 KB of PSRAM
static DRAM_ATTR uint32_t   pushed;   // written by the engine's core only
static DRAM_ATTR uint32_t   claimed;  // the next job to draw
static DRAM_ATTR uint32_t   oldest;   // the engine's core: all jobs before it are drawn
static DRAM_ATTR uint32_t   drawn;    // how many jobs are drawn

#define TRIANGLES_MOST 1024  // a power of two
#define TRI_BATCH 16   // drawn per turn with the lock; worth waking the task for

// The queue is in the span memory that the walls left free (r_main.c).
static hl_triangle_t*     triangles;
static DRAM_ATTR uint32_t tri_room;    // how many fit, a power of two
static DRAM_ATTR uint32_t tri_pushed;  // written by the engine's core only
static DRAM_ATTR uint32_t tri_drawn;   // written by who holds tri_lock
static DRAM_ATTR uint32_t tri_lock;
static bool               tri_open;    // between R_TrianglesBeginHook and -EndHook
static bool               scene_split;

static inline fixed16_t clamp(fixed16_t value, fixed16_t low, fixed16_t high) {
    // The upper limit first, as upstream does: a surface narrower than
    // `low` keeps its own limit.
    return value > high ? high : value < low ? low : value;
}

static void draw_colour(const span_job_t* j, const espan_t* span, pixel_t* dest) {
    const pixel_t* const texels = j->texels;
    const int            width  = j->width;
    const float          du = (float)span->u, dv = (float)span->v;
    const float          sdivz8 = j->sdivzstepu * 8, tdivz8 = j->tdivzstepu * 8, zi8 = j->zistepu * 8;

    float     sdivz = j->sdivzorigin + dv * j->sdivzstepv + du * j->sdivzstepu;
    float     tdivz = j->tdivzorigin + dv * j->tdivzstepv + du * j->tdivzstepu;
    float     zi    = j->ziorigin + dv * j->zistepv + du * j->zistepu;
    float     z     = (float)0x10000 / zi;
    fixed16_t s     = clamp((int)(sdivz * z) + j->sadjust, 0, j->bbextents);
    fixed16_t t     = clamp((int)(tdivz * z) + j->tadjust, 0, j->bbextentt);
    fixed16_t sstep = 0, tstep = 0;
    int       count = span->count;

    do {
        int n = count >= 8 ? 8 : count;
        count -= n;
        if (count) {
            sdivz += sdivz8;
            tdivz += tdivz8;
            zi    += zi8;
            z      = (float)0x10000 / zi;
            sstep  = (clamp((int)(sdivz * z) + j->sadjust, 8, j->bbextents) - s) >> 3;
            tstep  = (clamp((int)(tdivz * z) + j->tadjust, 8, j->bbextentt) - t) >> 3;
        } else {
            const float last = (float)(n - 1);
            sdivz += j->sdivzstepu * last;
            tdivz += j->tdivzstepu * last;
            zi    += j->zistepu * last;
            z      = (float)0x10000 / zi;
            if (n > 1) {
                sstep = (clamp((int)(sdivz * z) + j->sadjust, 8, j->bbextents) - s) / (n - 1);
                tstep = (clamp((int)(tdivz * z) + j->tadjust, 8, j->bbextentt) - t) / (n - 1);
            }
        }
        do {
            *dest++  = texels[(s >> 16) + (t >> 16) * width];
            s       += sstep;
            t       += tstep;
        } while (--n > 0);
    } while (count > 0);
}

static void draw_depth(const span_job_t* j, const espan_t* span, short* dest) {
    const int   izistep = (int)(j->zistepu * 0x8000 * 0x10000);
    const float du = (float)span->u, dv = (float)span->v;
    const float zi    = j->ziorigin + dv * j->zistepv + du * j->zistepu;
    int         izi   = (int)(zi * 0x8000 * 0x10000);
    int         count = span->count;

    if (((uintptr_t)dest & 2) && count > 0) {
        *dest++  = (short)(izi >> 16);
        izi     += izistep;
        count--;
    }
    for (; count >= 2; count -= 2) {
        unsigned two  = (unsigned)(izi >> 16) & 0xFFFF;
        izi          += izistep;
        two          |= (unsigned)izi & 0xFFFF0000;
        izi          += izistep;
        memcpy(__builtin_assume_aligned(dest, 4), &two, sizeof(two));
        dest += 2;
    }
    if (count > 0) {
        *dest = (short)(izi >> 16);
    }
}

#ifdef HL_SPANS_CHECK
#include <stdio.h>
#include <stdlib.h>

// The picture was drawn by upstream's own functions: draw the list again,
// late, and compare. A difference is a wrong loop, two surfaces on one pixel,
// or surface pixels replaced while a list still needed them.
static void run(span_job_t* j) {
    static unsigned long lists, pixels, bad;
    for (const espan_t* span = j->spans; span != NULL; span = span->pnext) {
        _Alignas(4) short depth[2050];
        pixel_t           colour[2048];
        const pixel_t*    view = j->view + j->view_width * span->v + span->u;
        const short*      zbuf = j->depth + j->depth_width * span->v + span->u;
        short*            d    = depth + (((uintptr_t)zbuf >> 1) & 1);
        draw_colour(j, span, colour);
        draw_depth(j, span, d);
        if (memcmp(colour, view, span->count * sizeof(pixel_t)) != 0) {
            bad++;
        }
        if (memcmp(d, zbuf, span->count * sizeof(short)) != 0) {
            bad++;
        }
        pixels += span->count;
    }
    if (++lists % 20000 == 0) {
        fprintf(stderr, "SPANCHECK %lu lists, %lu pixels, %lu bad spans\n", lists, pixels, bad);
    }
}
#else
static void run(span_job_t* j) {
    const espan_t* span = j->spans;
    do {
        draw_colour(j, span, j->view + j->view_width * span->v + span->u);
        draw_depth(j, span, j->depth + j->depth_width * span->v + span->u);
    } while ((span = span->pnext) != NULL);
}
#endif

// Draws one job of the queue; false when all of them are taken.
static bool help(void) {
    uint32_t i = __atomic_load_n(&claimed, __ATOMIC_RELAXED);
    do {
        if (i == __atomic_load_n(&pushed, __ATOMIC_ACQUIRE)) {
            return false;
        }
    } while (!__atomic_compare_exchange_n(&claimed, &i, i + 1, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED));
    span_job_t* j = &jobs[i % JOBS];
    run(j);
    __atomic_store_n(&j->busy, 0, __ATOMIC_RELEASE);
    __atomic_fetch_add(&drawn, 1, __ATOMIC_RELEASE);
    return true;
}

// Draws some triangles; false when there are none, a wall is not drawn yet or
// the other core is at it.
static bool help_triangles(void) {
    uint32_t i = __atomic_load_n(&tri_drawn, __ATOMIC_ACQUIRE);
    if (i == __atomic_load_n(&tri_pushed, __ATOMIC_ACQUIRE) ||
#ifndef HL_SPANS_BROKEN  // tools/spantest: does the test see a model drawn too early?
        __atomic_load_n(&drawn, __ATOMIC_ACQUIRE) != __atomic_load_n(&pushed, __ATOMIC_ACQUIRE) ||
#endif
        __atomic_exchange_n(&tri_lock, 1, __ATOMIC_ACQUIRE)) {
        return false;
    }
    i                  = __atomic_load_n(&tri_drawn, __ATOMIC_RELAXED);
    const uint32_t end = __atomic_load_n(&tri_pushed, __ATOMIC_ACQUIRE);
    for (int n = 0; n < TRI_BATCH && i != end; n++) {
        hl_triangle_draw(&triangles[i & (tri_room - 1)]);
        __atomic_store_n(&tri_drawn, ++i, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&tri_lock, 0, __ATOMIC_RELEASE);
    return true;
}

#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Below hl-blit (4), which only converts the last picture, and the sound.
#define SPAN_TASK_PRIORITY 3
#define SPAN_TASK_STACK    2560

// Debug builds: where the engine's core spends its time with the queue,
// in CPU cycles, and how many lists it drew itself (main.c prints them).
#if !CONFIG_LOG_DEFAULT_LEVEL_NONE
#include "esp_cpu.h"
enum { SC_FULL, SC_REUSE, SC_FINISH_HELP, SC_FINISH_SPIN, SC_PUSHED, SC_HELPED, SC_TRI_FULL, SC_TRI_END, SC_TRIANGLES, SC_COUNT };
extern uint32_t hl_spans_counts[SC_COUNT];
#define SC_NOW()       esp_cpu_get_cycle_count()
#define SC_ADD(i, n)   (hl_spans_counts[i] += (uint32_t)(n))
#define SPAN_STATS     1
#endif

static TaskHandle_t task;

static void task_sleep(void) { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); }
static void task_wake(void) { xTaskNotifyGive(task); }

static void worker(void);
static void span_task(void* arg) {
    (void)arg;
    worker();
}
static bool task_create(void) {
    if (xTaskCreatePinnedToCore(span_task, "hl-spans", SPAN_TASK_STACK, NULL, SPAN_TASK_PRIORITY, &task, 1) ==
        pdPASS) {
        return true;
    }
    ESP_LOGW("halflife", "No memory for the span task: all spans on the engine's core");
    return false;
}
#else
// PC: a thread, to test the queues (tools/spantest).
#include <pthread.h>
#include <semaphore.h>
static sem_t task_sem;
static void  task_sleep(void) { sem_wait(&task_sem); }
static void  task_wake(void) { sem_post(&task_sem); }
static void  worker(void);
static void* span_thread(void* arg) {
    worker();
    return arg;
}
static bool task_create(void) {
    pthread_t thread;
    return sem_init(&task_sem, 0, 0) == 0 && pthread_create(&thread, NULL, span_thread, NULL) == 0;
}
#endif

static DRAM_ATTR uint32_t frame_open;  // 1 while D_DrawSurfaces pushes: do not sleep
static DRAM_ATTR uint32_t asleep;      // the task sleeps or is about to

static void worker(void) {
    for (;;) {
        __atomic_store_n(&asleep, 1, __ATOMIC_SEQ_CST);
        // Look once more: work may have come before `asleep` was set.
        if (claimed == __atomic_load_n(&pushed, __ATOMIC_SEQ_CST) &&
            __atomic_load_n(&tri_drawn, __ATOMIC_SEQ_CST) == __atomic_load_n(&tri_pushed, __ATOMIC_SEQ_CST) &&
            !__atomic_load_n(&frame_open, __ATOMIC_SEQ_CST)) {
            task_sleep();
        }
        __atomic_store_n(&asleep, 0, __ATOMIC_SEQ_CST);
        while (help() || help_triangles() || __atomic_load_n(&frame_open, __ATOMIC_ACQUIRE)) {
        }
    }
}

static void wake_if_asleep(void) {
    if (__atomic_load_n(&asleep, __ATOMIC_SEQ_CST) && __atomic_exchange_n(&asleep, 0, __ATOMIC_SEQ_CST)) {
        task_wake();
    }
}

static CVAR_DEFINE_AUTO(r_core1, "1", 0, "tanmatsu: models drawn on core 1 while the next ones are prepared");

static bool ready(void) {
    static bool created, failed;
    if (!created && !failed) {
        gEngfuncs.Cvar_RegisterVariable(&r_core1);
        created = task_create();
        failed  = !created;
    }
    return created;
}

static void wake(void) {
    if (!frame_open) {
        __atomic_store_n(&frame_open, 1, __ATOMIC_SEQ_CST);
        wake_if_asleep();
    }
}

static void rest(void) {
    __atomic_store_n(&frame_open, 0, __ATOMIC_SEQ_CST);
}

#ifndef SPAN_STATS
#define SC_NOW()     0u
#define SC_ADD(i, n) ((void)(n))
enum { SC_FULL, SC_REUSE, SC_FINISH_HELP, SC_FINISH_SPIN, SC_PUSHED, SC_HELPED, SC_TRI_FULL, SC_TRI_END, SC_TRIANGLES };
#endif

static void wait_for(const span_job_t* j) {
    while (__atomic_load_n(&j->busy, __ATOMIC_ACQUIRE)) {
        if (help()) {
            SC_ADD(SC_HELPED, 1);
        }
    }
}

static void finish(void) {
    const uint32_t t0 = SC_NOW();
    while (help()) {
        SC_ADD(SC_HELPED, 1);
    }
    const uint32_t t1 = SC_NOW();
    for (; oldest != pushed; oldest++) {
        wait_for(&jobs[oldest % JOBS]);
    }
    SC_ADD(SC_FINISH_HELP, t1 - t0);
    SC_ADD(SC_FINISH_SPIN, SC_NOW() - t1);
}

qboolean R_SolidSpansHook(espan_t* spans) {
    if (!ready()) {
        return false;
    }
    if (tri_drawn != tri_pushed) {
        R_SolidSpansFinishHook();  // these walls come after the triangles in the queue
    }
    span_job_t* j = &jobs[pushed % JOBS];
    if (pushed - oldest == JOBS) {
        const uint32_t t0 = SC_NOW();
        wait_for(j);  // the oldest one
        oldest++;
        SC_ADD(SC_FULL, SC_NOW() - t0);
    }
    SC_ADD(SC_PUSHED, 1);
    *j = (span_job_t){
        .spans       = spans,
        .texels      = cacheblock,
        .width       = cachewidth,
        .sdivzstepu  = d_sdivzstepu,
        .tdivzstepu  = d_tdivzstepu,
        .zistepu     = d_zistepu,
        .sdivzstepv  = d_sdivzstepv,
        .tdivzstepv  = d_tdivzstepv,
        .zistepv     = d_zistepv,
        .sdivzorigin = d_sdivzorigin,
        .tdivzorigin = d_tdivzorigin,
        .ziorigin    = d_ziorigin,
        .sadjust     = sadjust,
        .tadjust     = tadjust,
        .bbextents   = bbextents,
        .bbextentt   = bbextentt,
        .view        = d_viewbuffer,
        .depth       = d_pzbuffer,
        .view_width  = r_screenwidth,
        .depth_width = d_zwidth,
        .busy        = 1,
    };
    __atomic_store_n(&pushed, pushed + 1, __ATOMIC_RELEASE);
    wake();
#ifdef HL_SPANS_CHECK
    return false;  // upstream's functions draw; run() compares
#else
    return true;
#endif
}

void R_SolidSpansFinishHook(void) {
    finish();
    rest();
    const uint32_t t0 = SC_NOW();
    while (__atomic_load_n(&tri_drawn, __ATOMIC_ACQUIRE) != tri_pushed) {
        help_triangles();
    }
    SC_ADD(SC_TRI_END, SC_NOW() - t0);
}

qboolean R_SceneSplitHook(void) {
#ifdef HL_SPANS_CHECK
    scene_split = false;
#else
    scene_split = ready() && r_core1.value != 0.0f && vid.height <= HL_TRIANGLE_ROWS;
#endif
    return scene_split;
}

void R_TrianglesBeginHook(void* memory, size_t size) {
    rest();  // no more walls: the task may sleep when there is nothing to draw
    // The queue is empty here, so the other core does not look at these.
    tri_room = TRIANGLES_MOST;
    while (tri_room * sizeof(hl_triangle_t) > size) {
        tri_room /= 2;
    }
    triangles = memory;
    tri_open  = scene_split && tri_room >= 2 * TRI_BATCH;
}

void R_TrianglesEndHook(void) {
    R_SolidSpansFinishHook();
    tri_open = false;
}

qboolean R_TriangleHook(void) {
    if (!tri_open) {
        return false;
    }
    if (d_pdrawspans != R_PolysetFillSpans8) {
        R_SolidSpansFinishHook();  // it blends with the picture
        return false;
    }
    if (tri_pushed - __atomic_load_n(&tri_drawn, __ATOMIC_ACQUIRE) == tri_room) {
        const uint32_t t0 = SC_NOW();
        do {
            if (!help()) {
                help_triangles();
            }
        } while (tri_pushed - __atomic_load_n(&tri_drawn, __ATOMIC_ACQUIRE) == tri_room);
        SC_ADD(SC_TRI_FULL, SC_NOW() - t0);
    }
    SC_ADD(SC_TRIANGLES, 1);
    hl_triangle_take(&triangles[tri_pushed & (tri_room - 1)]);
    __atomic_store_n(&tri_pushed, tri_pushed + 1, __ATOMIC_SEQ_CST);
    if (tri_pushed - __atomic_load_n(&tri_drawn, __ATOMIC_RELAXED) >= TRI_BATCH) {
        wake_if_asleep();
    }
    return true;
}

// The surface cache is about to write to [start, start + size).
void R_SolidSpansReuseHook(const void* start, int size) {
    const uint32_t  t0  = SC_NOW();
    const uintptr_t low = (uintptr_t)start, high = low + size;
    while (oldest != pushed && !__atomic_load_n(&jobs[oldest % JOBS].busy, __ATOMIC_ACQUIRE)) {
        oldest++;
    }
    for (uint32_t i = oldest; i != pushed; i++) {
        const span_job_t* j      = &jobs[i % JOBS];
        const uintptr_t   texels = (uintptr_t)j->texels;
        if (texels >= low && texels < high) {
            wait_for(j);
        }
    }
    SC_ADD(SC_REUSE, SC_NOW() - t0);
}
