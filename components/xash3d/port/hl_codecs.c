// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The compressed sound formats of the engine's soundlib, for the badge.
// MP3 (Half-Life's music, media/*.mp3) is decoded by dr_mp3 (public domain
// or MIT-0, third_party/dr_mp3.h) instead of the engine's mpg123: one header,
// no configure step. The functions keep the engine's contract
// (engine/client/soundlib/snd_mp3.c): 16-bit PCM, positions in sample
// frames. Ogg Vorbis and Ogg Opus are not used by Half-Life: these say "not
// this format". Half-Life's sound effects are WAV.
//
// A music stream is decoded ahead by a task on core 1 into a ring of PCM: it
// was about 4% of the engine's core (build 63 profile). The engine decodes
// itself when the ring is empty, so a late task costs time, not music. The
// files of a PAK share one handle, and each read seeks on it first
// (filesystem/io.c), so the stream reads through a handle of its own.

#include <fcntl.h>
#include <unistd.h>

#include "soundlib.h"

#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hl_fsfile.h"
#include "hl_port.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#define DRMP3_API static
#include "third_party/dr_mp3.h"

static void* mp3_malloc(size_t size, void* user) {
    (void)user;
    return Mem_Malloc(host.soundpool, size);
}

static void* mp3_realloc(void* ptr, size_t size, void* user) {
    (void)user;
    return ptr ? Mem_Realloc(host.soundpool, ptr, size) : Mem_Malloc(host.soundpool, size);
}

static void mp3_free(void* ptr, void* user) {
    (void)user;
    if (ptr) {
        Mem_Free(ptr);
    }
}

static const drmp3_allocation_callbacks mp3_alloc = {NULL, mp3_malloc, mp3_realloc, mp3_free};

qboolean Sound_LoadMPG(const char* name, const byte* buffer, fs_offset_t filesize) {
    drmp3_config config;
    drmp3_uint64 frames;
    drmp3_int16* pcm = drmp3_open_memory_and_read_pcm_frames_s16(buffer, (size_t)filesize, &config, &frames, &mp3_alloc);
    if (pcm == NULL || frames == 0 || config.channels == 0) {
        Con_DPrintf(S_ERROR "%s: %s is not an MP3 file dr_mp3 can read\n", __func__, name);
        mp3_free(pcm, NULL);
        return false;
    }
    sound.channels = config.channels;
    sound.rate     = config.sampleRate;
    sound.width    = 2;
    sound.samples  = (uint)frames;
    sound.size     = (size_t)frames * config.channels * 2;
    sound.type     = WF_PCMDATA;
    sound.wav      = (byte*)pcm;  // from host.soundpool, as the engine's own loader does
    return true;
}

#define RING_FRAMES     8192  // a power of two: 186 ms at 44100 Hz
#define STEP_FRAMES     1152  // one MP3 frame
#define MUSIC_PRIORITY  2     // below hl-spans (3), hl-blit (4) and the sound
#define MUSIC_STACK     (32 * 1024)  // the decoder's work area is about 16 KB

typedef struct {
    drmp3    dec;
    file_t*  file;      // the engine's handle
    int      fd;        // our own for a file in a PAK, -1: read through `file`
    off_t    base;      // where the file starts in fd
    off_t    length;
    off_t    offset;    // the next byte to read, from base
    int16_t* ring;      // NULL: no decoding ahead
    uint32_t written;   // frames put into the ring, by the holder of the lock
    uint32_t taken;     // frames taken out, by the engine
    bool     ended;     // no more frames after `written`
    uint64_t position;  // frames given to the engine
} music_t;

static SemaphoreHandle_t lock;    // the decoder and `ahead`
static TaskHandle_t      task;
static music_t*          ahead;   // the stream the task decodes
static int16_t*          ring;    // made once, stereo
static uint32_t          by_task, by_engine;

static size_t mp3_read(void* user, void* out, size_t bytes) {
    music_t* m = user;
    if (m->fd < 0) {
        return (size_t)FS_Read(m->file, out, bytes);
    }
    if ((off_t)bytes > m->length - m->offset) {
        bytes = (size_t)(m->length - m->offset);
    }
    if (bytes == 0 || lseek(m->fd, m->base + m->offset, SEEK_SET) < 0) {
        return 0;
    }
    const ssize_t got = read(m->fd, out, bytes);
    if (got <= 0) {
        return 0;
    }
    m->offset += got;
    return (size_t)got;
}

static drmp3_bool32 mp3_seek(void* user, int offset, drmp3_seek_origin origin) {
    music_t* m = user;
    if (m->fd < 0) {
        return FS_Seek(m->file, offset, origin == drmp3_seek_origin_current ? SEEK_CUR : SEEK_SET) == 0;
    }
    const off_t to = (origin == drmp3_seek_origin_current ? m->offset : 0) + offset;
    if (to < 0 || to > m->length) {
        return false;
    }
    m->offset = to;
    return true;
}

// The engine's memory pools are for its own task only. The decoder takes its
// 64 KB input buffer when the stream opens; it asks for more only for 64 KB
// without one MP3 frame, and NULL then ends the stream.
static void* music_realloc(void* ptr, size_t size, void* user) {
    return task != NULL && xTaskGetCurrentTaskHandle() == task ? NULL : mp3_realloc(ptr, size, user);
}

static const drmp3_allocation_callbacks music_alloc = {NULL, mp3_malloc, music_realloc, mp3_free};

// One step of decoding into the ring, under the lock. False when the ring is
// full or the stream has ended.
static bool decode_step(music_t* m, uint32_t* count) {
    const uint32_t taken = __atomic_load_n(&m->taken, __ATOMIC_ACQUIRE);
    const uint32_t at    = m->written % RING_FRAMES;
    uint32_t       want  = STEP_FRAMES;
    if (m->ended || RING_FRAMES - (m->written - taken) < STEP_FRAMES) {
        return false;
    }
    if (want > RING_FRAMES - at) {
        want = RING_FRAMES - at;
    }
    const uint32_t got = (uint32_t)drmp3_read_pcm_frames_s16(&m->dec, want, m->ring + at * m->dec.channels);
    if (got < want) {
        m->ended = true;
    }
    *count += got;
    __atomic_store_n(&m->written, m->written + got, __ATOMIC_RELEASE);
    return true;
}

static void music_task(void* arg) {
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        bool more;
        do {
            xSemaphoreTake(lock, portMAX_DELAY);
            more = ahead != NULL && decode_step(ahead, &by_task);
            xSemaphoreGive(lock);
        } while (more);
    }
}

// The task, its lock and the ring: made once, at the first stream.
static bool music_ready(void) {
    static bool tried;
    if (!tried) {
        tried = true;
        lock  = xSemaphoreCreateMutex();
        ring  = heap_caps_malloc(RING_FRAMES * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM);
        if (lock == NULL || ring == NULL ||
            xTaskCreatePinnedToCoreWithCaps(music_task, "hl-music", MUSIC_STACK, NULL, MUSIC_PRIORITY, &task, 1,
                                            MALLOC_CAP_SPIRAM) != pdPASS) {
            task = NULL;
            Con_Printf(S_WARN "No memory for the music task: music on the engine's core\n");
        }
    }
    return task != NULL;
}

void hl_music_stats(uint32_t* task_frames, uint32_t* engine_frames) {
    *task_frames   = by_task;
    *engine_frames = by_engine;
}

// Before the restart: no new read from the card.
void hl_music_stop(uint32_t timeout_ms) {
    if (task != NULL && xTaskGetCurrentTaskHandle() != task) {
        xSemaphoreTake(lock, pdMS_TO_TICKS(timeout_ms));  // kept
    }
}

stream_t* Stream_OpenMPG(const char* filename) {
    file_t* file = FS_Open(filename, "rb", false);
    if (file == NULL) {
        return NULL;
    }
    music_t* m = Mem_Calloc(host.soundpool, sizeof(*m));
    m->file    = file;
    m->fd      = -1;
    hl_file_place_t place;
    // can the task read this file while the engine reads others?
    bool alone = music_ready() && ahead == NULL && hl_file_place(file, &place);
    if (alone && place.package != NULL) {
        m->fd     = open(place.package, O_RDONLY);
        m->base   = place.base;
        m->length = place.length;
        alone     = m->fd >= 0;
    }
    if (!drmp3_init(&m->dec, mp3_read, mp3_seek, m, &music_alloc)) {
        Con_DPrintf(S_ERROR "%s: %s is not an MP3 file dr_mp3 can read\n", __func__, filename);
        if (m->fd >= 0) {
            close(m->fd);
        }
        Mem_Free(m);
        FS_Close(file);
        return NULL;
    }
    stream_t* stream = Mem_Calloc(host.soundpool, sizeof(stream_t));
    stream->file     = file;
    stream->channels = m->dec.channels;
    stream->rate     = m->dec.sampleRate;
    stream->width    = 2;
    stream->ptr      = m;
    stream->type     = WF_MPGDATA;
    if (alone) {
        m->ring = ring;
        xSemaphoreTake(lock, portMAX_DELAY);
        ahead = m;
        xSemaphoreGive(lock);
        xTaskNotifyGive(task);
    }
    return stream;
}

// Bytes of 16-bit PCM, 0 at the end of the stream.
int Stream_ReadMPG(stream_t* stream, int bytes, void* buffer) {
    music_t*       m        = stream->ptr;
    const uint32_t channels = m->dec.channels;
    const uint32_t frame    = 2 * channels;
    const uint32_t want     = (uint32_t)bytes / frame;
    if (m->ring == NULL) {
        return (int)(drmp3_read_pcm_frames_s16(&m->dec, want, buffer) * frame);
    }
    int16_t* out  = buffer;
    uint32_t done = 0;
    while (done < want) {
        uint32_t have = __atomic_load_n(&m->written, __ATOMIC_ACQUIRE) - m->taken;
        if (have == 0) {
            xSemaphoreTake(lock, portMAX_DELAY);
            if (m->written == m->taken) {
                decode_step(m, &by_engine);
            }
            have = m->written - m->taken;
            xSemaphoreGive(lock);
            if (have == 0) {
                break;  // the end
            }
        }
        const uint32_t at = m->taken % RING_FRAMES;
        uint32_t       n  = want - done;
        if (n > have) {
            n = have;
        }
        if (n > RING_FRAMES - at) {
            n = RING_FRAMES - at;
        }
        memcpy(out + done * channels, m->ring + at * channels, n * frame);
        __atomic_store_n(&m->taken, m->taken + n, __ATOMIC_RELEASE);
        done += n;
    }
    m->position += done;
    xTaskNotifyGive(task);
    return (int)(done * frame);
}

int Stream_SetPosMPG(stream_t* stream, int newpos) {
    music_t* m = stream->ptr;
    if (m->ring == NULL) {
        return drmp3_seek_to_pcm_frame(&m->dec, (drmp3_uint64)newpos) ? true : false;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = drmp3_seek_to_pcm_frame(&m->dec, (drmp3_uint64)newpos);
    m->written    = 0;
    m->taken      = 0;
    m->ended      = false;
    m->position   = m->dec.currentPCMFrame;
    xSemaphoreGive(lock);
    xTaskNotifyGive(task);
    return ok;
}

int Stream_GetPosMPG(stream_t* stream) {
    const music_t* m = stream->ptr;
    return (int)(m->ring != NULL ? m->position : m->dec.currentPCMFrame);
}

void Stream_FreeMPG(stream_t* stream) {
    music_t* m = stream->ptr;
    if (m != NULL) {
        if (m->ring != NULL) {
            xSemaphoreTake(lock, portMAX_DELAY);
            ahead = NULL;
            xSemaphoreGive(lock);
        }
        drmp3_uninit(&m->dec);
        if (m->fd >= 0) {
            close(m->fd);
        }
        Mem_Free(m);
        stream->ptr = NULL;
    }
    if (stream->file) {
        FS_Close(stream->file);
        stream->file = NULL;
    }
    Mem_Free(stream);
}


qboolean Sound_LoadOggVorbis(const char* name, const byte* buffer, fs_offset_t filesize) {
    (void)name;
    (void)buffer;
    (void)filesize;
    return false;
}

stream_t* Stream_OpenOggVorbis(const char* filename) {
    (void)filename;
    return NULL;
}

int Stream_ReadOggVorbis(stream_t* stream, int bytes, void* buffer) {
    (void)stream;
    (void)bytes;
    (void)buffer;
    return 0;
}

int Stream_SetPosOggVorbis(stream_t* stream, int newpos) {
    (void)stream;
    (void)newpos;
    return 0;
}

int Stream_GetPosOggVorbis(stream_t* stream) {
    (void)stream;
    return 0;
}

void Stream_FreeOggVorbis(stream_t* stream) {
    (void)stream;
}

qboolean Sound_LoadOggOpus(const char* name, const byte* buffer, fs_offset_t filesize) {
    (void)name;
    (void)buffer;
    (void)filesize;
    return false;
}

stream_t* Stream_OpenOggOpus(const char* filename) {
    (void)filename;
    return NULL;
}

int Stream_ReadOggOpus(stream_t* stream, int bytes, void* buffer) {
    (void)stream;
    (void)bytes;
    (void)buffer;
    return 0;
}

int Stream_SetPosOggOpus(stream_t* stream, int newpos) {
    (void)stream;
    (void)newpos;
    return 0;
}

int Stream_GetPosOggOpus(stream_t* stream) {
    (void)stream;
    return 0;
}

void Stream_FreeOggOpus(stream_t* stream) {
    (void)stream;
}
