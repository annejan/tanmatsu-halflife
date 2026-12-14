// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: CC0-1.0
//
// The head of every game overlay (hl_overlay_head.h). overlay.ld puts it
// first. The name is set by link_overlay.py, together with the app's
// SHA-256.

#include "hl_overlay_head.h"

extern char __overlay_area[];
extern char __overlay_file_end[];
extern char __overlay_end[];
extern const hl_overlay_func_t __overlay_ctors[];
extern const hl_overlay_func_t __overlay_ctors_end[];
extern const char lib_server_exports[];
extern const char lib_client_exports[];

__attribute__((section(".hl_overlay_head"), used)) const hl_overlay_head_t hl_overlay_head = {
    .magic          = HL_OVERLAY_MAGIC,
    .head_version   = HL_OVERLAY_HEAD_VERSION,
    .app_elf_sha256 = HL_OVERLAY_SHA_PLACEHOLDER,
    .name           = "",
    .link_address   = (uint32_t)__overlay_area,
    .file_end       = (uint32_t)__overlay_file_end,
    .end            = (uint32_t)__overlay_end,
    .ctors          = __overlay_ctors,
    .ctors_end      = __overlay_ctors_end,
    .server_exports = lib_server_exports,
    .client_exports = lib_client_exports,
};

// The game code's build information (hlsdk-portable's game_shared), which
// waf writes on a PC.
const char* g_VCSInfo_Commit = HLSDK_COMMIT;
const char* g_VCSInfo_Branch = HLSDK_BRANCH;
