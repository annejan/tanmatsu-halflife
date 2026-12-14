#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes the linker options that keep in the app what the overlays use.

    overlay_externs.py --nm riscv32-esp-elf-nm --out externs.rsp server.o client.o

The app is linked with --gc-sections: code that the app does not call
itself is dropped, even when the game code calls it. Every symbol that an
overlay needs and does not define gets an --undefined= option, which keeps
it in the app. The options file goes in before the libraries (-Wl,@file):
ld only takes a library member for a symbol it already looks for.
After tanmatsu-scummvm's plugin_externs.py.
"""
import argparse
import subprocess

# Defined by the overlay's own head (overlay/hl_overlay_head.c).
OWN = {"g_VCSInfo_Commit", "g_VCSInfo_Branch"}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--nm", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("objects", nargs="+")
    a = p.parse_args()

    undefined, defined = set(), set()
    for obj in a.objects:
        out = subprocess.run([a.nm, "-g", "-P", obj], check=True, capture_output=True, text=True).stdout
        for line in out.splitlines():
            f = line.split()
            if len(f) < 2 or line.endswith(":"):
                continue
            # Weak references (w, v) count as undefined: the app must keep
            # them too, or they resolve to 0 in the overlay without an error.
            (undefined if f[1] in ("U", "w", "v") else defined).add(f[0])
    names = sorted(undefined - defined - OWN)
    text = "".join(f"--undefined={n}\n" for n in names)
    try:
        if open(a.out).read() == text:
            return
    except OSError:
        pass
    open(a.out, "w").write(text)


if __name__ == "__main__":
    main()
