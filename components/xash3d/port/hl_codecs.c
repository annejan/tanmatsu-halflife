// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sound formats the badge build leaves out for now: MP3 (Half-Life's
// music, media/*.mp3: the engine's bundled mpg123 is not built yet), Ogg
// Vorbis and Ogg Opus (not used by Half-Life). The engine's loaders
// (engine/client/soundlib/snd_mp3.c, snd_ogg_*.c) need those libraries;
// these say "not this format" instead. Half-Life's sound effects are WAV.

#include "soundlib.h"

qboolean Sound_LoadMPG(const char* name, const byte* buffer, fs_offset_t filesize) {
    (void)name;
    (void)buffer;
    (void)filesize;
    return false;
}

stream_t* Stream_OpenMPG(const char* filename) {
    (void)filename;
    return NULL;
}

int Stream_ReadMPG(stream_t* stream, int bytes, void* buffer) {
    (void)stream;
    (void)bytes;
    (void)buffer;
    return 0;
}

int Stream_SetPosMPG(stream_t* stream, int newpos) {
    (void)stream;
    (void)newpos;
    return 0;
}

int Stream_GetPosMPG(stream_t* stream) {
    (void)stream;
    return 0;
}

void Stream_FreeMPG(stream_t* stream) {
    (void)stream;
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
