// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// No voice chat on the badge: the engine's voice.c needs Opus, and there is
// no microphone or network game. These are its functions with nothing to do
// (engine/client/voice.h).

#include "common.h"
#include "client.h"
#include "voice.h"

CVAR_DEFINE_AUTO(voice_loopback, "0", FCVAR_PRIVILEGED, "loopback voice back to the speaker");

void CL_AddVoiceToDatagram(void) {}

void Voice_RegisterCvars(void) {
    Cvar_RegisterVariable(&voice_loopback);
}

qboolean Voice_Init(const char* pszCodecName, int quality, qboolean preinit) {
    (void)pszCodecName;
    (void)quality;
    (void)preinit;
    return false;
}

void Voice_Idle(double frametime) {
    (void)frametime;
}

qboolean Voice_IsRecording(void) {
    return false;
}

void Voice_RecordStop(void) {}

void Voice_RecordStart(void) {}

void Voice_Disconnect(void) {}

void Voice_AddIncomingData(int ent, const byte* data, uint size, uint frames) {
    (void)ent;
    (void)data;
    (void)size;
    (void)frames;
}

void Voice_StopChannel(int entnum) {
    (void)entnum;
}

void Voice_LoopbackAck(void) {}

voice_audio_info_t Voice_GetAudioInfo(void) {
    voice_audio_info_t info = {0};
    return info;
}
