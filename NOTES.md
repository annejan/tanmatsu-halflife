# Half-Life for Tanmatsu: notes

## The human's answers

- 2026-12-14: "Do you think this is possible?", then "do it": run the scout
  build (native build of Xash3D FWGS with the software renderer, measure
  size and memory). No engine decision yet, no badge work yet.
- 2026-12-14: the SD card is in the PC's card reader when data must be
  copied (`/run/media/annejan/C151-16FA`). Half-Life, Blue Shift and
  Opposing Force are installed in Steam.
- 2026-12-14, licence: "yeah sounds like a plan" to: the app is the engine
  only (GPL-3.0); the game code from hlsdk-portable is a separate file on
  the SD card, loaded at run time (tanmatsu-scummvm plugin pattern); ask
  FWGS how they see it first, as a cheap check.

## Questions for the human (open)

None. The three of the night of 2026-12-14 (release, `extras.pk3`, pushes) are
answered; see "Release 0.1.0".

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

### Patched (i386, 2026-12-14)

Patches in `patches/` (applied to the scout clones with `git apply`;
the port applies them to the unchanged submodules at configure time):

- xash3d-fwgs 0001: `--low-memory-mode=2` keeps `MAX_QPATH` 48 (as mode 1).
- xash3d-fwgs 0002, hlsdk-portable 0001: `HISTORY_MAX` can be set from
  the command line. Built with `-DHISTORY_MAX=16` in both: the client
  game code reads `cl_entity_t`, so both must match.
- xash3d-fwgs 0003: with `-DXASH_SOFT_MIPS_WORLD_ONLY`, only textures
  named `*.mip` get mips 1 to 3; only `r_surf.c:323` reads them.

Configure: `CFLAGS="-DHISTORY_MAX=16 -DXASH_SOFT_MIPS_WORLD_ONLY"`,
`--low-memory-mode=2`. hlsdk-portable: `CFLAGS/CXXFLAGS=-DHISTORY_MAX=16`.

| Map | Pools before | Pools after | Live heap (LD_PRELOAD) |
|---|---|---|---|
| c1a0 | 27.96 MB | 23.79 MB | peak 32.97 MB |
| c2a1 | 32.48 MB | 28.06 MB | 35.3 to 36.3 MB in play, peak 36.92 MB |
| c2a5 | 30.79 MB | 26.18 MB | peak 35.40 MB |
| c3a2e | 27.94 MB | 23.68 MB | peak 32.87 MB |
| c4a2 | 24.91 MB | 20.73 MB | peak 29.91 MB |

`.bss` after: engine 4.13 MB, ref_soft 3.61 MB, game code 0.33 MB.
c1a0e screenshot against the unpatched build: the world is the same
pixel for pixel; only the scientists differ (another animation frame).
No sound load errors on the five maps.

About 7.5 MB of live heap was outside the engine's pools: 5.6 MB of it
is SDL's `offscreen` video driver (Mesa llvmpipe, massif on x86-64). With
`SDL_VIDEODRIVER=dummy`, c2a1 runs at 30.51 MB live in play, pools 28.08:
about 2.4 MB outside the pools (SDL dummy, libc, game code `new`).
Measure with `dummy` from now on: `tools/scout/memrun.sh <rundir> <maps>`
(needs `heaptrack32.so` built from `tools/scout/heaptrack.c` with
`gcc -m32 -O2 -shared -fPIC ... -ldl -lpthread`).

### Patched, second round (i386, `dummy` video)

- xash3d-fwgs 0004: with `XASH_MEXTRASURF_SLIM=1`, `mextrasurf_t` keeps
  `reserved[4]` (ref_soft's `CACHESPOT`, `r_local.h:969`) and drops
  `mirrormatrix` (GL only): 324 -> 148 bytes per face; c2a1 has 6195.
- xash3d-fwgs 0005: `XASH_SOUND_CACHE_LIMIT` bytes of sound data at most;
  sounds no channel plays are freed, least recently used first, and
  load again when played; registration preloads only while there is
  room. `MAX_SFX` can be set (2048: `s_knownSfx` 512 -> 128 KB).
- `-DDEFAULT_MAX_EDICTS=900` (the pre-HL25 value).

Flags: `-DHISTORY_MAX=16 -DXASH_SOFT_MIPS_WORLD_ONLY -DXASH_MEXTRASURF_SLIM=1
-DDEFAULT_MAX_EDICTS=900 -DMAX_SFX=2048 -DXASH_SOUND_CACHE_LIMIT=(1536*1024)`,
`--low-memory-mode=2`.

| Map | Pools | Live in play | Peak | Sound cache |
|---|---|---|---|---|
| c1a0 | 21.30 MB | 23.97 MB | 24.93 MB | 1.49 MB |
| c2a1 | 23.67 MB | 26.08 MB | 26.74 MB | 1.39 MB |
| c2a5 | 22.99 MB | 25.67 MB | 26.51 MB | 1.50 MB |
| c3a2e | 21.00 MB | 23.79 MB | 24.50 MB | 1.49 MB |
| c4a2 | 18.19 MB | 20.87 MB | 21.71 MB | 1.48 MB |

c2a1 before this round: 30.65 MB live, 31.28 MB peak. `.bss`: engine
3.74 MB, ref_soft 3.61 MB, game code 0.33 MB: 7.68 MB.

Worst case c2a1: 26.74 + 7.68 = about 34.4 MB. Budget: about 28.4 MB of
PSRAM free at start (Duke3D), less display and audio buffers: about
26 MB. **About 8 MB over.** Not yet tested: sounds that load again in
play (only map loads were run).

c2a1 textures (`texturelist`, 16-bit sizes): model skins 4.04 MB (536),
world 1.75 MB (123, with mips), menu and sky pictures 0.79 MB (the
desert sky is six 256x256 TGA, 768 KB), sprites 0.76 MB, HUD 0.37 MB,
fonts 0.18 MB; surface cache 1.5 MB; alpha copies (`alpha_pixels`) the
rest of the 10.33 MB zone.

Next levers, estimated:
- Non-world textures as 8-bit indexes with a 256-entry `pixel_t` palette
  (and one for alpha): -3.5 MB. Readers: `r_polyse.c` spans (6
  functions), `r_draw.c` pictures, `r_edge.c:845` skybox. World textures
  stay 16-bit: they feed the surface cache and `r_scan.c` water.
- `vid.alphamap` (1.5 MB, `.bss`): blend in code instead of a table.
  Also less PSRAM traffic per blended pixel.
- `SEPARATE_BLIT`: two 256-entry tables instead of `screen` and
  `screen32` (384 KB); the badge needs its own blit to RGB565 anyway.
- Surface cache 1.5 -> 1.0 MB (`sw_surfcacheoverride`), `max_tents` 300,
  `max_particles` 2048: about -1 MB.
- PAK the data: the FileSystem pool (0.85 MB) lists about 3000 loose files.

Sizes (i386, gdb): `cl_entity_t` 1656 B with HISTORY_MAX 16, x1200
(`DEFAULT_MAX_EDICTS`, was 900 before HL25, `common/defaults.h:203`);
`edict_t` 804 B; `TEMPENTITY` 1724 B x500 (gameinfo `max_tents`, at
least 300); `particle_t` 56 B x4096.

### Patched, third round (i386, `dummy` video)

Patch set now (regenerated; `git apply` in order on xash3d-fwgs f31b8c3):

- 0001 low memory mode 2 for Half-Life: `MAX_QPATH` 48, and with
  `XASH_LOW_MEMORY_KEEP_SOUNDS=1` `MAX_SOUNDS` stays 2048. Mode 2's 512
  breaks sentences: "FS_LoadSound: couldn't load vox/970" (sentence
  numbers travel as `sound_idx - MAX_SOUNDS_NONSENTENCE`,
  `sv_game.c:1968`, `cl_parse.c:95`). Unpatched mode 2: 5 warnings in
  one c2a1 run; with the flag: 0 in two runs; mode 1: 0.
- 0002 `HISTORY_MAX` overridable (and hlsdk-portable 0001).
- 0003 ref_soft memory:
  - `XASH_SOFT_MIPS_WORLD_ONLY`: mips 1 to 3 only for `*.mip`.
  - `XASH_SOFT_INDEXED_SKINS=1`: a texture without mips keeps 8-bit
    indexes plus a 256-entry `pixel_t` palette (and one for
    `alpha_pixels`), exact when it has at most 256 (pixel, alpha) pairs,
    else it stays 16-bit. The polyset spans (models, sprites, TriAPI) read
    8-bit only (`SKIN_TEXEL`); a 16-bit texture bound there is indexed
    when first bound (by the pixel's high byte if over 256 colours).
    2D pictures, decals and the skybox read either.
  - `XASH_SOFT_COMPUTED_ALPHA=1`: `BLEND_ALPHA_LOW` computed instead of
    the 1.5 MB `vid.alphamap`. Bit-exact with the table for all
    12,884,901,888 inputs (`tools/scout/blendtest/test.c`, 75 s).
- 0004 `mextrasurf_t` slim. 0005 sound cache limit.

Flags: `-DHISTORY_MAX=16 -DXASH_SOFT_MIPS_WORLD_ONLY -DXASH_SOFT_INDEXED_SKINS=1
-DXASH_SOFT_COMPUTED_ALPHA=1 -DXASH_MEXTRASURF_SLIM=1 -DXASH_LOW_MEMORY_KEEP_SOUNDS=1
-DDEFAULT_MAX_EDICTS=900 -DMAX_SFX=2048 -DXASH_SOUND_CACHE_LIMIT=(1536*1024)`,
`--low-memory-mode=2`.

| Map | Pools | Live in play | Peak |
|---|---|---|---|
| c1a0 | 18.73 MB | 21.28 MB | 22.24 MB |
| c2a1 | 20.48 MB | 22.96 MB | 23.64 MB |
| c2a5 | 19.71 MB | 22.40 MB | 23.24 MB |
| c3a2e | 18.18 MB | 20.97 MB | 21.68 MB |
| c4a2 | 15.51 MB | 18.19 MB | 19.03 MB |

`.bss`: engine 3.89 MB, ref_soft 2.04 MB, game code 0.33 MB: 6.26 MB.

Screenshots (c1a0e, c2a1 with `impulse 101`: models, view model, HUD,
fonts, sprites) look the same as the unpatched build. Frame-by-frame
comparison does not work: one build differs from itself between runs,
even with `host_framerate 0.02` (game randomness).

Budget: 28.4 MB PSRAM free at start (Duke3D) - 6.26 MB `.bss` - about
1.5 MB display and audio = about 20.6 MB of heap. c2a1 peaks at 23.64
MB on the host (about 2.5 MB of that outside the pools: SDL, libc, game
`new`; the badge's share is unknown). **About 3 MB over, on the host
numbers.**

Budget corrected (2026-12-14, with the Quake 2 session's answer): the
PSRAM heap is what `.ext_ram.bss` leaves. Duke3D: 28,443,112 bytes free
at the first heartbeat + 3,114,968 bytes `.ext_ram.bss` = 31,558,080
bytes (30.1 MiB) before any game statics. Quake 2: 13,192,636 bytes
`.ext_ram.bss` (7 MB hunk pool and cmodel tables), hence its 19.9 MB
pool. For us (MiB, as heaptrack prints): 30.1 - 5.98 `.bss` - about 1.5
display and audio = **about 22.6 MiB of heap; c2a1 peaks at 23.64 MiB on
the host: about 1 MiB over**, before the levers below and before
knowing how much of the host's 2.5 MiB outside the pools is host-only.

Still open, estimated: surface cache 1.5 -> 1.0 MB, sound cache 1.5 ->
1.0 MB, `max_tents` 300 and `max_particles` 2048 (gameinfo), the badge's
own blit (`screen`/`screen32`, 384 KB, not needed), `image_t.name[256]`
(`r_images` 312 KB), PAK'd data (FileSystem pool 0.85 MB), world
textures in 8-bit (-0.85 MB; the surface builder and `r_scan.c` water
read them). The real figure needs the badge.

### Game data on the card

`/sd/halflife/<game>/`: `pak0.pak` (everything) plus the loose `*.wad`
and `liblist.gam`, made with `tools/make-pak.py <Steam game folder>
<card>/halflife/<game>` for `valve`, `gearbox` (Opposing Force) and
`bshift` (Blue Shift). Left out: `dlls`, `cl_dlls`, `SAVE`, `overviews`,
`config.cfg`, Steam and GL files. valve: 4171 files in a 425.2 MiB PAK.

Host test from the PAK (i386, all patches): c2a1 peak 23.63 MiB, c1a0
21.84 MiB; FileSystem pool 718 -> 468 KB; the same three start-up
warnings as with loose files; c1a0e picture correct. A PAK name is at
most 55 bytes (`dpackfile_t`, `filesystem/pak.c:54`); Xash keeps the
directory sorted and binary-searches it (`pak.c:83,224`).

Expansion game code: hlsdk-portable branches `opfor` (57f61df),
`opforfixed` (c3d8dd6) and `bshift` (d071f31).

### Speed

Not measured. GoldSrc is Quake-derived; tanmatsu-quake does 26.8 fps in
`timedemo demo1` at 400x240 8-bit. ref_soft writes 16-bit pixels and a
16-bit z-buffer (400x240: 192 KB each, both in PSRAM), the same load as
OpenLara at 400x240 (27 to 30 fps). Models read the 512 KB colormap per
pixel, past the L2 cache. Expect less than Quake.

Xash3D FWGS's `ref_soft` is Quake 2's software renderer (`r_polyse.c`,
`r_edge.c`, `r_aclip.c`, `adivtab.h`) changed to 16-bit pixels, with a
512 KB colormap where Quake 2 has 16 KB. The tanmatsu-quake2 session's
badge numbers (2026-12-14, ESP32_QUAKE2 fcbd56f, 320x240 8-bit, PPA x2):

- 20 to 33 fps in base1/base2, mostly 24 to 27; about 36 ms game and
  render, 3.1 ms for 8-bit to RGB565.
- The 8-bit screen (76800 B) and z-buffer (153600 B) did not fit in
  internal RAM (largest free block 63488 B, about 136 KB free in play):
  both are in PSRAM. No internal-against-PSRAM measurement.
- Free PSRAM in play: 1.26 MB of a 19.9 MB heap (16 MB engine arena).
- FAT open cost: Quake 2 reopened the 184 MB PAK for each file, about
  60 ms per open; a pool of open handles (`--wrap fopen/fclose`) and
  `CONFIG_FATFS_FAST_SEEK_BUFFER_SIZE=1024` took the first level load
  from over 30 s to about 17 s (tanmatsu-quake2
  `components/quake2/port/q2_files.c`). Half-Life's Steam data is loose
  files, about 3000 of them: expect many opens at map load.

Estimate for Half-Life at 400x240 16-bit: 1.25 times the pixels of
Quake 2's 320x240, twice the bytes per pixel, skeletal models: below
Quake 2's 24 to 27 fps, perhaps 12 to 20. Not measured.

### Sound mixer

Xash's mixer is its own (`engine/client/sound/s_mix.c`), not Quake 2's:
no `snd_scaletable`, so ESP32_QUAKE2's silent 8-bit bug (`>> 11` instead
of `>> 3`) does not apply. But the pitch and resample paths take
`double offset_frac, double rate_scale` (`s_mix.c:44-100`) and
`double rate` (`s_mix.c:205`); `channel_t.sample` is a `double`. Half-Life's
11 and 22 kHz sounds go through them at any other output rate. The P4 does
`double` in software (Duke3D's mixer did not keep up): make these
`float` or fixed point before measuring sound on the badge.

### Licence

Xash3D FWGS is GPL-3.0. The HLSDK licence allows free distribution only
and speaks of "the Half-Life 1 engine": it does not mix with the GPL in one
binary. FWGS ships the game code separately. To settle with the human
before a release in the app repository.

## Badge protocol

The tanmatsu MCP server: `badge_claim` with `sd_folders` `/sd/halflife`,
`appfs_install`, `app_start`, `badge_release`. Ask the human before each
badgelink command. The game data on the card is written from the card
reader, not over badgelink (about 900 MB).

## Builds

### Build 1 (3764499, 2026-12-14): first badge build, not yet run

What it is:

- Xash3D FWGS f31b8c3 and hlsdk-portable b562490 as unmodified
  submodules; `components/xash3d/upstream.cmake` copies the parts the
  build compiles into `build/tanmatsu/upstream/` and applies `patches/`.
- The five libraries (ref_soft, filesystem_stdio, menu, server, client)
  are linked in the way upstream's static build (`scripts/waifulib/
  xshlib.py`) does: each one is a static library with a table of its
  exports, merged with `ld -r --whole-archive`, then `objcopy -G
  lib_<name>_exports -R .group`. The result goes into the component's
  archive as an object, so `linker.lf` moves its `.bss` to PSRAM.
- No network: the engine compiles against lwIP's socket headers and runs
  with `-noip -noip6`. Voice chat (Opus) and the MP3/Ogg codecs are
  stubs (`port/hl_voice.c`, `port/hl_codecs.c`). Half-Life's music is MP3,
  so there is no music yet.
- Packages share their file handle on ESP-IDF (patch 0008): newlib has no
  `dup()`, and `XASH_REDUCE_FD` reopens the pak for every file.
- SD mounted with 32 open files (the engine keeps every WAD open).
- `SPIRAM_MALLOC_ALWAYSINTERNAL=128`, as in tanmatsu-quake2.

Sizes: `application.bin` 2,976,080 bytes (46 of 50 AppFS pages).
`.flash.text` 2,266,992, `.flash.rodata` 556,568, `.ext_ram.bss`
6,114,328 (5.83 MiB), `.dram0.bss` 20,824.

### Builds 2 to 7 (2026-12-14): first boots

Each start found the next problem; all on the badge, the human at it from
build 5:

- 1: `FS_LoadProgs: can't find CreateInterface` (export list).
- 2: `Changing directory to /sd/halflife failed: Function not implemented`
  (no current directory in ESP-IDF: `port/hl_cwd.c`).
- 3: engine up (pak, 10 WADs, server, ref_soft, menu), but the menu art
  (`extras.pk3`, Xash3D's own) was missing; 250 ms per failed lookup; no
  frame for 30 s and the stall detector restarted the badge.
- 4: crash in `memcpy` under `mz_inflate`: the ROM's miniz (see Lessons).
- 5: menu at 28 to 45 fps; Training loaded, then a null pointer in
  `VGui_Startup` (client export list missed `InitVGUISupportAPI`).
- 6: t0a0 "level loaded at 17.63 sec", 19.47 MB allocated; stack
  protection fault in `R_EdgeDrawing` on the first frame (stack 256K).
- 7 (stack 512K): the c0a0 tram intro plays, 6 to 17 fps. At the first
  level change: `_Mem_Alloc: out of memory (alloc size 324.16 Kb at
  mod_bmodel.c:3339)`. PSRAM free: 25.86 MB at start, 19.3 to 21 MB in
  the menu, 4.5 to 7 MB in c0a0.

The badge's use in c0a0 matches the host's live heap (20.2 MiB) within
1 MB. Host, c0a0 -> c0a0a: live 20.2 MiB, peak 22.53 MiB during the
change (old level's models stay until the new level is loaded). Patch
0010 frees them first: peak 21.71 MiB, same warnings. Sound cache 1.5 ->
1.0 MB. Build 8 has both.

### Builds 8 and 9 (2026-12-14): level changes

- 8 (patch 0010, sound cache 1 MB): Training plays at 12 to 15 fps
  (2.8 MB PSRAM free). c0a0 loads in 16.2 s. At the change to c0a0a:
  `_Mem_Alloc: out of memory (alloc size 4.00 Mb at sv_save.c:709)`:
  the save-restore buffer is one 4 MB block; the largest free block was
  3.9 MB.
- 9 (patch 0011, save buffer 1 MB): c0a0 -> c0a0a (16.25 s, 15 to 19
  fps) -> c0a0b (20.91 s, 12 to 21 fps) pass. The largest free block
  shrinks at every change: 4.8, 2.75, 1.67 MB; free PSRAM in c0a0b 2.5
  MB. After "level loaded" another 30 s pass at 0 fps before the first
  frames (client precache from the card?): to measure.
- 9, further: c0a0b -> c0a0c fails: `_Mem_Alloc: out of memory (alloc
  size 805.95 Kb at mod_bmodel.c:3952)` (the map's lighting), with 3.1 MB
  free but the largest block 1.7 MB. Fragmentation: each change frees and
  reloads the map (2.65 MB pool in c0a0) and its textures (ref_soft zone
  6.8 MB holds every texture), and long-lived allocations land in between.


### Build 10 (2026-12-14): a heap for each level

- Patch 0012 (engine/common/zone.c): the pools named `^2maps/...` (the
  world model) and, while `world.loading`, the "ref_soft zone" (the world's
  textures) allocate from a second heap, `port/hl_levelheap.c`: a 7 MB
  PSRAM block run by ESP-IDF's `multi_heap`. Each heap falls back to the
  other when it is full. The heartbeat shows its free bytes and largest
  block.
- Host test (a counting stand-in built into libxash.so; c0a0 -> c0a0a ->
  c0a0b -> c0a0c, map c1a0, map c2a1): the level heap is empty at the
  start of every world load; peak 6.23 MB (c0a0b), no failed allocation.
- Unpatched upstream also stops after six maps on the host:
  `GL_AllocTexture: MAX_TEXTURES limit exceeds` at c2a5 after c0a0 to
  c2a1. A texture leak across level changes: to look at.

### Build 10 on the badge (2026-12-14): the whole tram ride

- c0a0 -> c0a0a -> c0a0b -> c0a0c -> c0a0d -> c0a0e -> c1a0: the human
  rode the whole intro. Loads 16.3 to 18.4 s each, then 30 to 40 s at 0 fps
  before the first frame (client precache).
- Frame rate while playing (5 s heartbeat averages): c0a0 6 to 16, c0a0a
  11 to 20, c0a0b 8 to 22, c0a0c 8 to 15 (mostly 8 to 9); median 13.
- The level heap held about 4.4 to 4.9 MB at each level's start; the main
  heap fell to 101 KB free once in c0a0c (largest block 49 KB), and the
  main heap's overflow went to the level heap (its free bytes dropped
  during play and came back).
- With -dev 2 three developer lines covered the top of the picture
  (human). Build 11: -dev 1 and +con_notifytime 0.

### Build 12 (2026-12-14): game code from the SD card

- `valve.ovl` (949,264 bytes, 1,234,400 in memory) in /sd/halflife loads
  in about 3 s at start; app 1,787,392 bytes (28 pages, was 42). Menu 30
  fps, c0a0 6 to 16 fps, c0a0a loads in 16.24 s: the same as with the
  game code in flash.
- PSRAM at start 24.83 MB (build 10: 25.86); in c0a0 the main heap has
  about 1.4 MB free (build 10: 2.4). The level heap's low-water mark during
  the change to c0a0a: 50,896 bytes free of 7 MB, so it cannot shrink.
- Next: memory. Build 10 already fell to 101 KB free in c0a0c.
- Build 12 ended in c0a0c: `_Mem_Alloc: out of memory (alloc size 735.02
  Kb at engine/client/soundlib/snd_wav.c:324)`, main heap largest block
  108 KB.

### Build 13 (2026-12-14): memory for the overlay

- Patch 0014: SEPARATE_BLIT (upstream built the two 256-entry tables but
  its blit still read the 64K-entry ones): `vid` 1 MB -> 656 KB.
- Patch 0015: surface cache 1.25 MB (was 1.87 MB at 400x240; the cvar
  comes too late), max_tents 300, max_particles 2048.
- On the badge: more free than build 10 despite the overlay (c0a0 2.56
  MB main heap free, c0a0a 3.0 MB; c0a0a 16 to 21 fps), but the change to
  c0a0c fails as in build 9: `_Mem_Alloc: out of memory (alloc size
  805.95 Kb at mod_bmodel.c:3952)`. The level heap's low-water mark was
  46 KB; during c0a0b it had only 1.13 MB free (build 10: 2.28): overflow
  from the cut-up main heap (largest block 336 KB with 1.6 MB free) went
  into it and stayed.
- Host, every allocation of 128 KB or more from c0a0 to c0a0c (pool,
  count, largest, average life): FileSystem Pool 54, 2.2 MB (c0a0a.bsp
  read whole), 0.12 s; SoundLib Pool 14, 823 KB, 0.67 s; Client Edicts
  Zone one per level, 1.45 MB; maps 4 to 7 per level, 806 KB; models up
  to 277 KB, one level (patch 0010 frees them all at a change). Studio
  model skins are not freed with their model (ref/soft/r_context.c:72,
  Mod_StudioUnloadTextures commented out): maybe the MAX_TEXTURES leak.
- Next: give each lifetime its own place. Everything of one level (world,
  models and their skins, client edicts, the BSP read buffer) in the level
  heap, which is empty at every change; whole-file read buffers in a
  scratch heap; the main heap only for what lives for the whole game.


### Build 14 (00f1730, 2026-12-14): heaps by lifetime

- Patch 0012 (replaced): zone.c picks a heap per pool. Level heap (11 MB):
  every model's pool (`^2<name>^7`: world, studio, sprite), ref_soft's
  pool while a model loads (its textures), blocks of 64 KB and more of the
  Client Edicts Zone, and whole files read while a model loads. Sound heap
  (2 MB): SoundLib Pool and the other whole files. A full heap falls back
  to the main heap, a full main heap to the sound heap, then the level heap.
  `port/hl_arenas.c` (was hl_levelheap.c); the heartbeat shows both.
- Patch 0016: `mod_loading` (count of running model loaders, model.c);
  "FileSystem Files", a pool of its own for FS_LoadFile; ref_soft frees a
  studio model's skins with the model (upstream had it commented out).
- Patch 0017: texture names 128 bytes (1024 of them), surface cache 1 MB.
- Host, c0a0 to c2a5 (9 maps): after each level change only the client
  entity array (1.42 MB on the host) is left in the level heap; level heap
  peak 11.85 MB (12.6 at c2a5), sound heap 3.03 MB (no 1 MB sound cache
  limit there). No MAX_TEXTURES overflow at c2a5 now.
- `HISTORY_MAX=16` was already set (cl_entity_t 1656 bytes, not 3000).

### Builds 14 and 15 on the badge (2026-12-14)

- Build 14 (faster reads): level loads 3 times faster. c0a0b: level loaded
  at 6.68 s, client connected at 16.04 s (build 12: 23.09 s, 35.87 s);
  reads at about 2.2 MB/s. Ran out at c0a0c: `_Mem_Alloc: out of memory
  (alloc size 797.42 Kb at .../snd_wav.c:324)`: a WAV took its size three
  times (file buffer, loader copy, SoundPack copy), two at once.
- Build 15 (patch 0018, WAV kept in its file buffer; patch 0019, memlist
  after each connect): the whole tram ride, c0a0 to c1a0, no out of memory.
  Level loaded at 5.2 to 7.2 s, client connected at 7.1 to 16.3 s, 8 to 23
  fps. The human: "sounding great so far". Saving from the menu in c1a0
  stopped the engine: `_Mem_Alloc: out of memory (alloc size 1,024 Kb at
  filesystem/io.c:1100)`, FS_FileCopy's buffer.
- memlist in c1a0: 141 pools, 17.35 MB. ref_soft zone 8.0 MB (textures as
  16-bit pixels, plus the 1 MB surface cache), maps/c1a0.bsp 2.5 MB, Client
  Edicts Zone 1.5 MB, FileSystem Files 0.9 MB, Server Edicts 0.8 MB, Client
  Static Pool 0.8 MB, model pools 4.2 MB in all (with the map).
- Build 16 (patch 0020): FILE_COPY_SIZE 64 KB (FS_FileCopy copies in
  chunks). Not yet on the badge.

### Builds 17 and 18 (2026-12-14): unattended save test, aligned DMA

- Unattended test: `/sd/halflife/valve/joystick.cfg` (valve.rc execs it,
  the pak has none) loads c1a0, `save quick`, loads c2a1, `load quick`,
  quits. Emptied after each run (no delete tool). Builds 17 and 18 pass:
  the save fix of build 16 holds, Host_Main returns 0.
- Build 17 (patch 0021): c1a0 screenshot from the badge looks right.
  c2a1 at about 8 fps, its level heap full (55 KB free), main 1.47 MB free.
- Build 18: the human: "DMA only works in 128 byte blocks". FATFS copies
  the head of a read up to the next sector boundary from its own buffer,
  then DMAs whole sectors to destination + head: that address must be on
  128 bytes, not the destination. The read wrapper now checks buf + head.
  Same script: 37.5 MB read in 5.7 s (6.6 MB/s), build 17: 16.6 s (2.3
  MB/s). Loading the save: level loaded at 4.42 s (6.62), client connected
  at 2.53 s (9.41). c2a1 client connected at 16.5 s with about 1 s of reads:
  the rest is CPU.

### Builds 19 and 20 (2026-12-14): profiling the c2a1 load

- Build 19 (ddb9b17): tpk_profiler on the engine task when
  /sd/halflife/profile.on is not empty; profile.bin on leaving.
  tools/profile_ovl.py resolves against the app and valve.ovl.elf.
  Unattended c2a1 run: level loaded 6.19 s, client connected 13.68 s.
  In the first 20 s, 30% of samples were CL_ParseClientData's
  dropped-frame loop (cl_parse.c:1023-1025): after a connect the gap
  between sequences is millions, each step a double compare in ROM.
  In play, TriTexCoord2f in double took about 8%.
- Build 20 (5424660, patch 0022): the loop starts at most
  CL_UPDATE_BACKUP sequences back (same result); TriTexCoord2f in float
  (XASH_SOFT_FLOAT_TEXCOORD). Same run: level loaded 6.20 s, client
  connected 5.34 s (13.68), about 8 fps in c2a1. The ROM samples left
  (17%) are spread: SinCos, vsnprintf, the mixer, Mod_FindModelOrigin,
  FS_Search_PAK, each 1-2%.

### Builds 21 to 23 (2026-12-14): faster lookups at load

c2a1, unattended (map c2a1 from the menu), level loaded + client connected:

| Build | Change | Level loaded | Client connected |
|---|---|---|---|
| 19 | profiler | 6.19 s | 13.68 s |
| 20 | dropped-frame loop, TriAPI float (0022) | 6.20 s | 5.34 s |
| 21 | FAT case-insensitive, origin table (0023) | 4.73 s | 4.36 s |
| 22 | PAK search by literal prefix (0024) | 4.57 s | 3.86 s |
| 23 | open/stat counters | 7.76 s (?) | 3.98 s |

- 21: the engine took the FAT card for case-sensitive, so each lookup of
  a file only in the PAK listed the folder again. Mod_FindModelOrigin
  parsed all entities per submodel; the one-pass table gives the same
  origins for 6596 submodels on 72 maps (host).
- 22: the image loader's FS_Search("name.*") ran matchpattern on all
  4247 PAK entries and their folders; the prefix filter returns the same
  lists (host, 9 maps, 15 patterns with results).
- 23: a load does only 57 opens (165 ms), but 3792 stat calls (685 ms),
  nearly all for files that are only in the PAK. Level loaded 7.76 s in
  this one run, against 4.57 s the run before: not explained yet.
- The rest of the load: about 3 s waiting on the card (16.6 MB), the
  rest CPU spread thin (texture upload, studio skins, surfaces).

### Builds 24 and 25 (2026-12-14): a cache of missing paths

- 24: stat() remembers paths it found missing (64-bit path hashes, 8192
  slots), emptied by every call that can create a file (open with
  O_CREAT/O_WRONLY/O_RDWR, fopen with w/a/+, mkdir, rename). Only 648 of
  6400 stats were repeats: each resource is looked up once.
- 25: a path below a folder known to be missing is missing too
  (valve/models, valve/sound: only the PAK has them). Unattended
  save/load test: stats on the card 8228 (1353 ms) in build 24, 2039
  (376 ms) in build 25 up to the same point; save and load work; c1a0
  from the save: level loaded 3.53 s, client connected 1.34 s.
- A screenshot in c2a1 fails: "Image_SavePNG: deflateInit failed", most
  likely no memory for deflate's state there. c1a0's worked (build 17).

### Builds 26 to 29 (2026-12-14): play profile, float maths, blit on core 1

Unattended play profiles in c2a1 (`joystick.cfg`: `map c2a1`, 800 frames,
then quit). Shares of all samples on the engine's core, so they compare
across runs even though the frame time is noisy (monsters move).

| Build | Change | D_DrawSpans16 | ROM (soft double) | R_BlitScreen | memcpy |
|---|---|---|---|---|---|
| 25 | - | 13.4% | 11.9% | 7.9% | |
| 26 | hlsdk: `sin`, `cos`, `sqrt` and others as float (`port/hl_float_math.h`) | 14.5% | 10.0% | 8.3% | |
| 27 | engine: `SinCos` and mathlib trig as float (patch 0025) | 14.5% | 5.4% | 8.2% | 1.0% |
| 29 | picture converted and presented on core 1 (patch 0026) | 14.8% | 6.0% | gone | 3.7% |

- Build 27: the overlay calls no double maths function any more (checked by
  address). What is left in ROM comes from the engine: `R_RecursiveWorldNode`,
  `MSG_InitExt`, `R_EmitEdge`, `R_PolysetCalcGradients`.
- Build 28/29: `R_BlitScreen` hands the picture to `R_BlitScreenHook`
  (`port/hl_vid.c`): a 192 KB memcpy into a staging buffer, then a task on
  core 1 converts it to RGB565 and presents it. Net about 5.5% of the
  engine core. fps in the same windows of the run: 9.0-9.2 became 9.3-9.7.
  It costs 192 KB of PSRAM: about 600 KB is left in c2a1.
- Build 28 did not start at all: see the lesson about AppFS and stale cache
  lines. Build 29 adds the fix (`main/entry.c`).

### Builds 30 to 34 (2026-12-14): big maps, and saves that survive a rebuild

- Memory run over the 16 biggest maps (build 29; `joystick.cfg` with
  `map <name>` and 200 frames each): c1a1f to c1a0b load, the level heap is
  full on the c1a1 and c1a2 maps (largest free block 528 bytes) and PSRAM
  falls to 95-250 KB. c5a1 then failed to read its 2.62 MB map file.
- Builds 30 and 31 dump the level heap when a big block does not fit, by
  pool and allocation site (zone.c's block headers; patch 0027 exports the
  pool names). At c5a1: 9.9 MB free in pieces, cut by 53 small blocks of
  HUD and effect sprites (live for the whole game, loaded as models into
  the level heap) and by the client's 1.5 MB entity array, made again for
  every level.
- Build 32: sprites stay out of the level heap (patch 0028), and the level
  heap starts with a fixed 1500 KB slot for the entity array
  (port/hl_arenas.c). c5a1's map file then loads; c5a1 runs out later, on
  a 256 KB sky texture with 510 KB of PSRAM free: the big maps need less
  memory overall, still open.
- Build 33: the dump is sorted by size and also walks the main PSRAM heap.
- Build 34: every save from an older build crashed on load (store access
  fault in `CAmbientGeneric::RampThink`). The static engine saves think,
  touch, use and blocked functions as `ofs:<offset from GameInit>`. Now
  `link_overlay.py` appends a table of the server's 1576 callback functions
  (address, FNV-1a of the mangled name) to `valve.ovl`, and patch 0029
  routes the engine's lookups to it: a save keeps `hl:<hash>`. On the
  badge a fresh save loads; a save from before build 34 loads with its
  entities' functions dropped and the game then hung (the P4 stuck before
  an app ran, JTAG could not recover it). Saves before build 34 are lost.
- Build 34 playtest (human, 2026-12-14): New Game on Medium, the whole
  tram ride to c1a0 with each level loaded in 2.8-4.0 s (16-21 s on the
  first ride, build 9). The autosave in front of the door, a save in c1a0
  and its load all work; a level change c1a0 to c1a0d and back too. One or
  two light-blue flashes of the panel during play (a DPI underrun, not yet
  looked at).

### Builds 35 to 38 (2026-12-14): big levels, a clean quit, music

- Memory run of build 34 (c1a1, c1a2, c1a2b, c1a0c, c5a1): all five load,
  the level heap overflows into the main heap on each. The dump at
  c1a2b, level heap: world texture indices (`r_image.c:80`) 1.83 MB,
  face bevels (`mod_bmodel.c:1857`, 7917 blocks) 1.18 MB, `mextrasurf_t`
  1.18 MB, `msurface_t` 737 KB, coloured light data 622 KB. Main heap:
  5 MB not from zone.c (game code `new` 1.2 MB measured on the PC with an
  LD_PRELOAD tracker, panel framebuffers 1.5 MB, the two 400x240 pictures
  384 KB, staging 192 KB, sector cache 256 KB), surface cache 1.08 MB,
  server edicts 737 KB, temp entities 512 KB.
- Build 35 (patch 0030): face bevels made on the first trace that needs
  them. Build 36 (patch 0031): `mextrasurf_t` without the GL-only fields.
- Build 35's run finished all five levels and then hung in the restart to
  the launcher: both cores at `regi2c_ctrl_read_reg_mask` (called from
  `pmu_sleep_disable_regdma_backup`), JTAG could halt but not recover; the
  human power-cycled. The quit after the old save (build 34) was the same
  hang, not the save. Build 36 stops the core-1 picture task before the
  restart (`hl_vid_stop`); build 38's quit went to the launcher.
- Build 37: the heartbeat logged the largest free block of four heaps every
  5 s, a walk under the heap lock with interrupts off; the human saw one
  to three light-blue flashes per session. Now only O(1) counters.
- Build 38: MP3 through dr_mp3 (port/hl_codecs.c). On the PC it decodes
  the tracks right. On the badge `music media/Half-Life01.mp3` gave no
  error, but the microphone heard no more than the room: not yet heard by
  the human.
- Release prep (57c1f4d): metadata, icons, a CI workflow that packs
  halflife.bin, valve.ovl and the SDK licence; the human chose to bundle
  valve.ovl as an asset of the app repository package.

### Builds 39 and 40 (2026-12-14): Opposing Force and Blue Shift

- Build 39: hlsdk-portable's `opfor` and `bshift` branches as submodules,
  with our two hlsdk patches (both apply unchanged). Each game links into
  its own overlay: valve.ovl 956,552 bytes (1,229,072 in memory),
  bshift.ovl 962,464 (1,234,896), gearbox.ovl 1,232,912 (1,524,000). The
  area grows to 1536 KB; what a game leaves of it goes to the PSRAM heap
  (`heap_caps_add_region_with_caps`), so Half-Life keeps its memory.
  `tools/gen-game-lists.py` makes the branches' source and export lists
  from master's: same output as master's own lists, apart from entities
  inside `#if 0`.
- A game picker at start when more than one game is on the card; the last
  pick in `/halflife/game.txt`. The engine's change game ends in `execv`:
  it writes `/halflife/nextgame.txt` and calls `esp_restart()`, which boots
  the same app (the launcher's boot selection stays in RTC memory).
- CI had never run: the workflow listened to `main`, the branch is
  `master`. First run green (reuse and build).
- PC tests (i386, offscreen): stale PC binaries (engine and renderer from
  different patch levels) gave `D_SCAlloc: bad cache size 0`; a client built
  without `HISTORY_MAX=16` crashed in `Mod_StudioExtradata` (of3a4). With
  matching builds all 43 Opposing Force maps and all 37 Blue Shift maps
  load.
- Build 40 (patch 0032): 1536 texture slots, not 1024. Opposing Force's
  of1a1 stopped at "MAX_TEXTURES limit exceeds". Fresh start per map:
  Opposing Force 945 to 1108, Blue Shift 607 to 1017. Slots stay taken
  across level changes: 1265 after all 43 Opposing Force maps. +114 KB PSRAM.

### Builds 41 to 43 (2026-12-15): the blit without a copy, Opposing Force memory

- Build 41 (patch 0033): the blit task converts straight from the engine's
  frame (`vid.buffer`), not from a staging copy. `R_BeginFrame` waits until
  the task has read the last frame before the engine draws over it.
- Build 42: the hot renderer files (`r_scan.c`, `r_polyse.c`, `r_edge.c`
  and six more) at `-O2`. Frame rate of 41 and 42 not measured yet.
- Build 42 on the badge, Opposing Force (unattended, nextgame=gearbox): the
  picker choice and gearbox.ovl work (48,768 bytes of the area back to the
  heap). of1a1 then stopped: "_Mem_Alloc: out of memory (alloc size
  602.62 Kb at mod_studio.c:1252)", the copy of a model with its own skins.
  The level heap had 2 MB free, but its biggest free block was 634 KB and
  then less; the main heap had 5 MB free in pieces. ref_soft makes each
  texture's 16-bit pixels in the level heap, makes the 8-bit indexes next
  to them, then frees the pixels: a hole beside every texture.
- Tried and dropped: skins that borrow the model's own 8-bit texels (534
  skins, 5.4 MB on of1a1). `Mod_MaybeTruncateStudioTextureData` cuts the
  texels off the model after the load (low memory mode): crash in
  `R_PolysetFillSpans8` on the PC.
- Build 43 (patch 0034, `XASH_SOFT_PIXEL_POOL`): the 16-bit pixels come
  from a pool of their own ("ref_soft pixels"), in the main heap. The level
  heap then holds only what stays.
- Build 43 on the badge: worse. of1a1 stopped at "_Mem_Alloc: out of
  memory (alloc size 64 Kb at r_image.c:521)": now the main heap was full.
  The shutdown after that error crashed in `GL_DeleteTexture` (a model
  freed with a texture half made); the next start showed the crash record.
  The total was the problem, not only the pieces.
- PC with the badge's defines (`scout/xash3d-fwgs/build-h32b`): of1a1 holds
  30.95 MB. Skins and sprites 7.5 MB (r_image.c:83, 852 images, 9 KB on
  average), sound files 4.7 MB (1 MB on the badge, the cache limit), model
  geometry 4.2 MB, the surface cache 1.5 MB, client entities 1.45 MB.
- A counter in `GL_Bind`: in its first 3000 frames of1a1 draws 25 of its
  634 studio skins (153 KB of 5.7 MB). A level precaches every model it
  may need (all weapons, all characters).
- Build 44 (patch 0035, `XASH_SOFT_LAZY_SKINS`): a studio skin keeps its
  name, size, flags and the offset of its texels in the model file;
  `GL_Bind` reads them from the file the first time the skin is drawn. Only
  for models read whole (a `*T.mdl` file's skins are copied in), not for
  skins recoloured in place. PC: of1a1 30.95 to 25.64 MB. c1a0 with a
  pistol: same skin as before, the draw animation a frame or two behind
  (the first draw reads the file).
- Build 44 on the badge: of1a1 loads ("level loaded at 6.62 sec"), then
  "_Mem_Alloc: out of memory (alloc size 52.71 Kb at io.c:53)" two seconds
  later, a sound file. Free then: main PSRAM 916 KB, level heap 360 KB,
  sound heap 587 KB, none in a piece of 52 KB. A clean exit to the launcher
  this time. Live: level heap 9.3 MB (world texture indexes 1.4 MB at
  r_image.c:175, sprite frames 1.0 MB at r_image.c:83, the map's lumps),
  main heap 8.1 MB (3.6 MB outside the zone: panel framebuffers, pictures,
  the overlay area; the surface cache 1.08 MB; server edicts 737 KB; temp
  entities 512 KB). The PC heap tracer finds no big allocation in the
  game code.
- Build 45 (patch 0036, `XASH_SOFT_LAZY_SPRITES`): the frames of Half-Life
  sprites, the same way. The engine's sprite loader passes each frame's
  offset in the file (`GL_LoadTextureLazy`, new at the end of
  `ref_interface_t`); the renderer reads the header, installs the palette
  as `Mod_SpriteLoadTextures` does, and reads the frame. Hooks in
  `GL_Bind`, `R_TexturePixels` and `R_DrawStretchPic`. of1a1 loads 218
  sprite frames (1.58 MB), 46 of them HUD (973 KB: nine 64 KB night-vision
  frames, a CTF HUD). PC: of1a1 25.64 to 23.95 MB; the Half-Life HUD
  draws the same pixels as without it.
- Build 45 on the badge: of1a1 loads in 6.46 s; free after the load:
  PSRAM 1.4 MB, level heap 900 KB, sound heap 587 KB (build 44: 916, 360,
  587 KB). Then "_Mem_AllocPool: out of memory" for a sprite's pool: the
  zone's table of pools grew by one entry with a realloc for every new
  pool. At 219 pools (about 100 bytes each, 22 KB) it found no piece that
  size, and every growth had left a hole.
- Build 46 (patch 0037, `XASH_POOLCHAIN_MIN=512`): room for 512 pools at
  the first pool, doubled when full.

### Builds 47 to 55 (2026-12-15): Opposing Force and Blue Shift play three levels each

Unattended runs of of1a1, of4a2 and of3a4 (joystick.cfg script), one
claim per run, the app removed from AppFS after each.

| Build | Change | Result on the badge |
|---|---|---|
| 47 | sky loaded as level data (0038) | of1a1 plays 10 to 11.5 fps; a 324 KB speech file finds no room 20 s in |
| 48 | view and player weapon models loaded at first use (0039; of1a1 23.95 to 22.26 MB on the PC) | of1a1 passes (5.33 s, 11 fps); of4a2 cannot copy scientist.mdl (713 KB) |
| 49 | a studio model keeps its file buffer as its data (0040) | of4a2 loads (5.61 s); its fifth sky face (256 KB RGBA) finds no room |
| 50 | image heap 1 MB for ImageLib (0041), level heap 10 MB | of4a2 fails earlier: 395 KB world block; image heap peak only 270 KB |
| 51 | image 384 KB, sound 1.75 MB, level 10.875 MB | sky face finds no room in 324 KB free: ImageLib's work buffer stays |
| 52 | that buffer freed with each picture (0042); image 512 KB | the sky face's TGA file (192 KB) finds no room in the level heap |
| 53 | files read for a picture go to the image heap (0043); image 768 KB, sound 1.5 MB, level 10.75 MB | the fifth face's 16-bit pixels (128 KB) find no room |
| 54 | sky faces at half size, 128x128 (0044); 0038's sky test fixed | of1a1 11 fps, of4a2 14 fps, of3a4 17 fps, clean quit |

- Two runs were lost to the test procedure, not the code: the app reads
  `nextgame.txt` once and deletes it, and an overlay of an older build
  is refused ("made for app ..."). Every run uploads both again.
- Patch 0038 tested `FBitSet( flags, TF_SKY )`. TF_SKY is three bits and
  FBitSet is true for any one, so every TF_NOMIPMAP texture (fonts, HUD)
  counted as sky; with 0044 the PC drew every font as garbage. Both test
  TF_SKYSIDE now.
- The sky at half size is not yet checked by eye: no PC screenshot showed
  the sky. Question for the human: does the sky of c1a0 or of1a1 look
  right?
- Blue Shift, build 54: ba_tram1 stopped after its load with
  `_Mem_Alloc: pool == NULL` (mod_bmodel.c:1933): patch 0030's lazy face
  bevels used the model's pool, and inline models (*1: the tram) have
  none. Build 55 (patch 0045) uses the world's pool for them: ba_tram1
  11 to 13 fps, ba_power1 9 fps, ba_canal1 8 to 11 fps, clean quit.
- Half-Life's own big levels on build 55 (c1a1, c1a2, c1a2b, c1a0c,
  c5a1): all load in 2.8 to 3.4 s, clean quit. The heap sizes of builds
  50 to 53 did not break them.
- Free memory after of1a1's load (build 54): main 1.36 MB, level 285 KB,
  sound 598 KB, image 767 KB. The level heap's least was 1232 bytes during
  of4a2: it is still the tightest.

### Builds 56 and 57 (2026-12-15): the biggest maps, one after another

- PC scan of all 230 maps (scout/runopb/scan, one process a map, heap
  tracer): the single-player peak is Opposing Force's of4a3, 27.3 MB, then
  of4a2, 27.0 MB (passes on the badge). Half-Life's highest is c2a5e, 21.9 MB;
  Blue Shift's is ba_power1, 22.6 MB. The biggest BSP files: c1a1f 3.37 MB,
  of4a3 3.05 MB.
- Build 55 on the badge, the five biggest Opposing Force maps in a row:
  of4a3, of4a4, of2a5 and of6a3 load (5.0 to 6.0 s, 6 to 15 fps). of5a2,
  after of6a3, did not: its BSP file (2.37 MB) found no room in 8 MB free,
  largest piece 1.77 MB. The old map's sky faces were still in the level heap
  (the renderer freed them only after the next sky; found on the PC with
  name prints). Build 56 (patch 0046) frees the sky in Mod_LoadWorld:
  of5a2 then loads.
- Build 56: of4a3 after of4a2 ran out of memory for cleansuit_scientist.mdl
  (543 KB): level heap full with of4a3 itself, main and sound heaps short.
  The image heap had 716 KB free. Build 57 (patch 0047) tries it last.
- Build 57 on the badge (2026-12-15, office, not through a hub): of6a3,
  of5a2, of4a2, of4a3, of3a5 in a row all load (4.7 to 5.6 s) and play at
  8 to 17 fps, clean quit. Thinnest in of4a3: main 462 KB free, level 151 KB,
  image 550 KB (least 80 KB), sound 590 KB.
- To make room in AppFS the human allowed the delete of com.annejan.keen v1
  (2273K). The human asks for about 25% volume in tests (office): the
  scripts set game volume 0.15 with the speaker at its 50% default.
- Next if 57 is still short: the surface cache (1 MB, r_surf.c:1203) down
  to 768 KB, or fewer temp entities (300 now, 1724 bytes each).

### Release 0.1.0 (2026-12-15)

- CI: the reuse job failed since build 40 with `--include-submodules`
  (mbedtls inside the engine has no REUSE headers); plain `reuse lint`
  passes. Fixed in 80e6cf2.
- Local release build tested with the game code only in
  `/sd/apps/com.annejan.halflife/` (Opposing Force of1a1, 5.10 s, clean quit).
- Tag v0.1.0 (2c25f7c), CI release with halflife-tanmatsu.bin, the three
  .ovl files and com.annejan.halflife.zip. The human played the CI build:
  "This went perfect . . good enough for a 0.1.0 release".
- App repository pull request #312 (branch halflife-0.1.0 of the fork, from
  a worktree; the shared checkout was on another session's branch). Merged on
  2026-12-15 at 15:05 UTC (eed3b2f).
- Answers: the human allowed the deletes of com.annejan.keen v1 for room;
  release without extras.pk3 (it is Xash3D FWGS's own file, not game data);
  the licence route (game code as .ovl assets under LicenseRef-HLSDK) is fine.

### Build 58 (2026-12-16): are the light-blue blinks gone?

- Debug builds time every refresh restart of the panel (`main/refresh_watch.c`,
  a linker wrap of `dw_gdma_channel_enable_ctrl`). One refresh is 16677 us, of
  which 944 us are blank; a restart more than 900 us late counts as a blink
  and is logged with the task, pc and ra that kept interrupts off.
- Unattended run on the badge, 97 s: c1a0 loaded and played, save, load, c2a1
  loaded and played. 5660 refreshes, 0 more than 300 us late, longest
  16761 us, 0 blinks. So the heartbeat fix of build 37 holds in this run; no
  human report of a blink since then.
- Limits: the watch has not been tested on a blink made on purpose. It does
  not see a refresh that starts on time and then starves on PSRAM (the driver
  prints "underrun happens" on the console; the run's console filter did not
  include that text). Level changes, Opposing Force and Blue Shift not run.
- Speed in the same run: c1a0 11 to 16 fps, c2a1 7 to 12 fps.
- The speaker starts at 100 % (`tpk_audio.c`, `volume = 100`), not at 50 % as
  assumed before. Debug builds read `/sd/halflife/volume.txt` (0-100).

### Build 59 (2026-12-16): wall spans on both cores

- Patch 0048 and `port/hl_spans.c`: `D_SolidSurf` queues a surface's span
  list (colour and depth) with its gradients. A task on core 1 (`hl-spans`,
  priority 3) draws the lists while core 0 prepares the next surface; core 0
  helps at the end of `D_DrawSurfaces`. The queue (64 jobs, 5.4 KB) is in
  internal RAM with `DRAM_ATTR`: `linker.lf` puts the renderer's .bss in PSRAM.
- The surface cache waits before it writes over pixels that a queued list
  still reads.
- PC check: the engine draws as upstream does, and `HL_SPANS_CHECK` draws each
  queued list again, late, and compares. Seven maps (c1a0, c2a1, c0a0, c1a2,
  of1a1, of4a2, of2a5) with a moving camera: 420,000 lists, 583 million
  pixels, 0 differences. Control: without the cache wait, 586 bad spans.
  Two threads (20,000 random frames): 0 bad frames.
- Badge, same unattended script as build 58, one run each: c1a0 13.8 to
  15.0 fps, c2a1 9.5 to 10.5 fps. The frame rate differs from run to run
  (monsters move), so about 8 to 10 %, not exact. Clean quit, 0 late refreshes.

### Build 60 (2026-12-16): the blinks at big level loads

- Build 59 with Opposing Force (unattended, about 100 s: of1a1, save, load,
  of4a2) had 6 late refreshes of 18 to 32 ms, two at each level load. The
  watch named `heap_caps_walk`: `dump_arena` in `port/hl_arenas.c`, our list
  of what fills the level heap (build 33), walks the main PSRAM heap with
  interrupts off. Version 0.1.0 has it too: its log is off, the walk is not.
- Build 60 makes the dump a build option (`HL_ARENA_DUMP`), off. The same run:
  0 late refreshes, longest 16771 us, clean quit.
- This also shows that the watch catches a real late refresh (open since
  build 58), and that the "blinks are gone" of build 58 held for Half-Life's
  small levels only.
- Speed: of1a1 9 to 12.5 fps, of4a2 11 to 15 fps.
- Blue Shift (unattended, build 60, about 100 s: ba_tram1, save, load,
  ba_canal1): 0 late refreshes, clean quit; ba_tram1 12 to 14 fps (20 in the
  last window after the load), ba_canal1 7 to 12 fps.
- Still to do before a release: the release build on the badge, played by the
  human.

### 0.1.1 test build (2026-12-16)

- `master` pushed up to 2bd672a with the human's yes; CI passes.
- Local release build of 2bd672a (halflife.bin sha256 c2d105b1..., 1698704
  bytes) and its three .ovl files put in `/sd/apps/com.annejan.halflife/` in
  place of 0.1.0, and the app installed in AppFS. `metadata.json` still says
  0.1.0. The 0.1.0 files from the card are kept in
  `build/release-0.1.0/from-card/` (not committed).
- Silent unattended start of the release build: Opposing Force of1a1, save,
  load, save, clean quit. No console in a release build, so no check for
  late refreshes and no frame rate. Half-Life and Blue Shift were not started.
- The unattended scripts of earlier builds set `volume` and `MP3Volume` to
  0.15, and the engine saved that in the config.cfg of all three games. The
  human's own values are not known. Next scripts: restore config.cfg after
  the run, as done this time.
- Version 0.1.1 (revision 2) tagged on the human's word before a play-through
  by hand: asked whether to publish now or after they had played, they
  answered "yes", after "push and tag all of it" through the broker.
- Released: tag v0.1.1 (dd04d38), CI passes, GitHub release with the app, the
  three .ovl files and com.annejan.halflife.zip.
- The CI build is on the badge: every file compared byte for byte in
  `/sd/apps/com.annejan.halflife/`, and installed in AppFS (revision 2).
  Silent unattended Blue Shift run: ba_tram1, save, load, save, clean quit.
- Next: the human plays the CI build, then the app repository pull request
  (ask first; upstream still has 0.1.0, revision 1).

### After 0.1.1: no letter keys (2026-12-16)

- The human played the CI build of 0.1.1 by hand: "e didn't work .. also
  wasd didn't walk .. arrows did". Also in 0.1.0.
- Cause: Steam's `valve.rc` has `//exec default.cfg` (commented out) since the
  25th anniversary update, and `tools/make-pak.py` leaves config.cfg out. So
  only the engine's built-in keys were there: arrows, Space, Ctrl (fire).
  Opposing Force and Blue Shift have the same. The PC runs with a pak had
  it too, but the tests never pressed a key.
- For 0.1.0 and 0.1.1: Configuration, Controls, "Use defaults". After that the
  human got to the HEV suit.
- Fix: patch 0049. When no letter has a key after config.cfg, the engine takes
  `gfx/shell/kb_def.lst`, as "Use defaults" does; other keys stay.
- PC: all three games with no config.cfg and with the config.cfg of the old
  version get `e` as +use; a second start changes nothing; a config with
  one letter of the player's own stays as it is. Release build: rc=0. Not on
  the badge yet.
- Second fire had no key either, also after "Use defaults": the parser reads
  the end of `"\\"` in kb_def.lst as an escaped quote. The key is now named
  BACKSLASH in config.cfg. PC: bound in all three games and still there after
  a restart. The menu's own "Use defaults" has the same fix, not tried yet.
  A player who chose "Use defaults" in 0.1.1 must choose it once more.
- The human, after playing 0.1.1 past the HEV suit: "This was fun !!", and
  asked about blinks and wrong walls: "it all played perfectly".
- Plan, with the human's yes: the 0.1.2 build on the badge, the human checks
  the keys, then tag v0.1.2 and the app repository pull request (0.1.0 to
  0.1.2, revision 3).
- The game's own default volume is 0.7 (the tests left 0.15).

### The stop in Opposing Force (2026-12-16, 0.1.2 candidate)

- The human: "I think I had a crash in Opposing Force". engine.log: new game,
  of0a0, level change to of1a1, about 3 minutes of play, then
  `_Mem_Alloc: out of memory (alloc size 1.00 Mb at sv_save.c:711)` and a
  shutdown to the launcher. No save was left (the shutdown clears them).
- Cause: SAVE_HEAPSIZE, one block for each save, autosave and level change,
  was 1 MB. After of1a1's load the main heap has 1.58 MB free in pieces. The
  scripted runs saved soon after a load and passed. 0.1.0 and 0.1.1 have it.
- PC: one save in each of 229 levels (valve_rocket_frenzy does not save).
  Biggest buffer 247 KB (valve disposal), then 240 KB (ba_teleport2); of1a1
  159 KB. Now 512 KB, which also fits in the image heap: 767 KB free in play.
- Badge, debug build, unattended, the human's route: of0a0, of1a1, 16
  weapons drawn, two saves about 4 minutes in, of1a2, save, of1a3, save,
  load, clean quit. The old build's stop was not reproduced first, so the
  proof is the human's next play of the same level.
- The human played that build by hand: new game in Opposing Force with WASD
  and E at once, past the place of the stop, save and load all fine; the
  Half-Life keys after "Use defaults" tested too. Release 0.1.2 follows.
- `changelevel2` from a script leaves the player outside the level: every
  entity is then "visible", over the limit of 128 ("Too many entities in
  visible packet list"), and the game runs at 4 fps. The human's log has
  none of these.

### Release 0.1.2 (2026-12-16)

- Docker Hub refused GitHub's runners for over half an hour ("429 Too Many
  Requests" at the token request). CI now takes the ESP-IDF image from
  mirror.gcr.io (same digest) and reuse from PyPI (957f568).
- Tag v0.1.2 (957f568), CI release with the app, the .ovl files and the zip.
  The CI build on the badge: every file compared byte for byte; a silent
  unattended run (of0a0, of1a1, save, load, save) quits cleanly.
- The human, on Blue Shift with the local 0.1.2 build: "it plays great".
- App repository pull request #320 (branch halflife-0.1.2 of the fork), 0.1.0
  to 0.1.2, revision 3.

### Build 63 (2026-12-16): flickering lamps, wall pictures and fades

- Profile of build 62 (debug build, unattended, 60 s each). `ba_canal1`:
  `R_DrawSurfaceBlockIdx_mip0` 12.9 %, a full-screen fade 6 to 7 %, the rest
  spread over many small functions. `c2a1`: nothing above 5.2 %.
- Counted on the PC at 400x240 with the 1 MB cache: the walls of a flickering
  lamp were drawn again one frame after each light change, with the same light.
  Skipping that saves about a third of the drawn wall pixels in `ba_canal1`
  and about 45 % in `of1a1` (patch 0050).
- That second drawing had hidden an upstream fault: a wall was not redrawn
  when an old bullet hole was taken off it. Patch 0050 fixes it.
- Wall pictures use a lit palette of 16 KB in internal RAM (0051); screen fades
  use a table of 1024 blends (0052).
- PC check, old and new drawing side by side: 0 different pixels in eleven levels
  of the three games. `of4a2` ran but drew too few walls to print a count.
- Badge, same script as build 62, one run each, 0 late refreshes:

  | Level | Standing still | Turning |
  |---|---|---|
  | ba_canal1 | 8.5 to 9.9 fps | 11.1 to 12.0 fps |
  | of1a1, 200 and 400 frames | 16 to 15 s | 24 to 21 s |
  | c2a1 | 10.8 to 10.7 fps | 14.6 to 14.7 fps |

  `c2a1` has no flickering lamps in view and gains nothing.
- The profile of `ba_canal1` is flat now: the biggest part is 7 %. What is
  left to try is moving whole jobs (sound mixing) to core 1.
- Not yet: save and load, and a play by the human, with this build.

### Build 64 (2026-12-16): music on core 1, busy files at -O2

- Music is decoded ahead by a task on core 1 (`hl-music`, `hl_codecs.c`) into
  a ring of 8192 frames. The engine decodes itself only when the ring is empty.
- All files in a PAK share one file handle in the engine. The task opens the
  PAK itself; `hl_fsfile.c` finds where the song is in it.
- The files that the profile names are built at -O2 (`engine_hot_files`,
  `ref_hot_files`); the rest stays at -Os. The app is 1885184 bytes.
- PC check: the same samples as the plain decoder for 8 songs (44 million
  frames), also with random seeks; address and thread checks clean.
- Badge: 99.7 % of the music frames came from the task. No sound gaps in play,
  only while a level loads or the game quits. Sound went from 7.0 to 3.0 % of
  the engine's core in `ba_canal1`, from 8.9 to 5.2 % in `c2a1`.

### Build 65 (2026-12-17): a model's points are lit only when drawn

- Models were 28 % of play in `c2a1` and 15 % in `ba_canal1`. The engine lit
  every point of a model before it threw away the triangles that face away.
  Only 13 to 26 % of the points are used. Patch 0053 lights those only.
- PC check, old and new drawing side by side: 0 different pixels and depths in
  eight levels of the three games.
- Badge, the same script for all builds, one run each, 0 late refreshes:

  | Level | Build 62 | Build 63 | Build 64 | Build 65 |
  |---|---|---|---|---|
  | c2a1, standing / turning (fps) | 10.8 / 14.6 | 10.7 / 14.7 | 10.9 / 14.9 | 12.4 / 17.4 |
  | ba_canal1, whole script (s) | 58 | 53 | 51 | 48 |
  | of1a1, whole script (s) | 40 | 36 | not run | 33 |

  The build 65 runs of `ba_canal1` and `of1a1` had the profiler off, the
  earlier ones had it on, so a part of their gain can be the profiler.
- Save, load and a change to a second level work in Blue Shift (`ba_canal1`,
  `ba_tram1`) and Opposing Force (`of1a1`, `of4a2`), with no crash and a clean
  quit. Half-Life itself was not tested for save and load with this build.
- "Could not load sound ambience/videogame.wav" in `ba_tram1` also comes on
  the PC: the game data lacks the file.
- Not yet: a play by the human, and how the music sounds to a person.

### Build 66 (2026-12-17): float maths instead of double

- The chip's ROM holds the soft double routines, so the profile report shows
  them without a name ("??"). With the ROM ELF's symbols, double maths was
  about 4.5 % of `c2a1` (build 65) and 3 % of `ba_canal1` (build 64). The
  badge's ROM does not match that ELF everywhere: single names can be wrong.
- `port/hl_float_c.h` is force-included in the C code of the engine and the
  renderer: sqrt, floor, ceil, sin and the others use the float version when
  the argument is a float. Clocks stay double. Patches 0054 (wall tree, light
  times) and 0055 (DEG2RAD, RAD2DEG) do the rest.
- Calls to double routines in the app: 3847 to 3037; double sqrt 100 to 2.
- PC check: the same scripted walk in `c2a1`, `c1a0`, `ba_canal1` and `of1a1`.
  The player ends at the same place. The screenshots differ no more than two
  runs of the old build do; where nothing moves, by 0 or 1 pixel.
- Badge, `c2a1`, same script and profiler as build 65, one run each: standing
  12.4 to 13.2 fps, turning 17.4 to 17.9 fps. Double maths is 1.4 % now. No
  sound gaps in play, 0 late refreshes, a clean quit.
- Build 66, unattended, Half-Life: `c2a1`, save, load, `c1a0`, clean quit.
  Blue Shift hung after the load (next section); Opposing Force not run.

### Build 67 (2026-12-17): a hang after loading a save

- Unattended Blue Shift run of build 66: `ba_canal1`, save, load, then no
  frame for 30 s. The watchdog restarted the app, which came up in the game
  menu. The crash record: `hl-engine` in `R_DrawSurfaceDecals`.
- Cause, in upstream: a save of the level being played keeps that level in
  memory. `R_NewMap` empties the pool of decals, but the surfaces still point
  into it, and a list of decals can end up pointing at itself.
- Not caused by builds 63 to 66. The code is the same in 0.1.0 to 0.1.2, so
  quick save and quick load in one level can hang there too.
- PC, with upstream's decal code: shoot at the walls, save, load. Four levels
  of the three games hung within two loads, and so did the badge's own save.
  With patch 0056 six loads pass in each of the four levels.
- Badge, debug build of 0.1.3, unattended, all three games (`ba_canal1`,
  `of1a1`, `c2a1`): shoot at the walls, save, load, three times, then a second
  level and a clean quit. No hang, 0 late refreshes.

### Release 0.1.3 (2026-12-17)

- Tag v0.1.3, CI release. The CI build on the badge: every file compared byte
  for byte; Blue Shift, three saves and loads, second level, clean quit. The
  release build has no SD log, but `engine.log` shows the script's lines.
- App repository: #320 (0.1.2) was merged on 17 December at 01:34, ten minutes
  before the update was pushed to it. 0.1.3 (revision 4) is #321. Look at a
  pull request's state right before a push to its branch.
- Released at the human's word before a play by hand of builds 63 to 68.

### What code in flash costs (2026-12-17, a measurement, no build)

- A temporary build read the chip's cache counters and timed one cache line of
  128 bytes: 1305 cycles from flash (80 MHz, 4 lines), 187 from PSRAM.
- `c2a1`, standing still at 13.2 fps: core 0 fetches about 4400 code lines a
  frame from outside the L2 cache (CACHE_L2_IBUS0_ACS_NXTLVL_RD_CNT). If all
  came from flash, that is 5.8 of the frame's 27 million cycles. In PSRAM it
  would be 0.8: at most about 18 % of the frame to win. The real part is
  smaller, because the game code (`.ovl`) is in PSRAM already; the counter
  does not tell the two apart.
- ESP-IDF's SPIRAM_XIP_FROM_PSRAM links the app at PSRAM addresses, which the
  launcher's bootloader does not load. All code is 1.4 MB, and the biggest
  Opposing Force level leaves 454 KB of PSRAM. So: only the hot functions, in
  a section linked for PSRAM, kept in flash and copied at the start. They
  cannot go in the .ovl files: engine code is GPL, the game code is not.
- The *_MISS_CNT counters gave millions a frame, too many for a count of
  misses: not used.

### Build 69 (2026-12-17): the busiest functions run from PSRAM

- 334 functions (220 KB) that take about 95 % of the time in the app's own
  code (`hot/functions.txt`, made by `tools/hot-functions.py` from the
  profiles of `c2a1` and `ba_canal1`) are linked to run from `hl_hot_area`, an
  array in PSRAM. `hot/fill_image.py` puts their bytes in `hl_hot_image`, in
  flash, after the link; `hl_hot.c`, the first constructor, copies them.
- ESP-IDF links with --enable-non-contiguous-regions: the first output section
  that matches an input section gets it, so `.hl_hot` has to come before
  `.flash.text`. Behind `.ext_ram.bss` it stayed empty.
- The C library's `mem*` and `str*` stay in flash: ESP-IDF calls them before
  the copy.
- From the GTA 3 port, which took the method over: the C++ library's own
  constructors have priority 90, ahead of constructor(101), and can reach
  moved code through a virtual table. Here none of the 114 virtual tables
  points into the moved code. Build 70 puts the copy at `.init_array.00010`
  all the same.
- The PC can check it: all 3342 calls in the moved code go to the start of a
  function.
- Badge, `c2a1`, same script, no profiler, one run each (before: the build with
  the cache counters, based on build 66): standing 13.2 to 15.1 fps, turning
  17.1 and 17.8 to 18.1 and 20.8. 0 sound gaps in play, 0 late refreshes,
  clean quit. 224 KB less PSRAM free.
- Badge, Opposing Force, unattended: of5a2, of4a2, of4a3, of3a5 in a row load
  (4.7 to 5.8 s) and play at 18 to 21 fps while turning; of1a1 with three
  saves and loads, then of4a2, clean quit. Thinnest in of4a3: main heap
  249 KB free, level 151 KB, image 550 KB. The 512 KB save buffer then fits
  only in the image heap.

### Builds 71 and 72 (2026-12-17): two stops for lack of memory

- Found while testing saves in the biggest Opposing Force levels (of5a2, of4a2:
  shoot, save, load, then of4a3). The engine stopped with "out of memory" for
  `cleansuit_scientist.mdl` (543 KB). Build 68, the code of 0.1.3, stops at the
  same place: the fault is not from the hot functions, and 0.1.3 has it.
- A walk over all heaps at that moment: 2.2 MB free, the biggest piece 358 KB.
  strooper.mdl (405 KB) had taken the image heap, the last fallback. 60 sounds
  held 979 KB of the 1.5 MB sound heap.
- Build 71 (patch 0057): before the engine gives up, every sound that no
  channel plays is freed and the allocation is tried again. On the badge of4a3
  then loads. The save in of4a3 stopped the game next: no 512 KB in one piece.
- Build 72 (patch 0058): when no heap has room for the save buffer, the
  renderer lends its surface cache (1 MB), which can be made again at any time;
  nothing is drawn while a save is made. Not yet run on the badge.
- PC, with every save forced into the surface cache: 24 of 24 saves and loads
  in c2a1, of4a3, ba_canal1 and of4a2; level changes of4a2, of4a3, of4a2, of4a3
  and c1a0, c1a0d, c1a0 with a save and load after. of4a2 to of4a3 is a level
  change of the real game, so a player of 0.1.0 to 0.1.3 can meet this stop.
- Badge, build 72, unattended: of5a2, of4a2 with a save and load, then the
  level changes to of4a3, back, and to of4a3 again, a save and a load there,
  clean quit. of4a3 dropped the idle sounds both times, and three save buffers
  came from the surface cache. Thinnest main heap 148 KB. Half-Life: three
  saves and loads in c2a1 and a second level pass. Blue Shift: three
  saves and loads in ba_canal1, then ba_tram1, clean quit; no allocation
  failed there (thinnest main heap 1.4 MB, level heap 2.0 MB).
- Build 72 is on the badge for the human to play.
- A diagnostic that logs inside heap_caps_walk's callback crashes: the heap is
  locked. Collect in the callback, print after.

### Release 0.1.4 (2026-12-17)

- Tag v0.1.4, CI release, build 72's code. App repository pull request #323
  (revision 5), opened at the human's word while another session had the badge.
- The badge went off USB during the first copy of the game files (cause not
  known; it came back on another USB port), which left gearbox.ovl cut off.
  Copied again later, every file compared byte for byte.
- The CI files on the badge, unattended: of5a2, of4a2 with a save and load, the
  level changes to of4a3, back, and again, a save and a load there, clean quit.
  Both fixes were used in the run.
- After the console's changelevel2 to of4a2 the engine logs "Too many
  entities in visible packet list. Ignored 208 entities". XASH_LOW_MEMORY=2
  sends at most 127 entities a frame (Half-Life: 256). Checked on the PC with
  a print of the player's place: the command left the player inside a wall
  (contents -2, solid), from where everything counts as visible. The same for
  of1a1 after `changelevel2 of1a1 of1a1`; the intro played to its end reaches
  of1a1 with no entity dropped. Of the 230 maps of the earlier scan, started
  at their own start, only `disposal` (not a campaign level) goes over: 230
  visible. So no change. A higher limit costs 348 bytes an entity three
  times over (the frame list and both rings, 4 x 32 now), about 134 KB for
  256, which of4a3 does not have.

### Builds 73 and 74 (2026-12-18): where the time goes now

Measurements only; the game is not changed. Debug builds only.

- Profile of build 72 in `c2a1` (same script as before, play part only, core 0):
  renderer 42 %, wall spans 12.5 %, server 11.5 %, game code 7 %, client
  4.6 %, `memset`/`memcpy` in the chip's ROM 4 %, sound 3.8 %, network 3 %.
  No single function is above 9 %. The biggest single item that is not drawing
  is `Netchan_TransmitBits`, which clears its 32 KB send buffer for each
  packet (1 %). `UTIL_EntitiesInBox` (every monster looks at every entity) is
  2 %.
- The profiler shows ROM code as "??". The callers name it: `memset`/`memcpy`.
- Build 73: debug builds have FreeRTOS run-time statistics
  (`CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS`, not in release builds). The
  heartbeat prints a `load:` line: idle time of each core and the busiest
  tasks.
- Badge, `c2a1`, 15 fps standing still and 21 fps turning: core 0 is 99 %
  busy (`hl-engine`). Core 1 is 41 to 58 % idle: `hl-spans` 15 to 24 %,
  `hl-blit` 16 to 23 %, `hl-music` 7 %.
- Power management is on (`CONFIG_PM_DFS_INIT_AUTO`, lowest clock 40 MHz),
  but the display driver holds `ESP_PM_CPU_FREQ_MAX` all the time
  (`esp_lcd_panel_dpi.c`), so the CPU never slows down.
- Build 74: `hl_spans.c` counts the cycles that core 0 spends with the span
  queue, and the heartbeat prints a `spans:` line. In `c2a1`:

  | | Queue full | Surface pixels in use | End of walls, helping | End of walls, waiting | Lists drawn by core 0 |
  |---|---|---|---|---|---|
  | Standing still | 12.4 to 13.4 % | 0 to 0.1 % | 0.5 to 0.9 % | 0 to 0.1 % | 41 % |
  | Turning | 1.4 % | 1.0 to 1.2 % | 6.6 to 9.4 % | 0.4 to 0.6 % | 24 % |

  Core 0 does not sit idle: while it waits it draws lists itself. During the
  wall pass both cores are busy; outside it core 1 is half idle.
- Read in the source, not tried: not waiting at the end of the wall pass would
  gain little. After `R_EdgeDrawing` only a sound update and the set-up of the
  first model come before something writes pixels or reads the depth buffer.
  Disproved by build 78: with the models' triangles in a queue of their own it
  gains about 5 %.
- So more speed needs work that is not drawing on core 1. The candidate is
  sound mixing (3.8 %). The server and the game code (about 20 %) share too
  many globals with the client to move safely.

### Patch 0059 and build 75 (2026-12-18): no 32 KB memset for each packet

- `Netchan_TransmitBits` clears only the spare bits of a packet's last byte.
  The bit writer keeps the bits it does not write, so the packet does not
  depend on what the buffer held. Upstream does not keep the spare bits zero
  either, and the reader ignores them.
- A static buffer, cleared as far as the last packet wrote, would do the same
  but takes 32 KB of PSRAM that the biggest Opposing Force levels need.
- PC check: `tools/packettest`, 200,000 packets of random writes, a zeroed
  buffer against one of 0xFF bytes: every packet bit the same. A play with
  saves, loads and level changes on 0xFF buffers also ran clean, but that
  proves little: it ran clean without the clearing of the last byte too.
- The gain (1 %) is too small to see in one run.

### Builds 76 and 77 (2026-12-18): room effect and sound output on core 1

- Patch 0060 splits `S_PaintChannels`. The engine's core mixes a block of all
  channels: that needs the sounds, the entities and the game's state. A task
  on core 1 (`hl-sound`, priority 5, `hl_sound.c`) does the room effect, the
  gain and the copy to the ring. Two sets of mixing buffers: 16 KB more PSRAM.
- The engine waits for the task before the room's settings change, before the
  sound is cleared or shut down, and when the codec has nearly run dry. The
  task takes no lock, because the engine can hold the ring's lock while it
  waits.
- PC check, `tools/mixtest/finishtest.sh`: the mixer with one thread and with
  two, 60,000 random steps (sounds, 998 room changes, menus, 142 stops): the
  same 42 million frames. The thread sanitizer finds nothing.
- Badge, build 76, `c2a1` with `room_type 18`, `s_core1` 1 and 0 in turns
  within one run, time for 100 frames in ms:

  | | Core 1 | Core 0 | Gain |
  |---|---|---|---|
  | Standing still (the last 3 and 2 parts) | 5248, 5242, 5253 | 5338, 5332 | 1.7 % |
  | Turning | 4443, 4342, 4551, 4492 | 4498, 4618, 4496, 4350 | 0.7 % |

  The first three parts standing still (6.1 to 6.7 s) are left out: the level
  was still settling. The gain while turning is smaller than the spread.
  `hl-sound` takes 3 % of core 1.
- Builds 73 to 76 made the panel's refresh late (9 blinks in 100 s of build
  76). The cause was the new `load:` line, so debug builds only:
  `uxTaskGetSystemState()` looks for the free stack of every task in a
  critical section, and the engine's stack is 512 KB of PSRAM. Build 77 asks
  for the run time of eight tasks by name, without the stack: 0 late refreshes
  in 95 s.
- Build 77 on the badge, unattended: `c2a1`, shoot, save and load three times,
  then `c1a0`, clean quit. With patch 0059.
- The release build of 77 on the badge, unattended, one save and load and a
  second map each: Opposing Force (`of1a1`, `of4a3`) and Blue Shift
  (`ba_yard1`, `ba_canal1`). Both ran to the end and left for the launcher.
  The release build has no heartbeat, so this says nothing about speed or
  sound gaps. Half-Life itself ran with the debug build only.
- The debug build needs 29 pages of AppFS, the release build 27. With Unreal
  at 2851K there is room for 28.
- `make build SMALL=1` (`sdkconfigs/small`, `build/tanmatsu-small`): the debug
  build with the log texts of our own components only, 27 pages. ESP-IDF's
  errors are silent in it: for measurements, not for finding a fault.
- 0.1.4 is in the app repository: pull request 323 is merged (seen on
  2026-12-18).
- `hl_mark <name>` (debug builds) logs the frames and the time since the last
  mark: two settings in turns within one run show a difference of 2 %, which
  two runs do not.
- The scripts for unattended runs are in `tools/badgerun`, the logs in
  `build/badgerun`. A reboot on 2026-12-18 removed the ones in /tmp.
  `hltest2.sav`, a test save of build 34, was deleted from the card with this
  run's own saves. The scripts now name theirs `hlrun*`, copy the game's saves
  to `build/badgerun/saves-<game>` before a run and report any that changed.

### Builds 78 to 80 (2026-12-18): the models prepared while core 1 draws walls

- New profile of `c2a1` (`tools/profile_functions.py`, the play part only),
  core 0, standing still and turning: wall spans 14 and 12 %, models (points,
  light, triangles) about 20 and 15 %, surface pictures 1.5 and 12 %, the rest
  spread thin. The models could not start before the last wall was drawn, so
  core 0 helped with walls while core 1 was idle later in the frame.
- Patch 0061: `D_DrawSurfaces` no longer waits. The walls' spans stay valid
  until the solid models are drawn, and their opaque triangles go in a second
  queue, drawn after the walls in their own order by one core at a time.
  `hl_triangles.c` is upstream's `r_polyse.c` compiled a second time with
  variables of its own, so the pixels are the same. Brush models, sprites,
  see-through triangles, 2D and a freed texture wait for both queues.
  `r_core1 0` is the old way.
- PC check, `tools/spantest`: each scene drawn on two threads and on one, ten
  maps in the three games, 6300 scenes: every picture and depth buffer the
  same. A scene whose two drawings on one thread differ is not counted (14 to
  19, all in Blue Shift). A version that does not wait for the walls is seen
  in Opposing Force and Blue Shift, not in Half-Life.
- Badge, `c2a1`, `r_core1` 1 and 0 in turns within one run, time for 100
  frames, settled parts only:

  | Build | Change | Standing still | Turning |
  |---|---|---|---|
  | 78 | 64 wall lists in the queue | 3.8 % less | 3.8 % less |
  | 79 | 256 wall lists (a frame has about 270) | 5.2 % less | 5.9 % less |
  | 80 | up to 1024 triangles, not 128 | 5.3 % less | 5.1 % less |

  Calculated beforehand: 10 %. Build 80 is not faster than 79, but its queue
  is in the span memory that the walls left free: 15 KB less.
- Build 80 on the badge (SMALL=1), unattended: `c2a1` with three saves and
  loads, `c1a0`; `of1a1` with a save and load, `of4a3`; `ba_yard1` with a save
  and load, `ba_canal1`. Clean quits, 0 late refreshes, the player's saves
  unchanged. The release build of 80 (crc32 0xef56b391)
  passes the same three runs and stays on the badge, with its copy on the card;
  nobody has played it by hand yet.
- The human watched the release build play by itself for six minutes
  (`tools/badgerun/show_*.cfg`, 2026-12-19: tram rides, the Osprey, fights,
  Xen, the end of Blue Shift): "it looked great".
- Thinnest: level heap 29 KB in `of4a3` (its size is fixed and did not
  change), main heap 328 KB free in `of1a1`. The patch takes 37 KB of PSRAM:
  the wall queue 29 KB, a row buffer 8 KB.

### Release 0.1.5 (2026-12-19)

- Tag v0.1.5, CI release, build 80's code, at the human's word. App repository
  pull request #328 (revision 6).
- The CI files (`halflife.bin` crc32 0x4da26786) on the badge, unattended: the
  three `save_*.cfg` runs pass, clean quits, the player's saves unchanged. They
  stay on the badge, in AppFS and in `/sd/apps/com.annejan.halflife`.

## Lessons for the skill

- Code in flash is slow when the instruction cache is too small for the frame:
  a line miss costs 1305 cycles from flash and 187 from PSRAM. Linking the
  334 busiest functions (220 KB) at a PSRAM address and copying them there in
  the first constructor gave 13.2 to 15.1 fps standing in c2a1. The output
  section must be `INSERT BEFORE .flash.text`, because ESP-IDF links with
  `--enable-non-contiguous-regions`; the copy must run before the C++
  library's constructors (`.init_array.00010`). Source: ad46881, 55fe603.
  Badge: yes. Belongs: symptoms/6-slow.md.
- Before giving up on an allocation, drop what can be loaded again (idle
  sounds) and try once more; lend a renderer's surface cache to a short-lived
  big buffer, such as a save. Source: patches 0057 and 0058. Badge: yes.
  Belongs: storage-memory.md.
- A callback of heap_caps_walk must not log: collect first, print after.
  Badge: yes, it crashed. Belongs: diagnostics.md.

- Quake-family software renderers: the spans of opaque surfaces never share a
  pixel, so a second core can draw them with no locks. Two waits are needed:
  before the surface cache reuses a block, and before the span list is reused.
  Check it on the PC by drawing each queued list again, late, against
  upstream's picture. Source: tanmatsu-halflife patch 0048 and
  `port/hl_spans.c`. Badge: yes, about 8 to 10 % (one run each). Belongs:
  symptoms/6-slow.md.

- Blinks can be counted with no camera: wrap `dw_gdma_channel_enable_ctrl()`
  with the linker and time the calls; the DPI driver makes one for each
  refresh below chip revision 3 (`esp_lcd_panel_dpi.c:102`). In the interrupt,
  the first word of `pxCurrentTCBs[core]` points at the saved registers, so a
  late refresh names its culprit. Source: tanmatsu-halflife
  `main/refresh_watch.c` (a86ecaa). Badge: yes, it named `heap_caps_walk` over
  PSRAM (18 to 32 ms, build 59). Belongs: diagnostics.md.
- Diagnostics that walk a heap (`heap_caps_walk`,
  `heap_caps_get_largest_free_block`) still run in a release build whose log is
  off: compile them out. Source: `port/hl_arenas.c` (4bd2b15). Badge: yes.
  Belongs: symptoms/5-picture.md.

- A folder `/sd/apps/<slug>/` without `metadata.json` hides the app with
  that slug in AppFS: the launcher lists the folders first and then skips
  AppFS entries whose slug it has seen (tanmatsu-launcher
  `main/app_metadata_parser.c:368-460`). When you copy an app's assets
  there by hand, copy the whole package. Source: v0.1.0 test. Badge: yes.
  Belongs: release.md.

- In Xash3D the old sky's textures stay until the next map sets its own
  sky, after the next BSP file is read. When the sky is in level memory,
  free it before the next world loads (Mod_LoadWorld). Source: patch 0046
  (e096ebd). Badge: yes (of5a2 after of6a3). Belongs: storage-memory.md.
- To find which textures survive a map change, print names at each 8-bit
  index alloc and free on the PC, and diff the set at "Spawn Server".
  Run a copy of the binary, not a symlink: Xash3D loads its renderer from
  the folder the binary resolves to. Source: scout/rundbg. Badge: no.
  Belongs: diagnostics.md.

- `FBitSet( flags, TF_SKY )` is true for every TF_NOMIPMAP texture:
  TF_SKY is a mask of three bits (engine/ref_api.h:86). Test TF_SKYSIDE
  for sky faces. Source: patches/xash3d-fwgs/0038 and 0044 (957dd31). Badge:
  no (seen on the PC as garbled fonts). Belongs: symptoms (picture).
- Xash3D's `Mem_Realloc( other_pool, block, size )` moves a block to
  another pool without a copy (zone.c, Mem_MigratePoolBig): a loader can
  keep the file buffer as its data and halve its peak. Source: patch
  0040 (07cb7ce). Badge: yes. Belongs: storage-memory.md.
- Short-lived decode buffers in the same heap as level data cut it into
  pieces: a heap of their own (here 768 KB for pictures and their files)
  fixed loads that failed with 1.9 MB free over three heaps. Size it from
  the heartbeat's least-free value. Source: patches 0041 to 0043, builds
  50 to 53. Badge: yes. Belongs: storage-memory.md.

- tpk_crashlog's `__wrap_esp_panic_handler` (port-kit
  `components/tpk_crashlog/src/tpk_crashlog.c:67`, ae58c7b) has no
  `IRAM_ATTR`, and it calls `memset`, `strlcpy` and `clear_app_slot` from
  flash. A panic from a bad flash cache line then panics again ("Panic
  handler entered multiple times") and skips the loop guard. Found by
  tanmatsu-gta from the code, not tested; Half-Life's crash records all
  worked (load faults, not cache faults). Port-kit is shared: the fix waits
  for the human. Belongs: diagnostics.md.
- A game library under a licence that does not go with the GPL can leave
  the app as an overlay on the SD card: the hlsdk server and client
  needed only libc, libm and the C++ runtime from the app (nm -u on the
  ld -r objects). After tanmatsu-scummvm's plugins; the overlay costs its
  code and data in PSRAM (1.23 MB here) instead of flash. Source:
  ed6ef94, components/xash3d/overlay/. Badge: yes. Belongs: choosing.md
  (licences), storage-memory.md.
- An overlay linked with --just-symbols can be relaxed to gp-relative
  loads of the app's small data (here `stderr`); link it with
  -Wl,--no-relax-gp so it does not depend on gp. Source:
  overlay/link_overlay.py. Badge: not needed. Belongs: scaffold.md.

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
- On a host, SDL's `offscreen` video driver loads Mesa llvmpipe: 5.6 MB
  of heap that the badge never has. Measure host memory with
  `SDL_VIDEODRIVER=dummy`. Source: massif, this file. Badge: no.
  Belongs: diagnostics.md, "Test on the host first".
- Xash3D FWGS `--low-memory-mode=2` sets `MAX_SOUNDS` 512, which breaks
  Half-Life's sentences ("couldn't load vox/970"). Source:
  `engine/common/protocol.h:194`, scout runs. Badge: no. Belongs:
  symptoms (wrong or missing speech).
- A lookup table can be replaced by code proved equal on every input:
  ref_soft's 1.5 MB alpha table took 75 s to check all 12.9 billion
  inputs on the host. Source: `tools/scout/blendtest/test.c`. Badge: no.
  Belongs: symptoms/dead-ends.md or diagnostics.md, "Test on the host first".
- Xash3D FWGS `ref_soft` keeps every texture as 16-bit with 4 mips; model
  skins alone took 4.75 MB on c4a2. Source: `ref/soft/r_image.c:250-260`.
  Badge: no. Belongs: storage-memory.md.
- On riscv32-esp-elf, `int32_t` and `uint32_t` are `long`. C++ that
  passes an `int32_t*` to an `int*` parameter, or calls an overload set
  with `int` and `long` members, fails there and nowhere else (Xash's
  mainui: `BaseFontBackend.cpp`, miniutl `fmtstr.h`). Source:
  `patches/xash3d-fwgs/0007-mainui-int32-is-long.patch`. Badge: no
  (build). Belongs: scaffold/toolchain.md.
- A plain `add_library()` target inside an IDF component gets IDF's
  global defines (`ESP_PLATFORM`) and include directories: no need to
  add them by hand. Source: `components/xash3d/CMakeLists.txt`,
  `xash_static_lib()`. Badge: no. Belongs: scaffold/toolchain.md.
- Static libraries made with `ld -r` and `objcopy -G` (symbols made
  local) must also lose their COMDAT groups (`objcopy -R .group`).
  Otherwise the final link keeps one library's copy of an inline C++
  function and drops the other's: "defined in discarded section". Source:
  `components/xash3d/CMakeLists.txt`, build 1. Badge: no. Belongs:
  scaffold/toolchain.md.
- Patches applied at configure time must be `CMAKE_CONFIGURE_DEPENDS`,
  and the copy's stamp must name the list of copied parts; otherwise a
  new patch or part does not reach the build until the build folder is
  deleted. Source: `components/xash3d/upstream.cmake`. Badge: no.
  Belongs: scaffold/patching.md.
- Xash3D FWGS's `XASH_NO_NETWORK` stub (`engine/platform/stub/net_stub.h`)
  no longer compiles: it redefines `struct timeval` and has no IPv6 or
  `sockaddr_storage`, which `net_ws_private.h` and `cl_steam.c` use. Use
  the real lwIP headers and `-noip -noip6` instead. Source: build 1.
  Badge: no. Belongs: choosing.md or other-ports.md (Xash3D entry).
- hlsdk-portable's freevgui uses `dynamic_cast`: the client library needs
  `-frtti` and `CONFIG_COMPILER_CXX_RTTI=y`. Source: build 1. Badge: no.
  Belongs: scaffold/toolchain.md.
- ESP-IDF's `esp32p4.rom.ld` gives the mask ROM's miniz functions fixed
  addresses (`tinfl_decompress = 0x4fc000f8`, `mz_adler32`, `mz_free`,
  the `tdefl_*` set: 16 names). A linker-script assignment overrides a
  bundled miniz.c's own definition with no warning, so a newer miniz's
  `mz_inflate` calls the ROM's `tinfl` with its own state struct: Load
  access fault in `memcpy` on the first inflate. Rename the 16 names with
  `-Dname=xash_name` in every unit that sees miniz.h (+14K: the ROM copy
  had been free). DOSBox uses the ROM's `tinfl` on purpose, without a
  bundled miniz. Source: `components/xash3d/CMakeLists.txt`, build 4.
  Badge: yes. Belongs: scaffold/toolchain.md.
- ESP-IDF's VFS has no current directory: `chdir` fails with ENOSYS and a
  relative path does not resolve. An engine that changes to its base folder
  and opens "./" needs `--wrap` on its path functions (`port/hl_cwd.c`).
  Source: build 2. Badge: yes. Belongs: scaffold/patching.md.
- Upstream export lists for a static build can be incomplete: Xash3D's
  `filesystem/exports.txt` misses `CreateInterface`. Take every list from
  `nm -D` of the host library. Source: build 1. Badge: yes. Belongs:
  scaffold/toolchain.md.
- A load that does not draw (menu set-up, a level) can pass the stall
  detector's 30 s on the card: count file opens as progress too. Source:
  build 3, `port/hl_cwd.c`. Badge: yes. Belongs: diagnostics.md.
- FATFS DMAs the whole sectors of a read to destination + (bytes to the
  next sector boundary of the file position), so a read wrapper must align
  that address to 128, not the destination: with only the destination
  aligned, Half-Life read at 2.3 MB/s, with the head counted at 6.6 MB/s.
  Source: components/xash3d/port/hl_fastread.c, head_bytes() (15a6ca6);
  the human: "DMA only works in 128 byte blocks". Badge: yes. Belongs:
  storage-memory.md, "Read speed".
- An unattended test without new code: a config file that the game's own
  startup script execs but its data lacks (Half-Life: joystick.cfg from
  valve.rc), put on the card for the run and emptied after it. Source:
  NOTES.md, builds 17 and 18. Badge: yes. Belongs: tanmatsu
  references/unattended.md.
- Samples in the P4's ROM (0x4fc0xxxx) have no names in any ELF, and the
  nearest ROM linker-script symbol is misleading (usb_dw_ctrl_deinit for
  the soft double helpers). Group them by the first app function on the
  sampled stack instead: in Half-Life that found 30% of a level load in
  one loop of double compares. Source: NOTES.md, builds 19 and 20;
  tools/profile_ovl.py. Badge: yes. Belongs: diagnostics.md, "Profiler".
- An engine that looks for every resource as a loose file before its
  package makes one stat per resource, nearly all for a path that does
  not exist, each a FAT path walk (0.17 ms on the badge). Remember missing
  folders, not only missing files: a cache of missing files alone hit 10%
  of the stats, with folders 70%. Empty it on every call that can create
  a path. Source: components/xash3d/port/hl_cwd.c (builds 24, 25).
  Badge: yes. Belongs: storage-memory.md, "Read speed".
- The AppFS bootloader can leave stale flash cache lines. Before it starts an app it maps the app's file at 0x40000000 to read the segment headers, then maps the segments where they belong (badgeteam/appfs 2.1.0, `bootloader_main/appfs_flashfunctions_wrapper.c`, `mmap_and_start_app`). Its invalidation does not reach every line. In Half-Life build 28 the header of segment 4 was at file offset 0x1a6438, and the app's `g_mmu_mem_regions` at 0x401a6404, in the same line: `esp_mmu_map_init` read image bytes as a region size and asserted (`assert failed: 0x4012883a`), before the first log line, and the badge went back to the launcher. The line that goes stale lies a few KB before the end of DROM, and what sits there changes with each build: any app can hit it after an unrelated change. Fix in the app: an entry point in IRAM that calls `Cache_Invalidate_Addr(CACHE_MAP_MASK, SOC_IROM_LOW, 4 MB)` and then `call_start_cpu0`, linked with `-Wl,-e,hl_call_start_cpu0` (tanmatsu-halflife `main/entry.c`, `main/CMakeLists.txt`). Flash lines are never dirty, so dropping them is safe. Source: build 28/29 boot logs. Badge: yes. Belongs: port-game `symptoms/9-install.md` (app returns to the launcher at once) and the tanmatsu skill.
- To see why an app goes straight back to the launcher, open the P4's tty within a second of `app_start` and read for about 10 s: the panic of the app's first boot comes before the launcher's own log. `console_read` started after the boot only sees the launcher. Source: build 28. Badge: yes. Belongs: tanmatsu `references/serial.md`.

- A static Xash3D build saves entity functions as offsets from GameInit (`XASH_ALLOW_SAVERESTORE_OFFSETS`, `COM_OffsetNameForFunction`), so any change that moves the game code breaks every older save, with a crash in some think function. Give saves a name that survives: tanmatsu-halflife appends a table of (address, hash of the mangled name) to the overlay and answers the engine's lookups from it (patch 0029, `port/hl_overlay.c`, `overlay/link_overlay.py`). Source: build 32 and 34. Badge: yes. Belongs: port-game `symptoms/3-crash-at-load.md` and `storage-memory.md` (saves).
- A heap dump grouped by allocation site finds what cuts an arena into pieces: Xash3D's zone.c header holds the file, line and pool of each block; `multi_heap_walk` and `heap_caps_walk` visit them (tanmatsu-halflife `port/hl_arenas.c`). Here 3 KB of long-lived sprite blocks kept a 2.62 MB map file out of 9.9 MB free. Source: build 31. Badge: yes. Belongs: port-game `diagnostics.md`.

- A hang on the quit to the launcher can look like a crash of the game: the SD log ends with "To the launcher", the panel is dark and the console silent, and JTAG shows both cores in ESP-IDF's power code. Stop every task that drives a peripheral (here a picture task on core 1 that starts PPA work) before `bsp_device_restart_to_launcher()`; waiting for the last picture is not enough while another task can start the next one. Source: tanmatsu-halflife builds 34 to 36, `hl_vid_stop()`. Badge: yes. Belongs: port-game `symptoms/1-black-screen.md`.
- dr_mp3 (one header, public domain or MIT-0) stands in for an engine's mpg123 with a few dozen lines: positions in PCM frames, `drmp3_init` with read and seek callbacks over the engine's file system, its allocator on the engine's pool. Source: tanmatsu-halflife `port/hl_codecs.c` (b23d49d). Badge: decoding only on the PC so far. Belongs: port-game `audio.md`.

- An app that wants to start itself again (here: another game) only needs `esp_restart()`: the launcher's AppFS boot selection stays in RTC memory and the bootloader boots the same app; `bsp_device_restart_to_launcher()` is the call that clears it. Pass the choice in a file on the card. Source: tanmatsu-halflife `main/main.c` `hl_change_game` (0e8de90), badge-bsp `stub/badge_bsp_device.c:50-66`. Badge: not yet. Belongs: tanmatsu `references/conventions.md`.
- On the PC, test with the engine, renderer and game code all from one patch level and with the same struct defines (`HISTORY_MAX`): a mismatch crashes in places that look like real bugs. Run with `SDL_VIDEODRIVER=offscreen`: an error dialog in a window pops up on the human's desktop. Source: tanmatsu-halflife NOTES, builds 39 and 40. Badge: no. Belongs: port-game `diagnostics.md`, "Test on the host first".

- Steam's copy of a GoldSrc game sets no keys by itself: its `valve.rc` has `exec default.cfg` commented out, so an engine that trusts the scripts starts with arrows only. Press the game's main keys (use, walk, fire) in the first playtest; scripted runs do not find this. Source: tanmatsu-halflife patch 0049. Badge: the fault yes, the fix not yet. Belongs: port-game `input.md`.

- An unattended save right after a load passes where a player's save fails: the heap still has its big block. Give every buffer that is allocated whole in play its measured size (print the used bytes on the PC for every level), not a round guess. Source: tanmatsu-halflife SAVE_HEAPSIZE, 1 MB for at most 247 KB. Badge: yes. Belongs: port-game `storage-memory.md`.

- GitHub Actions that pull from Docker Hub (`container: espressif/idf`, fsfe/reuse-action) stop when Docker Hub refuses the runners. `container: mirror.gcr.io/espressif/idf:<version>` gives the same digest without a login, and `pipx run reuse==<version> lint` needs no image. Source: tanmatsu-halflife .github/workflows/build.yml (957f568). Badge: no. Belongs: port-game `release.md`.

- Count renderer work on the PC at the badge's own picture size and cache size (SDL's `video.cfg` can override `-width` and `-height`): at 1024x768 the wall cache seemed to overflow in every frame, at 400x240 it did not. Source: tanmatsu-halflife NOTES, build 63. Badge: no. Belongs: port-game `diagnostics.md`, "Test on the host first".
- A lit palette (light levels by 256 colours, filled at first use, in internal RAM) replaces the palette and colormap reads of a Quake-family wall drawer with one read: 23 to 14 instructions a texel, same pixels. Source: tanmatsu-halflife patch 0051. Badge: yes. Belongs: port-game `symptoms/6-slow.md`.
- The Xash3D filesystem gives all files of a PAK one shared file handle and seeks before each read. A second core that reads from the PAK needs its own `open()` and the file's offset. Source: tanmatsu-halflife `hl_fsfile.c` (7168762). Badge: yes. Belongs: port-game `storage-memory.md`.
- GoldSrc model drawers light every point before the back-face test; only 13 to 26 % of the points are used. Project first, light when a triangle is drawn: 10.9 to 12.4 fps standing and 14.9 to 17.4 turning in a level full of models. Source: tanmatsu-halflife patch 0053. Badge: yes. Belongs: port-game `symptoms/6-slow.md`.
- Soft double maths hides in the profile: the ESP32-P4 takes `__muldf3` and friends from ROM, which the app's ELF cannot name. Count the calls in `objdump -d` and name ROM addresses with `esp32p4_rev0_rom.elf`. Source: tanmatsu-halflife NOTES, build 66. Badge: yes. Belongs: port-game `symptoms/6-slow.md`.
- A force-included C header with `_Generic((x), float: sqrtf, default: sqrt)(x)` moves old C code to float maths and leaves real doubles (clocks) alone; add `-fno-math-errno` for the bare `fsqrt.s`. c2a1 standing still: 12.4 to 13.2 fps. Source: tanmatsu-halflife `port/hl_float_c.h`. Badge: yes. Belongs: port-game `scaffold/patching.md`.
- A save of the level being played keeps the world model: whatever the renderer clears "for a new map" must also be cleared on the surfaces, or they point into an emptied pool. Test save and load twice in the same level, after shooting at the walls. Source: tanmatsu-halflife patch 0056. Badge: the hang, yes. Belongs: port-game `symptoms/` (stalls) and `playtest.md`, "Unattended runs".
- A code line that misses the L2 cache costs 1305 cycles from flash and 187 from PSRAM (128 bytes, 360 MHz, 200 MHz PSRAM). With a flat profile and a big engine, look there: CACHE_L2_IBUS0_ACS_NXTLVL_RD_CNT counts the lines. Source: tanmatsu-halflife NOTES, "What code in flash costs". Badge: yes. Belongs: port-game `symptoms/6-slow.md`.
- FreeRTOS run-time statistics (`CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS`) give each core's idle time from the IDLE0 and IDLE1 tasks: one heartbeat line showed core 0 at 99 % and core 1 half idle, which a sampling profiler of one task cannot show. Use `vTaskGetInfo(task, &info, pdFALSE, eReady)` for a few tasks by name, not `uxTaskGetSystemState()`: that one scans every task's free stack in a critical section, and a 512 KB stack in PSRAM made the DPI refresh late (9 blinks in 100 s, 0 after the change). Source: tanmatsu-halflife `main/main.c` `task_load_log()`, builds 73 to 77. Badge: yes. Belongs: port-game `diagnostics.md`.
- A Quake-family software renderer can prepare its models while another core still draws the walls: keep the span memory alive past R_ScanEdges, queue the opaque triangles at R_DrawTriangle, and draw them only when all walls are done (they need the depth buffer). Compile r_polyse.c a second time with renamed globals for the other core. R_DrawTriangle's row buffer (MAXHEIGHT rows, 38 KB) does not fit a task stack. Source: tanmatsu-halflife patch 0061, `port/hl_triangles.c`, builds 78 to 80. Badge: yes, 5 %. Belongs: port-game `symptoms/6-slow.md`.
- ESP-IDF's log texts take about 120 KB of an app: LOG_LOCAL_LEVEL=ESP_LOG_NONE for every component but your own, set in a loop over BUILD_COMPONENTS, makes a debug build as small as the release build. Source: tanmatsu-halflife `CMakeLists.txt`, SMALL=1. Badge: yes. Belongs: port-game `scaffold/size-and-make.md`.
- To measure a gain of 1 to 2 %, switch the old and the new code in turns within one run (a cvar) and log the time for a fixed number of frames at each switch. Order them 1 0 0 1 1 0 0 1, and leave out the first seconds of a level. Two separate runs differ by up to 10 %. Source: tanmatsu-halflife `tools/badgerun/ab_sound.cfg`, build 76; the idea is from the GTA 3 port. Badge: yes. Belongs: port-game `diagnostics.md`.
- The half of a Quake-family mixer that can go to another core without locks is the part after the channels: room effect, gain and copy to the ring. The channel loop loads sounds, frees channels and moves mouths. Source: tanmatsu-halflife patch 0060. Badge: yes, 1.7 % standing still. Belongs: port-game `audio.md`.
- With `CONFIG_PM_ENABLE` and automatic DFS the CPU may run at 40 MHz when idle, but the MIPI DPI panel driver holds `ESP_PM_CPU_FREQ_MAX` as long as the panel exists (ESP-IDF `esp_lcd_panel_dpi.c`), so a Tanmatsu app with the display on always runs at full clock. Badge: no (source only). Belongs: tanmatsu `conventions.md`.
- The tpk profiler names ROM code "??": `memset` and `memcpy` run from the chip's ROM (0x4fc1xxxx), and the ESP-IDF ROM linker scripts do not list them. Look at the return address to find the caller. Source: tanmatsu-halflife build 72 profile. Badge: yes. Belongs: port-game `diagnostics.md`.
