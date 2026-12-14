#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Links one game overlay against the app (see overlay.ld).

    link_overlay.py --name valve --app application.elf --head hl_overlay_head.o
        --lds overlay.ld --out valve.ovl --cc riscv32-esp-elf-gcc --nm ...
        --objcopy ... server.o client.o

The overlay is linked to run at the app's overlay area, with the app's
symbols (--just-symbols), and every --wrap that the app was linked with.
The result is a raw image whose head carries the game's name and the
SHA-256 of the app's ELF file: the app refuses an overlay of another build.
After tanmatsu-scummvm's link_plugin.py.
"""
import argparse
import hashlib
import re
import struct
import subprocess
import sys

PLACEHOLDER = b"hl-overlay-sha-placeholder-0123456789abcdef0123456789abcdef01234"
AREA = "hl_overlay_area"


def app_symbols(nm, app):
    out = subprocess.run([nm, "-S", "--defined-only", app], check=True, capture_output=True, text=True).stdout
    symbols = {}
    for line in out.splitlines():
        f = line.split()
        if len(f) == 4:
            symbols[f[3]] = (int(f[0], 16), int(f[1], 16))
        elif len(f) == 3:
            symbols[f[2]] = (int(f[0], 16), 0)
    return symbols


# The functions a save file can name (think, touch, use and blocked
# callbacks, and m_pfnCallWhenMoveDone): member functions with one of these
# signatures. A save keeps "hl:<FNV-1a of the mangled name>", which stays
# the same when the code moves (port/hl_overlay.c; patch 0029).
CALLBACK = re.compile(r"^_ZN\d.*E(v|P11CBaseEntity|P11CBaseEntityS[01]_8USE_TYPEf)$")
SECTION = re.compile(r"^ \.text\.(\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)$", re.M)
TABLE_MAGIC = 0x544E4648  # "HFNT"


def fnv1a(name):
    h = 0x811C9DC5
    for b in name.encode():
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def function_table(map_path, area, size):
    """The server's callback functions from the link map: [(address, hash)],
    sorted by address. Only server.o: the client's weapon prediction has
    copies of some of the same classes."""
    text = open(map_path).read()
    text = text[text.index("Linker script and memory map"):]
    # A long section name puts its address on the next line: join them.
    text = re.sub(r"^( \.text\.\S+)\n\s+", r"\1 ", text, flags=re.M)
    by_name = {}
    for name, addr, length, obj in SECTION.findall(text):
        addr = int(addr, 16)
        if not re.search(r"/server(_\w+)?\.o$", obj) or not int(length, 16) or not area <= addr < area + size:
            continue
        if CALLBACK.match(name):
            by_name[name] = addr
    by_hash = {}
    for name, addr in by_name.items():
        h = fnv1a(name)
        if h in by_hash:
            sys.exit(f"link_overlay: {name} and {by_hash[h][0]} have the same hash {h:08x}")
        by_hash[h] = (name, addr)
    return sorted((addr, h) for h, (name, addr) in by_hash.items())


def main():
    p = argparse.ArgumentParser()
    for opt in ("name", "app", "head", "lds", "out", "cc", "nm", "objcopy"):
        p.add_argument("--" + opt, required=True)
    p.add_argument("objects", nargs="+")
    a = p.parse_args()

    symbols = app_symbols(a.nm, a.app)
    if AREA not in symbols:
        sys.exit(f"link_overlay: the app has no {AREA}")
    area, size = symbols[AREA]
    wraps = sorted(s[len("__wrap_"):] for s in symbols if s.startswith("__wrap_"))

    elf = a.out + ".elf"
    cmd = [a.cc, "-nostdlib", "-nostartfiles", "-Wl,--gc-sections", "-Wl,--no-warn-rwx-segments",
           # No access relative to the app's global pointer: the overlay
           # then does not depend on gp, only on the app's addresses.
           "-Wl,--no-relax-gp",
           f"-Wl,--defsym=__overlay_area={area:#x}", f"-Wl,--defsym=__overlay_area_end={area + size:#x}",
           f"-Wl,-T,{a.lds}", f"-Wl,--just-symbols={a.app}", *[f"-Wl,--wrap={w}" for w in wraps],
           a.head, *a.objects, "-Wl,-Map," + a.out + ".map", "-o", elf]
    r = subprocess.run(cmd)
    if r.returncode:
        sys.exit(r.returncode)
    subprocess.run([a.objcopy, "-O", "binary", elf, a.out], check=True)

    image = bytearray(open(a.out, "rb").read())
    at = image.find(PLACEHOLDER)
    if at < 0 or image.find(PLACEHOLDER, at + 1) >= 0:
        sys.exit("link_overlay: no single SHA placeholder in the head")
    sha = hashlib.sha256(open(a.app, "rb").read()).hexdigest().encode()
    image[at:at + 64] = sha
    name = a.name.encode()[:14]
    image[at + 65:at + 65 + len(name)] = name  # hl_overlay_head_t.name follows the SHA

    symbols = {}
    for line in subprocess.run([a.nm, elf], check=True, capture_output=True, text=True).stdout.splitlines():
        f = line.split()
        if len(f) == 3 and f[2] in ("__overlay_file_end", "__overlay_end"):
            symbols[f[2]] = int(f[0], 16)
    # objcopy stops at the last byte of data, but the loader reads up to
    # __overlay_file_end, which is aligned past it: pad to that.
    file_end = symbols["__overlay_file_end"] - area
    if len(image) > file_end:
        sys.exit(f"link_overlay: {len(image)} bytes, more than __overlay_file_end ({file_end})")
    image += bytes(file_end - len(image))
    # After the image, outside the overlay area: the table of the functions
    # a save file can name. The loader reads it into a heap block.
    table = function_table(a.out + ".map", area, size)
    if len(table) < 100:
        sys.exit(f"link_overlay: only {len(table)} callback functions in the map")
    image += struct.pack("<II", TABLE_MAGIC, len(table))
    for addr, h in table:
        image += struct.pack("<II", addr, h)
    open(a.out, "wb").write(image)
    end = symbols["__overlay_end"] - area
    print(f"overlay {a.name}: {len(image)} bytes, {end} in memory, area {size}, {len(table)} save names")


if __name__ == "__main__":
    main()
