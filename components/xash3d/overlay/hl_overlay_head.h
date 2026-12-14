// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: CC0-1.0
//
// The head of a game overlay: the first bytes of a <game>.ovl file, and of
// the overlay area once it is loaded (port/hl_overlay.c). An overlay is
// the game code of one game (hlsdk-portable's server and client), linked
// to run at the address of the app's overlay area (overlay.ld), so loading
// it is a copy and nothing else: no relocation, no symbol table.
//
// This file and hl_overlay_head.c go into the overlay with Valve's game
// code: CC0, so that the overlay stays under the Half-Life 1 SDK licence
// alone.

#pragma once

#include <stdint.h>

#define HL_OVERLAY_MAGIC        0x4c564f48u  // "HOVL"
#define HL_OVERLAY_HEAD_VERSION 1u
// The placeholder that link_overlay.py replaces with the app's ELF SHA-256.
#define HL_OVERLAY_SHA_PLACEHOLDER "hl-overlay-sha-placeholder-0123456789abcdef0123456789abcdef01234"

typedef void (*hl_overlay_func_t)(void);

typedef struct {
    uint32_t magic;
    uint32_t head_version;
    // The SHA-256 of the app's ELF file that the overlay was linked against,
    // in hex. The overlay calls the app's functions at fixed addresses: with
    // any other app it crashes.
    char     app_elf_sha256[65];
    char     name[15];
    uint32_t link_address;  // where the image must be: the overlay area
    uint32_t file_end;      // link_address + the size of the file
    uint32_t end;           // file_end + .bss
    const hl_overlay_func_t* ctors;
    const hl_overlay_func_t* ctors_end;
    // The tables the engine looks the libraries' functions up in
    // (lib_<name>_exports, components/xash3d/CMakeLists.txt).
    const void* server_exports;
    const void* client_exports;
} hl_overlay_head_t;
