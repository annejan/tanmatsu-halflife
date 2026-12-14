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

**Status: work in progress, not released.** On the badge:

- The menu runs at 26 to 52 frames a second.
- Hazard Course plays at 12 to 15 frames a second.
- A new game plays through the tram ride at 6 to 21 frames a second.
- A level takes 16 to 21 s to load, then about 30 s more before the first
  frame.
- Memory is tight: the game uses almost all of the 32 MB PSRAM.
- There is no music yet (Half-Life's music is MP3).
- Opposing Force and Blue Shift do not work yet.

`NOTES.md` has every build, what it changed and what was measured.

## No binary release yet

The engine is under the GPL version 3 or later. The game code is under
Valve's Half-Life 1 SDK licence, which is not compatible with the GPL. For
now the build links both into one app, so the app cannot be distributed.
Before a release, the game code must move out of the app into a file of its
own on the SD card. Build it yourself, for your own badge.

## Game data

Bring your own: the app has no game data. Use Half-Life from Steam. On the
SD card, in the folder `/halflife`:

| Path | What |
|---|---|
| `valve/pak0.pak` | the game's files in one PAK, from `tools/make-pak.py` |
| `valve/*.wad`, `valve/liblist.gam` | loose, as `tools/make-pak.py` leaves them |
| `valve/extras.pk3` | the menu art of Xash3D FWGS, from its build |

Pack the game folder with:

```
tools/make-pak.py ~/.local/share/Steam/steamapps/common/Half-Life/valve /path/to/card/halflife/valve
```

One PAK opens much faster on the card's FAT than thousands of small files.

## Keys

| Key | In the game |
|---|---|
| Arrow keys, letters | as on a PC keyboard |
| Space bars | Space (jump) |
| Fn + F1 to F6 | F7 to F12 |
| Fn + up, down | Page Up, Page Down |
| Fn + left, right | Home, End |
| Fn + Backspace | Delete |
| Volume keys | Speaker volume |
| Power button | Back to the launcher |

A USB keyboard and a USB mouse in the USB-A port work too.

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
