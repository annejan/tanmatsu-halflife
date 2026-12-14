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

#include "soundlib.h"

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

static size_t mp3_read(void* user, void* out, size_t bytes) {
    return (size_t)FS_Read((file_t*)user, out, bytes);
}

static drmp3_bool32 mp3_seek(void* user, int offset, drmp3_seek_origin origin) {
    return FS_Seek((file_t*)user, offset, origin == drmp3_seek_origin_current ? SEEK_CUR : SEEK_SET) == 0;
}

stream_t* Stream_OpenMPG(const char* filename) {
    file_t* file = FS_Open(filename, "rb", false);
    if (file == NULL) {
        return NULL;
    }
    drmp3* mp3 = Mem_Calloc(host.soundpool, sizeof(*mp3));
    if (!drmp3_init(mp3, mp3_read, mp3_seek, file, &mp3_alloc)) {
        Con_DPrintf(S_ERROR "%s: %s is not an MP3 file dr_mp3 can read\n", __func__, filename);
        Mem_Free(mp3);
        FS_Close(file);
        return NULL;
    }
    stream_t* stream = Mem_Calloc(host.soundpool, sizeof(stream_t));
    stream->file     = file;
    stream->channels = mp3->channels;
    stream->rate     = mp3->sampleRate;
    stream->width    = 2;
    stream->ptr      = mp3;
    stream->type     = WF_MPGDATA;
    return stream;
}

// Bytes of 16-bit PCM, 0 at the end of the stream.
int Stream_ReadMPG(stream_t* stream, int bytes, void* buffer) {
    drmp3*         mp3   = stream->ptr;
    const int      frame = 2 * (int)mp3->channels;
    const uint64_t got   = drmp3_read_pcm_frames_s16(mp3, (drmp3_uint64)(bytes / frame), buffer);
    return (int)got * frame;
}

int Stream_SetPosMPG(stream_t* stream, int newpos) {
    return drmp3_seek_to_pcm_frame(stream->ptr, (drmp3_uint64)newpos) ? true : false;
}

int Stream_GetPosMPG(stream_t* stream) {
    return (int)((drmp3*)stream->ptr)->currentPCMFrame;
}

void Stream_FreeMPG(stream_t* stream) {
    if (stream->ptr) {
        drmp3_uninit(stream->ptr);
        Mem_Free(stream->ptr);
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
