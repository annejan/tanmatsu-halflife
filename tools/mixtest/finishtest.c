// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// PC check of patch 0060 (finishtest.sh builds and runs it): the engine's
// s_mix.c and s_dsp.c play random sounds, with room changes, menus, pauses
// and stops, into a ring that a pretended codec reads. Built twice, from the
// upstream files and from the patched ones with S_FinishPaint on a thread:
// both must print the same checksum of what the codec read.
#include "common.h"
#include "client.h"
#include "sound.h"
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>

static uint32_t seed = 1;
static uint32_t rnd(uint32_t n) {
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return seed % n;
}

// --- what the two files need from the engine ---
static channel_t channels[24];
snd_globals_t snd = {.channels = channels};
client_t cl; client_static_t cls; clgame_static_t clgame; host_parm_t host;
convar_t s_lerping, sys_timescale;
static sfx_t     sounds[16];
static cl_entity_t ents[8];
static float     volume = 1.0f;
void             test_set_room(float room);  // added to s_dsp.c by finishtest.sh
wavdata_t *S_LoadSound(sfx_t *s) { return s->cache; }
void S_FreeChannel(channel_t *c) { memset(c, 0, sizeof(*c)); }
float S_GetMasterVolume(void) { return volume; }
int S_RetrieveAudioSamples(const wavdata_t *w, const void **out, int start, int n, qboolean loop) {
    if (loop && w->samples) start %= w->samples;
    if (start >= w->samples) return 0;
    *out = (const byte *)w->buffer + start * w->width * w->channels;
    return n < (int)w->samples - start ? n : (int)w->samples - start;
}
qboolean CL_IsInGame(void) { return true; }
void SND_MoveMouth8(mouth_t *m, int p, const wavdata_t *w, int n, qboolean l) {}
void SND_MoveMouth16(mouth_t *m, int p, const wavdata_t *w, int n, qboolean l) {}
void SND_MoveMouthRaw(mouth_t *m, const portable_samplepair_t *b, int n) {}
float VOX_ModifyPitch(channel_t *c, float p) { return p; }
void VOX_FreeWord(channel_t *c) {}
void VOX_LoadWord(channel_t *c) {}
void SNDDMA_BeginPainting(void) {}
void SNDDMA_Submit(void) {}
void Con_Printf(const char *f, ...) {}
void Cvar_RegisterVariable(convar_t *v) { v->value = atof(v->string); SetBits(v->flags, FCVAR_CHANGED); }
void Cvar_DirectSetValue(convar_t *v, float x) { if (v->value != x) { v->value = x; SetBits(v->flags, FCVAR_CHANGED); } }
void Cvar_DirectSet(convar_t *v, const char *s) { Cvar_DirectSetValue(v, atof(s)); }
int   cmd_argc = 1;
char *cmd_argv[MAX_CMD_TOKENS];
int   Cmd_AddCommandEx(const char *n, xcommand_t f, const char *d, int flags, const char *from) { return 1; }
int   CL_GetMaxClients(void) { return 1; }
int   SV_GetMaxClients(void) { return 1; }
qboolean SV_Active(void) { return true; }
float Q_atof(const char *s) { return strtof(s, NULL); }
void Cmd_RemoveCommand(const char *n) {}
double Platform_DoubleTime(void) { return 0; }
poolhandle_t sndpool;
void *_Mem_Alloc(poolhandle_t p, size_t n, qboolean clear, const char *f, int l) { return calloc(1, n); }
void _Mem_Free(void *p, const char *f, int l) { free(p); }
int GAME_EXPORT COM_RandomLong(int lo, int hi) {
    static uint32_t r = 77;
    r = r * 1664525u + 1013904223u;
    return lo + (int)((r >> 8) % (uint32_t)(hi - lo + 1));
}

// --- the second thread ---
#if XASH_SOUND_FINISH_HOOK
static sem_t work, sets_free;
static int queue[MIX_SETS];
static void *worker(void *arg) {
    for (unsigned i = 0;; i++) {
        sem_wait(&work);
        const int set = queue[i % MIX_SETS];
        if (set < 0) return NULL;
        S_FinishPaint(set);
        sem_post(&sets_free);
    }
}
static unsigned pushed;
void S_FinishFreeHook(void) { sem_wait(&sets_free); sem_post(&sets_free); }
void S_FinishWaitHook(void) {
    for (int i = 0; i < MIX_SETS; i++) sem_wait(&sets_free);
    for (int i = 0; i < MIX_SETS; i++) sem_post(&sets_free);
}
void S_FinishHook(int set) {
    sem_wait(&sets_free);
    queue[pushed++ % MIX_SETS] = set;
    sem_post(&work);
}
#define WAIT() S_FinishWaitHook()
#else
#define WAIT() ((void)0)
#endif

int main(int argc, char **argv) {
    const int steps = argc > 1 ? atoi(argv[1]) : 20000;
    clgame.entities = ents; clgame.maxEntities = 8; cl.maxclients = 1;
    snd.format.speed = 22050; snd.format.channels = 2; snd.format.width = 2;
    snd.samples = 8192; snd.buffer = calloc(snd.samples, 2); snd.initialized = true;
    snd.total_channels = snd.max_channels = 24;
    s_lerping.value = 1; sys_timescale.value = 1;
    for (int i = 0; i < 16; i++) {
        const int n = 500 + rnd(30000), wide = 1 + (i & 1);
        wavdata_t *w = calloc(1, sizeof(*w) + (n + 8) * wide);
        w->width = wide; w->channels = 1; w->rate = i % 3 ? 11025 : 22050; w->samples = n;
        for (int k = 0; k < (n + 8) * wide; k++) w->buffer[k] = rnd(256);
        if (i % 4 == 0) w->flags = SOUND_LOOPED;
        sounds[i].cache = w;
    }
#if XASH_SOUND_FINISH_HOOK
    pthread_t t;
    sem_init(&work, 0, 0); sem_init(&sets_free, 0, MIX_SETS);
    pthread_create(&t, NULL, worker, NULL);
#endif
    SX_Init();
    uint64_t sum = 14695981039346656037ull;
    int play = 0, rooms = 0, stops = 0, loud = 0;
    for (int s = 0; s < steps; s++) {
        if (rnd(4) == 0) {
            channel_t *c = &snd.channels[rnd(24)];
            memset(c, 0, sizeof(*c));
            c->sfx = &sounds[rnd(16)]; c->leftvol = rnd(256); c->rightvol = rnd(256);
            c->basePitch = 60 + rnd(90); c->entnum = rnd(8); c->entchannel = rnd(6);
            if (rnd(2)) SetBits(c->flags, FL_CHAN_USE_LOOP);
        }
        if (rnd(60) == 0) { test_set_room(rnd(29)); rooms++; }
        if (rnd(200) == 0) cls.key_dest = rnd(2) ? key_menu : key_game;
        if (rnd(50) == 0) cls.key_dest = key_game;
        if (rnd(30) == 0) volume = rnd(101) / 100.0f;
        if (rnd(150) == 0) cl.local.waterlevel = rnd(4);
        if (rnd(400) == 0) {  // S_StopAllSounds, S_ClearBuffer
            for (int i = 0; i < 24; i++) S_FreeChannel(&snd.channels[i]);
            SX_ClearState();
            WAIT();
            memset(snd.buffer, 0, snd.samples * 2);
            S_ClearBuffers(PAINTBUFFER_SIZE);
            stops++;
        }
        int end = play + 4096;
        end -= (end - snd.paintedtime) & 3;
        S_PaintChannels(end);
        // At most two blocks (2048 frames) are unfinished: what the codec
        // reads now was painted before them.
        const int n = 1 + rnd(1400);
        for (int i = 0; i < n; i++, play++) {
            const uint32_t v = ((uint32_t *)snd.buffer)[play & 4095];
            sum = (sum ^ v) * 1099511628211ull;
            loud += v != 0;
        }
    }
    WAIT();
    SX_Free();
#if XASH_SOUND_FINISH_HOOK
    queue[pushed++ % MIX_SETS] = -1; sem_post(&work); pthread_join(t, NULL);
#endif
    printf("%016llx: %d frames, %d not silent, %d rooms, %d stops\n", (unsigned long long)sum, play, loud, rooms, stops);
    return 0;
}
