#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
"""port-kit/tools/profile_report.py for an app with a game overlay.

    tools/profile_ovl.py profile.bin build/tanmatsu/application.elf \\
        build/tanmatsu/valve.ovl.elf [seconds]

The game code runs from the overlay (port/hl_overlay.c), whose addresses only
build/tanmatsu/valve.ovl.elf knows. Each address is looked up in both ELF
files; the name that is not "??" wins.
"""

import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "port-kit", "tools"))
import profile_report  # noqa: E402


def main():
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    overlay = sys.argv.pop(3)
    resolve = profile_report.resolve

    def both(elf, addresses):
        names = resolve(elf, addresses)
        extra = resolve(overlay, addresses)
        return {a: (extra[a] if names[a].startswith("??") else names[a]) for a in names}

    profile_report.resolve = both
    profile_report.main()


if __name__ == "__main__":
    main()
