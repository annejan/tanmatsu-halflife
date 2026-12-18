#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The walls and models drawn on two cores (patches 0048 and 0061) against one:
#
#   spantest.sh <renderer sources> <PC run folder> <game> <script> [broken]
#
# Builds the 32-bit PC renderer from <renderer sources>/ref/soft (the badge's
# patched copy) with scenecheck.h in it, and plays <script> in a copy of the
# run folder's links. Needs scout/ (the PC build).
cd "$(dirname "$0")/../.." || exit 1
ROOT=$PWD
SRC=$(realpath "$1"); RUN=$(realpath "$2"); GAME=$3; SCRIPT=$(realpath "$4")
X=$ROOT/scout/xash3d-fwgs
OUT=$(mktemp -d)
[ -n "$KEEP" ] || trap 'rm -rf "$OUT"' EXIT
mkdir "$OUT/src" "$OUT/run"
cp "$SRC"/ref/soft/* "$OUT/src/"
python3 - "$OUT/src/r_main.c" <<'PY' || exit 1
import sys
p = sys.argv[1]; s = open(p).read()
def put(old, new):
    global s
    if s.count(old) != 1:
        sys.exit("spantest: not found once: " + old)
    s = s.replace(old, new)
put("static void R_DrawEntitiesOnList( void )\n{", "static int hl_scene_stop, hl_models;\nstatic void R_DrawEntitiesOnList( void )\n{")
put("	R_TrianglesEndHook();\n#endif\n	R_SetUpWorldTransform();", "	R_TrianglesEndHook();\n#endif\n	if( hl_scene_stop )\n		return;\n	R_SetUpWorldTransform();")
put("void GAME_EXPORT R_RenderScene( void )\n{", '#include "scenecheck.h"\nvoid GAME_EXPORT R_RenderScene( void )\n{')
put("	if( R_SceneSplitHook( ))\n		R_DrawSceneSplit();", "	R_DrawSceneCheck();\n	if( R_SceneSplitHook( ))\n		R_DrawSceneSplit();")
i = s.index("			R_DrawStudioModel( RI.currententity );")
s = s[:i] + "			hl_models++;\n" + s[i:]
open(p, "w").write(s)
PY
FLAGS=$(python3 - "$X/build-h32b/c4che/_cache.py" <<'PY'
import sys
g = {}; exec(open(sys.argv[1]).read(), g)
print(" ".join(f for f in g["CFLAGS"] if f not in ("-MMD", "-O3")), " ".join("-D'%s'" % d for d in g["DEFINES"]))
PY
)
[ "$5" = broken ] && FLAGS="$FLAGS -DHL_SPANS_BROKEN"  # the test must see this
DEFS="-DREF_DLL=1 -DHAVE_STRNCASECMP=1 -DHAVE_STRCASECMP=1 -DXASH_SOFT_SPAN_HOOK=1 -DXASH_SOFT_TRIANGLE_HOOK=1 -DXASH_SOFT_LAZY_SKINS=1 -DXASH_SOFT_LAZY_MESH=1
 -DXASH_SOFT_STYLE_ONCE=1 -DXASH_SOFT_LIT_PALETTE=1 -DXASH_SOFT_FLAT_FILL=1 -DXASH_REF_FLOAT_MATHS=1 -DXASH_SOFT_FAST_BSS="
INC="-I$OUT/src -I$ROOT/tools/spantest -I$ROOT/components/xash3d/port -I$X/ref/common -I$X/engine -I$X/engine/common
 -I$X/engine/common/imagelib -I$X/filesystem -I$X/public -I$X/common -I$X/pm_shared -I$X/3rdparty/library_suffix/include"
export FLAGS DEFS INC OUT
ls "$OUT"/src/*.c "$X"/ref/common/*.c components/xash3d/port/hl_spans.c components/xash3d/port/hl_triangles.c |
    xargs -P 6 -I{} bash -c 'eval gcc $FLAGS -O2 -w -fPIC $DEFS $INC -c {} -o $OUT/$(basename {} .c).o' || exit 1
gcc -m32 -shared -o "$OUT/libref_soft.so" "$OUT"/*.o "$X/build-h32b/public/libpublic.a" -lm -lpthread || exit 1
for f in "$RUN"/*; do ln -s "$(realpath "$f")" "$OUT/run/"; done
rm -f "$OUT/run/libref_soft.so" "$OUT/run/xash3d"; cp "$RUN/xash3d" "$OUT/run/"  # it goes to its own folder
cp "$OUT/libref_soft.so" "$OUT/run/"
cp "$SCRIPT" "$RUN/$GAME/spantest_$$.cfg"
cd "$OUT/run" || exit 1
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy LD_LIBRARY_PATH=. timeout 100 ./xash3d -game "$GAME" \
    -width 400 -height 240 -windowed -dev 1 +exec spantest_$$.cfg > log 2>&1
RC=$?; mkdir -p "$ROOT/build/spantest"; cp log "$ROOT/build/spantest/$GAME$5.log"
echo "$GAME $5: exit $RC, $(grep -c 'SCENECHECK' log) reports"; grep SCENECHECK log | tail -1
grep -iE 'error|segfault|signal' log | sort | uniq -c | head -5
rm -f "$RUN/$GAME/spantest_$$.cfg"
