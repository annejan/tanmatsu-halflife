// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// PC check of patch 0059: random writes into a zeroed buffer and into a
// buffer of 0xFF bytes, then the last byte's spare bits cleared as
// Netchan_TransmitBits does with XASH_NETCHAN_TAIL_CLEAR: every packet bit
// must be the same. Build against the PC tree (scout/xash3d-fwgs/build-h32b),
// with the flags of net_buffer.c from its compile_commands.json:
//
//   gcc -O1 $FLAGS -c ../engine/common/net_buffer.c -o nb.o
//   gcc -O1 $FLAGS packettest.c nb.o -lm -o packettest
//   ./packettest [write type 0-8, -1 all] [1: compare the packet's bits only]
//
// "with upstream bits after the end" counts packets whose zeroed buffer got
// bits after the last one anyway (a value wider than its field).

#include "common.h"
#include "net_buffer.h"
#include <stdlib.h>
static uint32_t rng = 12345; static int only = -1;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 3; }
static void script(sizebuf_t *sb, uint32_t seed, int ops) {
    uint32_t keep = rng; rng = seed;
    byte data[300]; char str[64];
    for (int i = 0; i < ops; i++) {
        switch (only >= 0 ? (rnd(), only) : (int)(rnd() % 9)) {
        case 0: MSG_WriteOneBit(sb, rnd() & 1); break;
        case 1: { int n = rnd() % 32 + 1; MSG_WriteUBitLong(sb, rnd() & (n == 32 ? ~0u : (1u << n) - 1), n); } break;
        case 2: { int n = rnd() % 31 + 2; MSG_WriteSBitLong(sb, (int)(rnd() % (1u << (n - 1))) * ((rnd() & 1) ? -1 : 1), n); } break;
        case 3: MSG_WriteByte(sb, rnd()); break;
        case 4: MSG_WriteShort(sb, rnd()); break;
        case 5: MSG_WriteLong(sb, rnd()); break;
        case 6: { int n = rnd() % 2400; for (int k = 0; k < 300; k++) data[k] = rnd(); MSG_WriteBits(sb, data + rnd() % 4, n); } break;
        case 7: { int n = rnd() % 60; for (int k = 0; k < n; k++) str[k] = 'a' + rnd() % 26; str[n] = 0; MSG_WriteString(sb, str); } break;
        case 8: MSG_WriteCoord(sb, (float)(int)(rnd() % 8000) - 4000.0f); break;
        }
    }
    rng = keep;
}
int main(int argc, char **argv) { if (argc > 1) only = atoi(argv[1]);
    static byte a[0x8000 + 64] __attribute__((aligned(16))), b[0x8000 + 64] __attribute__((aligned(16)));
    long bad = 0, bytes = 0, mixed = 0; int cmpmode = argc > 2 ? atoi(argv[2]) : 0;
    for (int t = 0; t < 200000; t++) {
        uint32_t seed = rnd(); int ops = rnd() % 40; int off = rnd() % 64;
        sizebuf_t sa, sb;
        memset(a, 0, sizeof(a)); memset(b, 0xFF, sizeof(b));
        MSG_Init(&sa, "a", a, 0x8000); MSG_Init(&sb, "b", b, 0x8000);
        if (off) { MSG_WriteUBitLong(&sa, 0, off % 32 + 1); MSG_WriteUBitLong(&sb, 0, off % 32 + 1); }
        script(&sa, seed, ops); script(&sb, seed, ops);
        int bits = MSG_GetNumBitsWritten(&sb);
        if (bits & 7) b[bits >> 3] &= (byte)((1u << (bits & 7)) - 1);
        int n = MSG_GetNumBytesWritten(&sa);
        if (bits & 7) mixed += (a[bits >> 3] & ~((1u << (bits & 7)) - 1) & 0xFF) != 0;
        if (cmpmode == 1 && (bits & 7)) a[bits >> 3] &= (byte)((1u << (bits & 7)) - 1);
        if (bits != MSG_GetNumBitsWritten(&sa) || memcmp(a, b, n)) bad++;
        bytes += n;
    }
    printf("T59 %ld packets wrong, %ld bytes compared, %ld with upstream bits after the end\n", bad, bytes, mixed);
    return bad != 0;
}

// Engine functions that net_buffer.c calls
#include <stdarg.h>
#include <stdarg.h>
host_parm_t host;
convar_t net_send_debug, net_recv_debug;
void Con_Printf(const char *f, ...) { (void)f; }
void Host_Error(const char *f, ...) { printf("Host_Error %s\n", f); exit(2); }
const char *CL_MsgInfo(int cmd) { (void)cmd; return ""; }
int Q_vsnprintf(char *b, size_t n, const char *f, va_list a) { return vsnprintf(b, n, f, a); }
