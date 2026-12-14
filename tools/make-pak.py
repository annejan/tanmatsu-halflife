#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pack a Half-Life game folder for the SD card of the Tanmatsu.

    tools/make-pak.py <game folder> <output folder>

For example:

    tools/make-pak.py ~/.local/share/Steam/steamapps/common/Half-Life/valve /run/media/$USER/<card>/halflife/valve

The game's files go into <output folder>/pak0.pak, one file on the card
instead of thousands (each open costs time on FAT). The WAD files and
liblist.gam stay loose: Xash3D mounts WAD files and reads the game info
from the folder itself. Left out: the PC game code (dlls, cl_dlls),
saves, your Steam settings (config.cfg), multiplayer overviews, and files
for Steam or OpenGL only.
"""
import os
import struct
import sys

# folders and files that the badge does not use (compared in lower case)
SKIP_DIRS = {'dlls', 'cl_dlls', 'save', 'overviews', 'hw', 'gldrv', 'ctf manual'}
SKIP_FILES = {'config.cfg', 'steam_appid.txt', 'steam_autocloud.vdf'}
SKIP_EXT = {'.so', '.dll', '.dylib', '.vdf', '.icns', '.ico', '.exe'}
LOOSE_EXT = {'.wad'}
LOOSE_FILES = {'liblist.gam', 'gameinfo.txt'}
NAME_MAX = 55  # dpackfile_t.name is 56 bytes with its terminating zero


def collect(root):
    packed, loose = [], []
    for dirpath, dirnames, filenames in os.walk(root, followlinks=True):
        rel_dir = os.path.relpath(dirpath, root)
        dirnames[:] = sorted(d for d in dirnames
                             if not (rel_dir == '.' and d.lower() in SKIP_DIRS))
        for name in sorted(filenames):
            rel = os.path.normpath(os.path.join(rel_dir, name)).replace(os.sep, '/')
            low = name.lower()
            ext = os.path.splitext(low)[1]
            if low in SKIP_FILES or ext in SKIP_EXT:
                continue
            if rel_dir == '.' and (ext in LOOSE_EXT or low in LOOSE_FILES):
                loose.append(rel)
            else:
                packed.append(rel)
    return packed, loose


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, dst = sys.argv[1], sys.argv[2]
    packed, loose = collect(src)

    too_long = [p for p in packed if len(p.encode()) > NAME_MAX]
    if too_long:
        sys.exit('names too long for a PAK: ' + ', '.join(too_long))

    os.makedirs(dst, exist_ok=True)
    pak_path = os.path.join(dst, 'pak0.pak')
    tmp_path = pak_path + '.part'
    entries = []
    with open(tmp_path, 'wb') as out:
        out.write(b'PACK' + struct.pack('<ii', 0, 0))
        for rel in packed:
            with open(os.path.join(src, rel), 'rb') as f:
                data = f.read()
            entries.append((rel, out.tell(), len(data)))
            out.write(data)
        dirofs = out.tell()
        for rel, pos, size in entries:
            out.write(struct.pack('<56sii', rel.encode(), pos, size))
        out.seek(0)
        out.write(b'PACK' + struct.pack('<ii', dirofs, len(entries) * 64))
    os.replace(tmp_path, pak_path)

    for rel in loose:
        with open(os.path.join(src, rel), 'rb') as f, open(os.path.join(dst, rel), 'wb') as out:
            out.write(f.read())

    size = os.path.getsize(pak_path)
    print(f'{pak_path}: {len(entries)} files, {size / 1048576:.1f} MiB; loose: {", ".join(loose)}')


if __name__ == '__main__':
    main()
