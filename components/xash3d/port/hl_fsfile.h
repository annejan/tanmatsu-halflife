// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdbool.h>
#include <sys/types.h>

struct file_s;

typedef struct {
    const char* package;  // the PAK whose handle the file shares, NULL: a handle of its own
    off_t       base;     // where the file starts in the package
    off_t       length;
} hl_file_place_t;

// False for a compressed file.
bool hl_file_place(const struct file_s* file, hl_file_place_t* place);
