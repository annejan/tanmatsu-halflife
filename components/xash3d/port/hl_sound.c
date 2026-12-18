// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sound backend of Xash3D FWGS for the Tanmatsu, after the engine's PS4
// backend (engine/platform/ps4/s_ps4.c): the engine mixes into a ring
// (snd.buffer) ahead of the play position, and tpk_audio's task copies from
// the ring to the codec and moves the play position on. The engine mixes at
// the codec's rate, so nothing is resampled here.

#include "common.h"
#include "platform.h"
#include "sound.h"
#include "voice.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hl_port.h"
#include "tpk_audio.h"

#if TPK_AUDIO_SAMPLE_RATE != HL_SOUND_RATE
#error "CONFIG_TPK_AUDIO_SAMPLE_RATE must be HL_SOUND_RATE"
#endif

// 4096 frames: 186 ms at 22050 Hz, the engine mixes s_mixahead (0.1 s) ahead.
#define RING_FRAMES 4096

static SemaphoreHandle_t lock;  // recursive: the mixer takes it twice
static volatile bool     active;
static volatile bool     running;

// How far the mixer is ahead of the codec, in frames. Below 0 the codec has
// played ring contents that the mixer has not renewed: a gap.
static int      frames_ahead;
static uint32_t gaps, gap_frames;

// tpk_audio's task
static void fill(int16_t* out, int frames) {
    xSemaphoreTakeRecursive(lock, portMAX_DELAY);
    if (!running || !active || snd.buffer == NULL) {
        memset(out, 0, (size_t)frames * 4);
        xSemaphoreGiveRecursive(lock);
        return;
    }
    const int      size = snd.samples;  // 16-bit samples, two per frame
    const int16_t* in   = (const int16_t*)snd.buffer;
    int            pos  = snd.samplepos;
    if (pos >= size) {
        pos = 0;
    }
    int left = frames * 2;
    while (left > 0) {
        int n = size - pos;
        if (n > left) {
            n = left;
        }
        memcpy(out, in + pos, (size_t)n * 2);
        out += n;
        left -= n;
        pos += n;
        if (pos >= size) {
            pos = 0;
        }
    }
    snd.samplepos = pos;
    if (frames_ahead < frames) {
        gaps       += frames_ahead >= 0;
        gap_frames += frames_ahead > 0 ? frames - frames_ahead : frames;
    }
    frames_ahead = frames_ahead < frames ? -1 : frames_ahead - frames;
    xSemaphoreGiveRecursive(lock);
}

void hl_sound_stats(uint32_t* gap_count, uint32_t* gap_ms) {
    *gap_count = gaps;
    *gap_ms    = (uint32_t)((uint64_t)gap_frames * 1000 / HL_SOUND_RATE);
}

// The second half of the mixing on core 1 (patch 0060): the engine's core
// mixes the channels of a block, this task does the room effect, the gain and
// the copy to the ring. One task, so the blocks stay in order.
#define FINISH_PRIORITY 5  // above hl-blit and hl-spans: 1 to 2 ms a block, and it must not be late
#define FINISH_STACK    3072

// 0: all of it on the engine's core, to compare the two in one run
static CVAR_DEFINE_AUTO(s_core1, "1", 0, "tanmatsu: room effect and sound output on the second core");
static TaskHandle_t      finish_task;
static QueueHandle_t     finish_work;  // the sets to finish
static SemaphoreHandle_t sets_free;    // counts them

static void finish_task_entry(void* arg) {
    (void)arg;
    for (;;) {
        int set;
        if (xQueueReceive(finish_work, &set, portMAX_DELAY) == pdTRUE) {
            S_FinishPaint(set);
            xSemaphoreGive(sets_free);
        }
    }
}

static void finish_start(void) {
    if (finish_task != NULL) {
        return;
    }
    if (finish_work == NULL) {
        finish_work = xQueueCreate(MIX_SETS, sizeof(int));
    }
    if (sets_free == NULL) {
        sets_free = xSemaphoreCreateCounting(MIX_SETS, MIX_SETS);
    }
    if (finish_work == NULL || sets_free == NULL ||
        xTaskCreatePinnedToCore(finish_task_entry, "hl-sound", FINISH_STACK, NULL, FINISH_PRIORITY, &finish_task, 1) !=
            pdPASS) {
        finish_task = NULL;
        Con_Printf(S_WARN "No memory for the sound task: all mixing on the engine's core\n");
    }
}

// Only the engine's task calls these three.
void S_FinishFreeHook(void) {
    if (finish_task != NULL) {
        xSemaphoreTake(sets_free, portMAX_DELAY);
        xSemaphoreGive(sets_free);
    }
}

void S_FinishWaitHook(void) {
    if (finish_task == NULL) {
        return;
    }
    for (int i = 0; i < MIX_SETS; i++) {
        xSemaphoreTake(sets_free, portMAX_DELAY);
    }
    for (int i = 0; i < MIX_SETS; i++) {
        xSemaphoreGive(sets_free);
    }
}

void S_FinishHook(int set) {
    if (finish_task == NULL || !s_core1.value) {
        S_FinishWaitHook();
        S_FinishPaint(set);
        return;
    }
    xSemaphoreTake(sets_free, portMAX_DELAY);
    xQueueSend(finish_work, &set, portMAX_DELAY);
}

qboolean SNDDMA_Init(void) {
    if (lock == NULL) {
        lock = xSemaphoreCreateRecursiveMutex();
        if (lock == NULL) {
            return false;
        }
    }
    snd.format.speed    = HL_SOUND_RATE;
    snd.format.channels = 2;
    snd.format.width    = 2;
    snd.samples         = RING_FRAMES * 2;
    snd.buffer          = Mem_Calloc(sndpool, snd.samples * 2);
    snd.samplepos       = 0;
    active              = true;
    running             = true;
    static bool started;
    if (!started) {
        if (tpk_audio_start(fill) != ESP_OK) {
            Con_Printf(S_ERROR "Audio: the output task did not start\n");
            running = false;
            Mem_Free(snd.buffer);
            snd.buffer = NULL;
            return false;
        }
        started = true;
    }
    static bool registered;
    if (!registered) {
        Cvar_RegisterVariable(&s_core1);
        registered = true;
    }
    finish_start();
    Con_Printf("Tanmatsu audio: %d Hz, %d frames ahead\n", HL_SOUND_RATE, RING_FRAMES);
    snd.initialized  = true;
    snd.backend_name = "Tanmatsu";
    return true;
}

void SNDDMA_BeginPainting(void) {
    if (lock) {
        xSemaphoreTakeRecursive(lock, portMAX_DELAY);
    }
}

void SNDDMA_Submit(void) {
    if (lock) {
        // soundtime is the play position at the start of this mix, and the
        // codec's task cannot move on while the mixer holds the lock.
        frames_ahead = snd.paintedtime - snd.soundtime;
        xSemaphoreGiveRecursive(lock);
    }
}

void SNDDMA_Shutdown(void) {
    Con_Printf("Shutting down audio.\n");
    S_FinishWaitHook();  // before the ring goes
    snd.initialized = false;
    if (lock) {
        xSemaphoreTakeRecursive(lock, portMAX_DELAY);
    }
    running = false;
    if (snd.buffer) {
        Mem_Free(snd.buffer);
        snd.buffer = NULL;
    }
    if (lock) {
        xSemaphoreGiveRecursive(lock);
    }
}

void SNDDMA_Activate(qboolean on) {
    active = on;
}

qboolean VoiceCapture_Init(void) {
    return false;
}

void VoiceCapture_Shutdown(void) {}

qboolean VoiceCapture_Activate(qboolean activate) {
    (void)activate;
    return false;
}

qboolean VoiceCapture_Lock(qboolean lck) {
    (void)lck;
    return false;
}
