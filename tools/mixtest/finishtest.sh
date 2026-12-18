#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Patch 0060 on the PC: finishtest.c with the mixer without and with the
# patch's define, and with the thread sanitizer. Needs the PC tree
# (scout/xash3d-fwgs, with the patch applied, built in build-h32b) for the
# engine's compiler flags. finishtest.sh [steps]
set -e
cd "$(dirname "$0")/../../scout/xash3d-fwgs/build-h32b"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
HERE=$OLDPWD; [ -f "$HERE/tools/mixtest/finishtest.c" ] || HERE=$(cd ../../.. && pwd)
flags=$(python3 - <<'P'
import json,shlex
e=[x for x in json.load(open("compile_commands.json")) if x["file"].endswith("sound/s_mix.c")][0]
a=e.get("arguments") or shlex.split(e["command"])
print(" ".join(shlex.quote(f) for f in a if f.startswith(("-I","-D","-std"))))
P
)
printf '#include "%s"\nvoid test_set_room( float room ) { Cvar_DirectSetValue( &room_type, room ); }\n' \
    "$(cd .. && pwd)/engine/client/sound/s_dsp.c" > "$T/dsp.c"
build() { eval gcc -w "$flags" "$2" "$HERE/tools/mixtest/finishtest.c" "$T/dsp.c" ../engine/client/sound/s_mix.c -lm -lpthread -o "$T/$1"; }
build one "-O2 -m32"
build two "-O2 -m32 -DXASH_SOUND_FINISH_HOOK=1"
build tsan "-O1 -g -fsanitize=thread -DXASH_SOUND_FINISH_HOOK=1"
echo "one core:  $("$T/one" ${1:-20000})"
for i in 1 2 3; do echo "two cores: $("$T/two" ${1:-20000})"; done
"$T/tsan" 5000 > "$T/out" 2> "$T/races" || true
echo "sanitizer: $(cat "$T/out")"; echo "races: $(grep -c 'WARNING: ThreadSanitizer' "$T/races" || true)"
grep -A12 -m2 'WARNING' "$T/races" || true
