# Half-Life for Tanmatsu

Half-Life (1998) on the [Tanmatsu](https://tanmatsu.cloud), the ESP32-P4
badge of badge.team. It uses the software renderer at 400x240, which the
PPA scales by 2 to 800x480 on the panel. Sound effects play at 22050 Hz.

The engine is [Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs) and the
game code is [hlsdk-portable](https://github.com/FWGS/hlsdk-portable). Both
are unchanged git submodules. The patches in `patches/` change them when the
build is configured. This repository adds the badge's platform layer in
`components/xash3d/port/` and `main/`, on
[tanmatsu-port-kit](https://github.com/annejan/tanmatsu-port-kit).

**Status: version 0.1.4, playable.** Version 0.1.3 is in the app repository since 17 December 2026 ([#321](https://github.com/Nicolai-Electronics/app-repository/pull/321)); the update to 0.1.4 is [#323](https://github.com/Nicolai-Electronics/app-repository/pull/323). On the badge (builds 34 to 72):

- A new game plays from the tram ride on at 8 to 22 frames a second,
  15 in the middle.
- A level loads in 3 to 7 s.
- Saving and loading work; saves survive a new build.
- Opposing Force and Blue Shift play too. A person has played the first
  levels of all three games; the biggest Opposing Force maps ran one after
  another in unattended tests.
- Memory is tight: the game uses almost all of the 32 MB PSRAM.
- Music plays (MP3, through dr_mp3).

`NOTES.md` has every build, what it changed and what was measured.

## The game code is a file of its own

The engine is under the GPL version 3 or later. The game code,
hlsdk-portable, is under Valve's Half-Life 1 SDK licence, which is not
compatible with the GPL. So the game code is not in the app: it is linked
into one file per game, which the app loads from the SD card at start:
`valve.ovl` (Half-Life), `gearbox.ovl` (Opposing Force, from the `opfor`
branch of hlsdk-portable) and `bshift.ovl` (Blue Shift, the `bshift`
branch). The SDK
licence allows its distribution free of charge, with its licence text
(`LICENSES/LicenseRef-HLSDK.txt`).

An overlay belongs to one build of the app: the app refuses an overlay of
another build. The app repository package brings the app and all three, with
the SDK licence; they install to `/sd/apps/com.annejan.halflife/`. A build
of your own: copy its `build/tanmatsu/*.ovl` to `/halflife/` on the card. The app looks in `/sd/apps/com.annejan.halflife/` first.

## Game data

Bring your own: the app has no game data. Use Half-Life from Steam. On the
SD card, in the folder `/halflife`:

| Path | What |
|---|---|
| `valve/pak0.pak` | the game's files in one PAK, from `tools/make-pak.py` |
| `valve/*.wad`, `valve/liblist.gam` | loose, as `tools/make-pak.py` leaves them |
| `valve/extras.pk3` | optional: the menu art of Xash3D FWGS, from its build or a release; without it the menu has text buttons on grey |

Pack the game folder with:

```
tools/make-pak.py ~/.local/share/Steam/steamapps/common/Half-Life/valve /path/to/card/halflife/valve
```

One PAK opens much faster on the card's FAT than thousands of small files.

Opposing Force and Blue Shift go next to it, each packed the same way:
`gearbox/` and `bshift/` in `/halflife`. With more than one game on the
card, the app asks which one to start; it remembers the last one. The
engine's own "change game" menu restarts the app with the other game.

## Keys

| Key | In the game |
|---|---|
| W A S D | walk |
| Arrow up, down | walk |
| Arrow left, right | turn |
| E | use: buttons, doors, chargers, people |
| Enter | fire (`\` is the second fire) |
| Space bars | Space (jump) |
| Ctrl | duck |
| R, F | reload, flashlight |
| Fn + F1 to F6 | F7 to F12 |
| Fn + up, down | Page Up, Page Down |
| Fn + left, right | Home, End |
| Fn + Backspace | Delete |
| Volume keys | Speaker volume |
| Power button | Back to the launcher |

A USB keyboard and a USB mouse in the USB-A port work too.

These are the game's own default keys; change them in Configuration,
Controls. In versions 0.1.0 and 0.1.1 the letters do nothing until you choose
"Use defaults" there.

## Building

```
git submodule update --init --recursive
make build DEVICE=tanmatsu
make install DEVICE=tanmatsu    # upload over badgelink
make run DEVICE=tanmatsu
```

The app needs 42 pages of AppFS (64 KB each).

## Licence

The port is under the GPL version 3 or later. The patches to hlsdk-portable
are under Valve's Half-Life 1 SDK licence (`LICENSES/LicenseRef-HLSDK.txt`).
See `REUSE.toml`. Half-Life is a trademark of Valve Corporation. This is
not an official product.
