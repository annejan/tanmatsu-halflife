#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""Time per source file and per function in a part of a profile from the badge.

    tools/profile_functions.py <profile.bin> <build folder> <from> <to>

<from> and <to> are seconds in the profile. The build folder holds
application.elf and valve.ovl.elf of the build that ran. "??" is code in the
chip's ROM (mostly memset and memcpy): it is listed by its caller.
"""
import collections
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "port-kit", "tools"))
import profile_report  # noqa: E402


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    data = open(sys.argv[1], "rb").read()
    samples = [struct.unpack_from("<23I", data, i) for i in range(0, len(data) - 91, 92)]
    samples = samples[int(float(sys.argv[3]) * 100):int(float(sys.argv[4]) * 100)]
    addresses = [a for s in samples for a in s[:2] if a]
    app = profile_report.resolve(os.path.join(sys.argv[2], "application.elf"), addresses)
    game = profile_report.resolve(os.path.join(sys.argv[2], "valve.ovl.elf"), addresses)
    names = {a: (game[a] if app[a].startswith("??") else app[a]) for a in app}
    files, functions = collections.Counter(), collections.Counter()
    for pc, ra, state in (s[:3] for s in samples):
        if state & 0xFF == 2:
            files["(waiting)"] += 1
            functions["(waiting) " + names.get(ra, "?")] += 1
            continue
        name = names.get(pc, "??")
        if name.startswith("??"):
            files["(ROM)"] += 1
            functions["ROM from " + names.get(ra, "?").split(":")[0] + ")"] += 1
            continue
        function, where = name.rsplit(" (", 1)
        files[where.split(":")[0]] += 1
        functions[function.split("(")[0] + " (" + where.split(":")[0] + ")"] += 1
    total = len(samples)
    print("%d samples" % total)
    for title, counts, limit in (("By file:", files, 30), ("By function:", functions, 55)):
        print("\n" + title)
        for name, n in counts.most_common(limit):
            print("%5.1f%%  %s" % (100.0 * n / total, name))


if __name__ == "__main__":
    main()
