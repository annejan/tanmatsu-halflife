// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Where the engine's file system keeps an open file. Its own source file: the
// headers of the file system and of the engine do not go together.

#include "filesystem_internal.h"
#include "hl_fsfile.h"

bool hl_file_place(const struct file_s* file, hl_file_place_t* place) {
    if (FBitSet(file->flags, FILE_DEFLATED)) {
        return false;
    }
    place->package = FBitSet(file->flags, FILE_SHARED_HANDLE) ? file->searchpath->filename : NULL;
    place->base    = file->offset;
    place->length  = file->real_length;
    return true;
}
