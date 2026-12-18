#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Unattended runs on the badge, over badgelink. Claim the badge first.
#
#   badgerun.sh games <build folder>          the three .ovl files to the app folder, compared
#   badgerun.sh prep <game> <script> [prof]   keep the player's settings, put the run's files there
#   badgerun.sh post <game> <tag>             fetch the logs (and profile), remove the run's files
#                                             and saves, put the settings back
#
# The app itself goes with the MCP server's appfs_install, the start with
# app_start. Scripts are the .cfg files next to this one; their saves are
# named hlrun*. Logs and the settings are kept in build/badgerun/.
cd "$(dirname "$0")/../.." || exit 1
B=badgelink/tools/badgelink.sh
K=build/badgerun
H=/sd/halflife
A=/sd/apps/com.annejan.halflife
mkdir -p $K

get() { rm -f "$2"; timeout 120 $B fs download "$1" "$2" >/dev/null 2>&1; [ -s "$2" ]; }
put() { # badge file, host file: upload, read back, compare
    timeout 180 $B fs upload "$1" "$2" >/dev/null 2>&1
    if get "$1" $K/check && cmp -s $K/check "$2"; then echo "ok   $1"; else echo "FAIL $1"; return 1; fi
}
saves() { timeout 30 $B fs list "$H/$1/save" 2>/dev/null | sed -nE 's/^file \| ([^ ]+) *$/\1/p'; }
del() { timeout 30 $B fs delete "$1" >/dev/null 2>&1; }

case "$1" in
games)
    for g in valve gearbox bshift; do put $A/$g.ovl "$2/$g.ovl" || exit 1; done ;;
prep)
    game=$2
    if [ -e $K/$game.pending ]; then
        echo "The settings of an earlier run were not put back: run 'post $game <tag>' first"; exit 1
    fi
    get $H/$game/config.cfg $K/$game.cfg && get $H/game.txt $K/game.txt || { echo "could not keep the settings"; exit 1; }
    if saves $game | grep -q '^hlrun'; then echo "There are hlrun* saves on the card already"; exit 1; fi
    rm -rf "$K/saves-$game"; mkdir -p "$K/saves-$game"
    for f in $(saves $game); do
        get "$H/$game/save/$f" "$K/saves-$game/$f" || { echo "could not keep the save $f"; exit 1; }
    done
    echo "kept $(ls "$K/saves-$game" | wc -l) save files"
    touch $K/$game.pending
    echo "$game" > $K/nextgame.txt; echo 15 > $K/volume.txt; echo 1 > $K/profile.on
    put $H/$game/joystick.cfg "$3" && put $H/volume.txt $K/volume.txt || exit 1
    [ "$4" = prof ] && { put $H/profile.on $K/profile.on || exit 1; }
    put $H/nextgame.txt $K/nextgame.txt ;;
post)
    game=$2
    get $H/log.txt $K/$3.log; get $H/engine.log $K/$3.engine.log; get $H/profile.bin $K/$3.bin || rm -f $K/$3.bin
    grep -hE 'HLP|stalled|out of memory|panic|llegible|Host_Error|overflow' $K/$3.log $K/$3.engine.log | tail -30
    del $H/$game/joystick.cfg; del $H/volume.txt; del $H/profile.on; del $H/profile.bin; del $H/nextgame.txt
    for n in 1 2 3; do del $H/$game/save/hlrun$n.sav; del $H/$game/save/hlrun$n.bmp; done
    put $H/$game/config.cfg $K/$game.cfg && put $H/game.txt $K/game.txt && rm -f $K/$game.pending
    for f in $(ls "$K/saves-$game"); do  # only reported: the copy stays in build/badgerun
        get "$H/$game/save/$f" $K/check && cmp -s $K/check "$K/saves-$game/$f" || echo "CHANGED save $f"
    done
    echo "== saves"; timeout 30 $B fs list $H/$game/save 2>&1 | tail -n +4
    echo "== $H"; timeout 30 $B fs list $H 2>&1 | tail -n +4 ;;
*) sed -n '5,15p' "$0"; exit 1 ;;
esac
