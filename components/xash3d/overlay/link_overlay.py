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
    open(a.out, "wb").write(image)
    end = symbols["__overlay_end"] - area
    print(f"overlay {a.name}: {len(image)} bytes, {end} in memory, area {size}")


if __name__ == "__main__":
    main()
