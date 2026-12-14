# Half-Life for Tanmatsu: notes

## The human's answers

- 2026-12-14: "Do you think this is possible?", then "do it": run the scout
  build (native build of Xash3D FWGS with the software renderer, measure
  size and memory). No engine decision yet, no badge work yet.
- 2026-12-14, licence: "yeah sounds like a plan" to: the app is the engine
  only (GPL-3.0); the game code from hlsdk-portable is a separate file on
  the SD card, loaded at run time (tanmatsu-scummvm plugin pattern); ask
  FWGS how they see it first, as a cheap check.

## Decisions

- Licence route: engine in the app, game code (`hl` + client) as an
  overlay file on the card, built from hlsdk-portable. FWGS does the same
  on its consoles: the PSP build links only the engine's own parts
  statically and makes the game libraries separate `.prx` modules
  (`scripts/waifulib/psp.py:40-42`); the PS4 package carries the hlsdk
  libraries as separate modules (`Documentation/ps4.md:35`). Asking FWGS
  is still open: it is a public post, the human's call.
- Engine not yet settled otherwise. Candidate: Xash3D FWGS (GPL-3.0) with `ref_soft` and
  hlsdk-portable, the game code linked in statically. Not settled with the
  human.

## Scout results (2026-12-14)

Checkouts in `scout/` (git-ignored): xash3d-fwgs f31b8c3 (2026-12-10),
hlsdk-portable b562490 (2026-11-22). Game data: the Steam copy in
`~/.local/share/Steam/steamapps/common/Half-Life/valve` (531 MB, loose
files, 96 campaign maps), and `gearbox` and `bshift`.

### What upstream already has

- A software renderer, `ref/soft` (`--enable-soft --disable-gl`). It draws
  16-bit pixels (`pixel_t` is `unsigned short`, `ref/soft/r_local.h:82`),
  with a z-buffer of 2 bytes per pixel.
- Static game libraries: `--static-linking`, `engine/platform/misc/lib_static.c`,
  `XASH_STATIC_LIBS` (`common/defaults.h:110`). Used for consoles.
- `--low-memory-mode=1|2` (made for the PSP): smaller limits in
  `engine/common/protocol.h`, `netchan.h`, `common.h`.
- `--enable-fbdev`: an engine without SDL. `--disable-mbedtls`.

### Native builds

- x86-64 and i386 hosts, `-T release --enable-soft --disable-gl
  --low-memory-mode=1`: both build and load maps. The i386 build links a
  local `sdl2.pc` shim against `/usr/lib/libSDL2-2.0.so.0`.
- Run: `run/` and `run32/`, links to the Steam data, the scripts
  `valve/scout.cfg` (map, 800 frames of `wait`, `memlist`, `quit`),
  `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy`, 400x240. The process
  ignores SIGTERM: use `timeout -s KILL`.

### Code size for the P4 (riscv32-esp-elf-gcc 15.2, -Os, before gc-sections)

The host compile commands were compiled again with the ESP toolchain
(353 of 402 engine files; the rest are POSIX, SDL or codec files that the
port replaces):

| Part | text |
|---|---|
| engine (108 of 138 files) | 662 KB, about 850 KB with all |
| ref_soft | 111 KB (-Os) |
| hl server game code | 770 KB |
| client game code | 206 KB, plus 61 KB pm_shared and game_shared |
| mainui (menus) | 423 KB |
| mbedtls | 223 KB, can be left out |

Estimate with IDF, BSP and codecs: about 2.8 MB. The AppFS limit is 50
pages, 3200K (tanmatsu-scummvm `partition_tables/` comment), not the 2 MB
of the partition table: it fits without overlays, but only just.

Compile issue found: `CRC32_t` clashes with `uint32_t`, which is
`unsigned long` on riscv32-esp-elf (`engine/server/sv_game.c:4777`,
`cl_parse.c:892`, `cl_render.c:57`).

### Memory (i386 build, the engine's `memlist` after map load)

| Map | All pools | ref_soft zone | BSP |
|---|---|---|---|
| c1a0 | 27.96 MB | 12.15 MB | 2.99 MB |
| c2a1 | 32.48 MB | 12.36 MB | 5.04 MB |
| c2a5 | 30.79 MB | 12.67 MB | 4.46 MB |
| c3a2e | 27.94 MB | 11.91 MB | 2.87 MB |
| c4a2 | 24.91 MB | 10.45 MB | 1.70 MB |

Plus `.bss`: engine 6.1 MB, ref_soft 3.6 MB, game code 0.33 MB.
Total 35 to 42 MB. The badge has about 28 MB of PSRAM free (Duke3D
heartbeat). **Over by 7 to 14 MB.**

Where it goes (c2a1, and the texture list on c4a2):

- ref_soft textures: 16-bit with 4 mip levels each (`r_image.c:250-260`).
  c4a2: model skins 4.75 MB (407 textures: every weapon model is
  precached), menu pictures 1.05 MB, sprites 0.88 MB, HUD 0.50 MB, map
  textures about 1.2 MB. Surface cache 1.5 MB.
- ref_soft `vid` in `.bss`, 2.6 MB: colormap 512 KB, alphamap 1.5 MB,
  `screen32` 256 KB (`r_local.h:95-106`).
- engine `.bss`: `cl` 2.2 MB, `sv_` 0.8 MB, `s_knownSfx` 0.6 MB (x86-64).
- SoundLib pool 3.86 MB (sound cache). Client Edicts Zone 3.53 MB
  (`cl_entity_t` carries `HISTORY_MAX` 64 position samples,
  `common/cl_entity.h:62`).

Levers, estimated: model skins in 8-bit with only mip 0 (-3.5 MB),
`--low-memory-mode=2` (single player; -2 to -3 MB), smaller `HISTORY_MAX`
in engine and client together (-2.5 MB), the `vid` tables (-1.8 MB),
a cap on the sound cache (-2 MB), menu pictures freed in play (-1 MB).
About -13 MB: just inside. World textures in 8-bit with a palette,
converted when the surface cache builds, would give more room, but it
changes the renderer.

### Low memory mode 2 (i386, same five maps)

- Engine `.bss` 6.10 -> 3.96 MB: `cl` -1.55 MB, `mod_known` -0.20 MB,
  `sv_` -0.17 MB, `s_knownSfx` -0.13 MB.
- Heap: no change (24.75 to 32.30 MB, -0.15 MB at most).
- It breaks Half-Life: `MAX_QPATH 32` (`common/xash3d_types.h:76`) drops
  names of 32 characters and more, for example
  `sound/ambience/dronemachine2.wav`: "Error: Could not load sound", 16 times
  over the five maps (0 in mode 1). Use mode 2 with `MAX_QPATH` 64
  (a configure-time change); the `cl` saving does not depend on it.

### Speed

Not measured. GoldSrc is Quake-derived; tanmatsu-quake does 26.8 fps in
`timedemo demo1` at 400x240 8-bit. ref_soft writes 16-bit pixels and a
16-bit z-buffer (400x240: 192 KB each, both in PSRAM), the same load as
OpenLara at 400x240 (27 to 30 fps). Models read the 512 KB colormap per
pixel, past the L2 cache. Expect less than Quake.

### Licence

Xash3D FWGS is GPL-3.0. The HLSDK licence allows free distribution only
and speaks of "the Half-Life 1 engine": it does not mix with the GPL in one
binary. FWGS ships the game code separately. To settle with the human
before a release in the app repository.

## Badge protocol

Not used yet.

## Builds

None on the badge.

## Lessons for the skill

- The AppFS app limit is 50 64K pages (3200K), not the 2048K of the
  partition table; a sibling's table comment says so. Source:
  tanmatsu-scummvm `partition_tables/*.csv`. Badge: yes (there). Belongs:
  choosing.md, Limits table ("App image 2 MB at most" is out of date).
- Code size for the P4 can be measured before any port work: take the
  host build's compile commands (`waf build -v`), compile them again with
  riscv32-esp-elf-gcc `-Os -march=rv32imafc_zicsr_zifencei -mabi=ilp32f`,
  and sum `size`. Source: this file, scout. Badge: no. Belongs: choosing.md.
- Xash3D FWGS `--low-memory-mode=2` sets `MAX_QPATH` 32, too short for
  Half-Life's sound paths; the log says "Could not load sound". Source:
  `common/xash3d_types.h:76`, scout run. Badge: no. Belongs:
  symptoms (no sound for some effects).
- Xash3D FWGS `ref_soft` keeps every texture as 16-bit with 4 mips; model
  skins alone took 4.75 MB on c4a2. Source: `ref/soft/r_image.c:250-260`.
  Badge: no. Belongs: storage-memory.md.
