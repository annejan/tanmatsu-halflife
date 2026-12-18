# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Xash3D FWGS and the Half-Life game code (hlsdk-portable) for the Tanmatsu.
#
# Both are pinned submodules, never edited. At CMake configure time this file
# copies the parts it compiles into the build folder and applies the patches
# in patches/ there (upstream.cmake). sources.cmake lists the files a host
# build compiles (tools/gen-sources.py).
#
# Upstream's static build (waf --static-linking) is followed: the engine is
# this component's library; the renderer, the file system, the menu, the
# server and the client are each compiled on their own, linked into one
# object with "ld -r", and every symbol but their table of exports is made
# local ("objcopy -G lib_<name>_exports"), so that names the libraries share
# (the client and the server both have pm_shared.c) do not collide. The
# engine finds the tables by library name (platform/misc/lib_static.c,
# generated_library_tables.h). Each object then goes into this component's
# archive, where linker.lf can move its .bss to PSRAM.

set(requires badge-bsp esp_timer esp_app_format esp_hw_support esp_mm freertos fatfs sdmmc lwip
    tpk_display tpk_audio tpk_badge_hid tpk_sdlog tpk_crashlog tpk_profiler)

if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(PRIV_REQUIRES ${requires})
    return()
endif()

include(${CMAKE_CURRENT_LIST_DIR}/upstream.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/sources.cmake)

set(X ${XASH_PATCHED})
set(H ${HLSDK_PATCHED})

# The game code (hlsdk-portable, under Valve's Half-Life 1 SDK licence) as
# a file on the SD card, not in the GPL app: overlay/ and port/hl_overlay.c.
# OFF links it into the app, as builds 1 to 11 did; such an app is for your
# own badge only.
option(HL_GAME_OVERLAY "Game code from the SD card (<game>.ovl), not in the app" ON)
# The PSRAM area that holds one game's server and client, with .bss:
# gearbox.ovl 1,524,000 bytes, valve.ovl and bshift.ovl about 1,235,000.
# What a game leaves free goes to the PSRAM heap (port/hl_overlay.c).
set(HL_OVERLAY_AREA_KB 1536 CACHE STRING "Size of the PSRAM area for the game code overlay" FORCE)
# The engine's busiest functions run from PSRAM, not from flash (hot/,
# port/hl_hot.c). The list is hot/functions.txt; the room for it in flash:
option(HL_HOT_PSRAM "Run the engine's busiest functions from PSRAM" ON)
set(HL_HOT_KB 232 CACHE STRING "Room for the functions that run from PSRAM" FORCE)
if(HL_GAME_OVERLAY)
    set(hl_game_overlay 1)
else()
    set(hl_game_overlay 0)
endif()

# ---- Settings ----
#
# The memory settings measured on the host (NOTES.md, "Patched, third
# round"). The network code compiles against lwIP's sockets; the engine
# runs with -noip -noip6 (main/main.c), so it opens none: single player
# goes through the engine's loopback. (XASH_NO_NETWORK's stub header no
# longer fits the engine: it has no IPv6 or sockaddr_storage.)
set(xash_defines
    XASH_ESPIDF_PORT=1
    XASH_STATIC_LIBS=1
    XASH_LOW_MEMORY=2
    XASH_LOW_MEMORY_KEEP_SOUNDS=1
    XASH_GAMEDIR="valve"
    XASH_REF_SOFT_ENABLED=1
    HISTORY_MAX=16
    XASH_SOFT_MIPS_WORLD_ONLY=1
    XASH_SOFT_INDEXED_SKINS=1
    XASH_SOFT_COMPUTED_ALPHA=1
    XASH_MEXTRASURF_SLIM=1
    DEFAULT_MAX_EDICTS=900
    MAX_SFX=2048
    # 1 MB: build 7 ran out of memory at the first level change (c0a0a)
    "XASH_SOUND_CACHE_LIMIT=(1024*1024)"
    # No room for a block: the idle sounds go first (patch 0057).
    XASH_MEM_DROP_SOUNDS=1
    # No room for the buffer of a save: the surface cache lends it (patch 0058).
    XASH_SAVE_IN_SURFCACHE=1
    # No 32 KB memset for each packet (patch 0059).
    XASH_NETCHAN_TAIL_CLEAR=1
    # The second half of the sound mixing on core 1 (patch 0060, hl_sound.c).
    XASH_SOUND_FINISH_HOOK=1
    # One level's save state in one block: 4 MB (upstream) did not fit at
    # the first level change (build 8). c2a1 needs 131 KB.
    # One block for every save and level change. The biggest save of all 229
    # levels is 247 KB. 1 MB found no room after some play in of1a1; 512 KB
    # also fits in the image heap, which is mostly free in play.
    SAVE_HEAPSIZE=0x80000
    XASH_GAME_OVERLAY=${hl_game_overlay}
    # Memory for the game overlay (1.23 MB of PSRAM, build 12):
    SEPARATE_BLIT                           # two 256-entry tables, not 384 KB (patch 0014)
    "XASH_SOFT_SURFCACHE_SIZE=(1024*1024)"  # was 1.87 MB at 400x240 (patch 0015)
    # 128 bytes for each texture name, not 256 (patch 0017): the longest
    # name loaded on the tram ride and in c2a1 had 45 characters.
    XASH_SOFT_IMAGE_NAME_LEN=128
    # 1536 texture slots, not 1024 (patch 0032), 228 bytes each: Opposing
    # Force needs 945 to 1108 from a fresh start (of1a1 1075, of4a2 1108),
    # and slots stay taken across level changes (1265 after all 43 maps).
    XASH_SOFT_MAX_TEXTURES=1536
    # A texture's 16-bit pixels in the main heap, not between the 8-bit
    # indexes in the level heap (patch 0034): Opposing Force's of1a1 left
    # 2 MB free there in pieces of 143 KB and less (build 42).
    XASH_SOFT_PIXEL_POOL=1
    # A studio skin is read from its model file when first drawn (patch
    # 0035): of1a1 loads 634 skins (5.7 MB) and draws 25 at the start.
    XASH_SOFT_LAZY_SKINS=1
    # The same for the frames of Half-Life sprites (patch 0036): of1a1 loads
    # 218 frames (1.58 MB), HUD night vision and CTF among them.
    XASH_SOFT_LAZY_SPRITES=1
    # The table of memory pools made once for 512 pools, doubled when full,
    # not moved for every new pool (patch 0037).
    XASH_POOLCHAIN_MIN=512
    # View and player weapon models (models/v_*, models/p_*) are loaded at
    # their first use, not when the level precaches them (patch 0039).
    XASH_LAZY_VIEW_MODELS=1
    # A studio model keeps its file buffer as its data instead of a copy,
    # so its load needs its size once, not twice (patch 0040).
    XASH_STUDIO_ADOPT_BUFFER=1
    # ImageLib's pool in a heap of its own (patch 0041, port/hl_arenas.c).
    XASH_MEM_IMAGE_ARENA=1
    # Sky faces at half size, 128x128: six take 192 KB, not 768 KB (patch
    # 0044).
    XASH_SOFT_HALF_SKY=1
    # World textures as 8-bit indexes, each mip level with 256 colours or
    # fewer (patch 0021): 0.6 MB less at c2a5 on the host, same pictures.
    XASH_SOFT_INDEXED_WORLD=1
    # TriAPI texture coordinates in float, not double (patch 0022): about
    # 8% of play in c2a1 went to the ROM's soft double functions.
    XASH_SOFT_FLOAT_TEXCOORD=1
    # Faster level loads (patch 0023): FAT ignores case, so no folder
    # listing per lookup; submodel origins from one pass over the entities.
    XASH_FS_CASE_INSENSITIVE=1
    XASH_MODEL_ORIGIN_TABLE=1
    # PAK search skips names without the pattern's literal prefix (patch
    # 0024): the image loader searches "name.*" in 4000+ entries per texture.
    XASH_FS_PAK_PREFIX_SEARCH=1
    # sin, cos and friends in float in the shared maths (patch 0025): the
    # double versions were about 8% of play in c2a1 (build 25 profile).
    XASH_FLOAT_TRIG=1
    # The picture converted to RGB565 and presented on core 1
    # (patch 0026, R_BlitScreenHook in port/hl_vid.c).
    XASH_SOFT_BLIT_HOOK=1
    # The spans of solid surfaces drawn on both cores (patch 0048,
    # port/hl_spans.c): 18% of play in c2a1 (build 29 profile).
    XASH_SOFT_SPAN_HOOK=1
    # The models prepared while core 1 still draws walls, their triangles
    # drawn there after them (patch 0061, hl_spans.c, hl_triangles.c).
    XASH_SOFT_TRIANGLE_HOOK=1
    # A flickering lamp's walls drawn once per change, not twice (patch 0050).
    XASH_SOFT_STYLE_ONCE=1
    # Wall pictures through a 16 KB table in internal RAM (patch 0051): 13%
    # of play in ba_canal1 (build 62 profile).
    XASH_SOFT_LIT_PALETTE=1
    "XASH_SOFT_FAST_BSS=__attribute__((section(\".noinit.hl_fast\")))"
    # Screen fades through a table (patch 0052): 5 to 7% of ba_canal1.
    XASH_SOFT_FLAT_FILL=1
    # A model's points are lit only when a triangle that uses them is drawn
    # (patch 0053): models are 28% of play in c2a1 (build 64 profile).
    XASH_SOFT_LAZY_MESH=1
    # float where upstream keeps a float's difference or copy in double (0054)
    XASH_REF_FLOAT_MATHS=1
    XASH_LAZY_FACE_BEVELS=1
    # A WAV's samples stay in the buffer the file was read into (patch
    # 0018): build 14 ran out at c0a0c on a 797 KB sound that took two
    # blocks of its size at once.
    XASH_SOUND_IN_PLACE=1
    # After each level start the engine log lists every pool and each block
    # of 128 KB or more (patch 0019).
    XASH_MEMLIST_ON_CONNECT=128
    # A save copies each level's state file into the save through this
    # buffer; 1 MB (upstream) did not fit in c1a0 (build 15, patch 0020).
    "FILE_COPY_SIZE=(64*1024)"
    DEFAULT_MAX_TENTS=300                   # was 500, x1724 bytes (patch 0015)
    DEFAULT_MAX_PARTICLES=2048              # was 4096, x56 bytes (patch 0015)
    # Heaps by lifetime (patch 0012, port/hl_arenas.c): a level heap for
    # models, their textures and the client's entity arrays, a sound heap
    # for the sound cache and files read whole. In one heap, level changes
    # cut it into pieces too small for c0a0c's lighting (builds 9, 13).
    XASH_MEM_ARENAS=1
    XASH_MINIZ=1
    MINIZ_NO_ARCHIVE_APIS
    "ALLOCA_H=<alloca.h>"
    HAVE_STRNCASECMP=1
    HAVE_STRCASECMP=1
    HAVE_STRCASESTR=1
    HAVE_STRCHRNUL=1
    HAVE_STRLCPY=1
    HAVE_STRLCAT=1
    HAVE_STRNLEN=1
    _GNU_SOURCE=1
)

# The P4's mask ROM has an older miniz, and ESP-IDF's esp32p4.rom.ld gives
# its functions fixed addresses (tinfl_decompress = 0x4fc000f8). Those
# override miniz.c's own: mz_inflate then called the ROM's tinfl with a
# newer state struct and crashed in memcpy on the first zip read (badge,
# build 4: extras.pk3). Rename the 16 clashing names in every unit that
# sees miniz.h.
foreach(rom_name mz_adler32 mz_free tdefl_compress tdefl_compress_buffer
        tdefl_compress_mem_to_heap tdefl_compress_mem_to_mem tdefl_compress_mem_to_output tdefl_get_adler32
        tdefl_get_prev_return_status tdefl_init tdefl_write_image_to_png_file_in_memory
        tdefl_write_image_to_png_file_in_memory_ex tinfl_decompress tinfl_decompress_mem_to_callback tinfl_decompress_mem_to_heap tinfl_decompress_mem_to_mem)
    list(APPEND xash_defines ${rom_name}=xash_${rom_name})
endforeach()


set(xash_includes
    ${X}/engine ${X}/engine/common ${X}/engine/common/imagelib ${X}/engine/common/soundlib
    ${X}/engine/server ${X}/engine/client ${X}/engine/client/vgui ${X}/engine/platform
    ${X}/filesystem ${X}/public ${X}/common ${X}/pm_shared
    ${X}/3rdparty/library_suffix/include ${X}/3rdparty/MultiEmulator/include
    ${X}/3rdparty/miniz ${X}/3rdparty/bzip2/bzip2
)
# Upstream code is not ours to fix: no warnings. riscv32-esp-elf's uint32_t
# is unsigned long, so unsigned int * and uint32_t * pointers, the same
# size, do not match (CRC32_t, dword).
set(upstream_c_opts -w -Wno-error=incompatible-pointer-types -Wno-error=int-conversion
    -std=gnu17 -ffunction-sections -fdata-sections -fno-strict-aliasing)
# The C code's double maths on floats in float (port/hl_float_c.h). Without
# errno and trapping maths sqrtf and ceilf become FPU instructions.
set(float_c_opts -fno-math-errno -fno-trapping-math -include ${CMAKE_CURRENT_LIST_DIR}/port/hl_float_c.h)
set(upstream_cxx_opts -w -fpermissive -std=gnu++17 -fno-exceptions -fno-rtti
    -ffunction-sections -fdata-sections -fno-strict-aliasing)

# hlsdk-portable's defines on a POSIX host (its wscript, EXPORT_DEFINES_LIST)
set(hlsdk_defines
    stricmp=strcasecmp strnicmp=strncasecmp _snprintf=snprintf _vsnprintf=vsnprintf
    _LINUX=1 LINUX=1 CLIENT_WEAPONS=1 CROWBAR_FIX_RAPID_CROWBAR=1 SPEAKABLE_TARGETS=1
    HAVE_STRLCPY=1 HAVE_STRLCAT=1 HISTORY_MAX=16
)

# ---- The engine: this component ----

# Voice chat needs Opus: port/hl_voice.c instead. MP3, Ogg Vorbis and Ogg
# Opus need their libraries: port/hl_codecs.c instead, for now.
list(REMOVE_ITEM XASH_ENGINE_SRCS engine/client/sound/voice.c engine/client/soundlib/snd_mp3.c
    engine/client/soundlib/snd_ogg_vorbis.c engine/client/soundlib/snd_ogg_opus.c
    # where the executable is: there is no file (port/hl_sys.c)
    engine/common/whereami.c)
list(TRANSFORM XASH_ENGINE_SRCS PREPEND ${X}/)
set(engine_srcs ${XASH_ENGINE_SRCS}
    ${X}/engine/platform/misc/lib_static.c
    ${X}/3rdparty/miniz/miniz.c
    ${X}/3rdparty/bzip2/bzip2/blocksort.c ${X}/3rdparty/bzip2/bzip2/huffman.c
    ${X}/3rdparty/bzip2/bzip2/crctable.c ${X}/3rdparty/bzip2/bzip2/randtable.c
    ${X}/3rdparty/bzip2/bzip2/compress.c ${X}/3rdparty/bzip2/bzip2/decompress.c
    ${X}/3rdparty/bzip2/bzip2/bzlib.c
)
set(port_srcs
    port/hl_sys.c
    port/hl_vid.c
    port/hl_input.c
    port/hl_sound.c
    port/hl_voice.c
    port/hl_codecs.c
    port/hl_fsfile.c
    port/hl_libc.c
    port/hl_net.c
    port/hl_cwd.c
    port/hl_arenas.c
    port/hl_fastread.c
)
if(HL_GAME_OVERLAY)
    list(APPEND port_srcs port/hl_overlay.c)
endif()
if(HL_HOT_PSRAM)
    list(APPEND port_srcs port/hl_hot.c port/hl_hot_image.c)
endif()

file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/generated)
idf_component_register(
    SRCS ${engine_srcs} ${port_srcs}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS ${xash_includes} ${CMAKE_CURRENT_BINARY_DIR}/generated overlay
    PRIV_REQUIRES ${requires}
    LDFRAGMENTS linker.lf
)

# A current directory for the engine (port/hl_cwd.c): ESP-IDF has none.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=open,--wrap=fopen,--wrap=stat,--wrap=mkdir,--wrap=opendir"
    "-Wl,--wrap=remove,--wrap=rename,--wrap=chdir,--wrap=getcwd"
    # Big reads through an aligned buffer, small ones through a sector
    # cache (port/hl_fastread.c).
    "-Wl,--wrap=read,--wrap=sdmmc_read_sectors,--wrap=sdmmc_write_sectors,--wrap=sdmmc_erase_sectors")

target_compile_definitions(${COMPONENT_LIB} PRIVATE ${xash_defines} ENGINE_DLL=1)
set_source_files_properties(${engine_srcs} PROPERTIES COMPILE_OPTIONS "${upstream_c_opts};${float_c_opts};-Os")
set_source_files_properties(${port_srcs} PROPERTIES COMPILE_OPTIONS "-Os;-Wno-error=incompatible-pointer-types")
# The files that take the most time in play at -O2 (build 63 profiles of
# ba_canal1 and c2a1): mixing, network messages, collision, physics.
set(engine_hot_files client/sound/s_mix.c client/sound/s_dsp.c common/net_encode.c common/net_buffer.c
    common/pm_trace.c common/pm_surface.c common/mod_bmodel.c common/world.c server/sv_world.c server/sv_phys.c
    server/sv_pmove.c server/sv_frame.c server/sv_move.c client/dll_int/cl_pmove.c client/cl_frame.c)
list(TRANSFORM engine_hot_files PREPEND ${X}/engine/)
set_source_files_properties(${engine_hot_files} PROPERTIES COMPILE_OPTIONS "${upstream_c_opts};${float_c_opts};-O2")
set_source_files_properties(port/hl_codecs.c PROPERTIES COMPILE_OPTIONS "-O2;-Wno-error=incompatible-pointer-types")
set_source_files_properties(${X}/public/build_vcs.c PROPERTIES COMPILE_DEFINITIONS
    "XASH_BUILD_COMMIT=\"${XASH_COMMIT}\";XASH_BUILD_BRANCH=\"tanmatsu\";XASH_BUILD_COMMIT_DATE=\"${XASH_COMMIT_DATE}\"")

# ---- The static libraries ----

set(static_libs "")
# OVERLAY <game>: into that game's overlay, not the app. TABLE: the name the
# engine asks for ("server" for server_gearbox), by default the library's.
function(xash_static_lib name)
    cmake_parse_arguments(A "" "EXPORTS;TABLE;OVERLAY" "SRCS;C_OPTIONS;CXX_OPTIONS;DEFINES;INCLUDES" ${ARGN})
    if(NOT A_TABLE)
        set(A_TABLE ${name})
    endif()
    # The table the engine looks the library's functions up in, as waf's
    # xshlib.py writes it (link_helper.c).
    file(STRINGS ${A_EXPORTS} exports)
    set(helper "")
    set(table "")
    foreach(e ${exports})
        string(APPEND helper "extern void ${e}(void);\n")
        string(APPEND table "{ \"${e}\", (void *)&${e} },\n")
    endforeach()
    set(helper_c ${CMAKE_CURRENT_BINARY_DIR}/generated/lib_${name}_exports.c)
    file(CONFIGURE OUTPUT ${helper_c} CONTENT
        "${helper}struct { const char *name; void *func; } lib_${A_TABLE}_exports[] = {\n${table}{ 0, 0 }\n};\n" @ONLY)

    add_library(xl_${name} STATIC EXCLUDE_FROM_ALL ${A_SRCS} ${helper_c})
    target_compile_definitions(xl_${name} PRIVATE ${A_DEFINES})
    target_include_directories(xl_${name} PRIVATE ${A_INCLUDES})
    target_compile_options(xl_${name} PRIVATE
        $<$<COMPILE_LANGUAGE:C>:${A_C_OPTIONS}> $<$<COMPILE_LANGUAGE:CXX>:${A_CXX_OPTIONS}>)

    get_filename_component(tool_dir ${CMAKE_C_COMPILER} DIRECTORY)
    set(merged ${CMAKE_CURRENT_BINARY_DIR}/static/${name}.merged.o)
    set(object ${CMAKE_CURRENT_BINARY_DIR}/static/${name}.o)
    add_custom_command(OUTPUT ${object}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/static
        COMMAND ${tool_dir}/riscv32-esp-elf-ld -r -o ${merged} --whole-archive $<TARGET_FILE:xl_${name}>
        # -R .group: "ld -r" has already merged the library's own COMDAT
        # groups (C++ inline functions, templates). Left as groups, the final
        # link would keep one library's copy of, say, Vector::Length() and
        # drop the other's, whose callers point at a symbol that -G made
        # local: "defined in discarded section".
        COMMAND ${tool_dir}/riscv32-esp-elf-objcopy -G lib_${A_TABLE}_exports -R .group ${merged} ${object}
        DEPENDS xl_${name}
        COMMENT "Linking the static library ${name}"
        VERBATIM)
    set_source_files_properties(${object} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    if(A_OVERLAY AND HL_GAME_OVERLAY)
        # Into the game overlay, not the app (see the end of this file)
        set(overlay_objects_${A_OVERLAY} ${overlay_objects_${A_OVERLAY}} ${object} PARENT_SCOPE)
        add_custom_target(xl_${name}_object DEPENDS ${object})
        return()
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE ${object})
    set(static_libs ${static_libs} ${name} PARENT_SCOPE)
endfunction()

set(ref_c_opts ${upstream_c_opts} ${float_c_opts} -Os)
list(TRANSFORM XASH_REF_SOFT_SRCS PREPEND ${X}/)
# The renderer's hot files at -O2, the rest at -Os: span, edge, polygon
# and model drawing were 35% of play in c2a1 (build 29 profile).
set(ref_hot_files r_scan.c r_triapi.c r_trialias.c r_aclip.c r_rast.c r_polyse.c r_edge.c r_bsp.c r_studio.c
    r_surf.c r_draw.c r_misc.c)
list(TRANSFORM ref_hot_files PREPEND ${X}/ref/soft/)
list(APPEND ref_hot_files ${X}/ref/common/ref_light.c ${X}/ref/common/ref_math.c)
set(ref_port_srcs ${CMAKE_CURRENT_LIST_DIR}/port/hl_spans.c ${CMAKE_CURRENT_LIST_DIR}/port/hl_triangles.c)
set_source_files_properties(${ref_hot_files} ${ref_port_srcs} PROPERTIES COMPILE_OPTIONS "-O2")
xash_static_lib(ref_soft
    SRCS ${XASH_REF_SOFT_SRCS} ${ref_port_srcs}
    EXPORTS ${CMAKE_CURRENT_LIST_DIR}/exports/ref_soft.txt
    C_OPTIONS ${ref_c_opts}
    DEFINES ${xash_defines} REF_DLL=1
    INCLUDES ${X}/ref/soft ${X}/ref/common ${X}/engine ${X}/engine/common ${X}/engine/common/imagelib
             ${X}/filesystem ${X}/public ${X}/common ${X}/pm_shared ${X}/3rdparty/library_suffix/include)

list(TRANSFORM XASH_FILESYSTEM_SRCS PREPEND ${X}/)
xash_static_lib(filesystem_stdio
    SRCS ${XASH_FILESYSTEM_SRCS}
    EXPORTS ${CMAKE_CURRENT_LIST_DIR}/exports/filesystem_stdio.txt
    C_OPTIONS ${upstream_c_opts} -Os
    CXX_OPTIONS ${upstream_cxx_opts} -Os
    DEFINES ${xash_defines}
    INCLUDES ${X}/filesystem ${X}/public ${X}/common ${X}/pm_shared ${X}/engine
             ${X}/3rdparty/library_suffix/include ${X}/3rdparty/miniz)

set(M ${X}/3rdparty/mainui)
list(TRANSFORM XASH_MENU_SRCS PREPEND ${X}/)
xash_static_lib(menu
    SRCS ${XASH_MENU_SRCS}
    EXPORTS ${CMAKE_CURRENT_LIST_DIR}/exports/menu.txt
    CXX_OPTIONS ${upstream_cxx_opts} -Os
    DEFINES XASH_LOW_MEMORY=2 "STDINT_H=<cstdint>" MAINUI_USE_CUSTOM_FONT_RENDER=1 _GNU_SOURCE=1
    INCLUDES ${M} ${M}/miniutl ${M}/font ${M}/controls ${M}/menus ${M}/model
             ${M}/sdk_includes/common ${M}/sdk_includes/engine ${M}/sdk_includes/public ${M}/sdk_includes/pm_shared)

# The game code of each game (hlsdk-portable and its game branches,
# upstream.cmake): a server and a client, into <game>.ovl. Without the
# overlay only Half-Life itself, linked into the app.
# The game code's double maths in float (port/hl_float_math.h).
set(hlsdk_float_math -include ${CMAKE_CURRENT_LIST_DIR}/port/hl_float_math.h)
# The client's VGUI (freevgui) uses dynamic_cast: RTTI for the client only
# (and CONFIG_COMPILER_CXX_RTTI, for the libstdc++ that has it).
set(client_cxx_opts ${upstream_cxx_opts})
list(REMOVE_ITEM client_cxx_opts -fno-rtti)
set(HLSDK_VALVE_PATCHED ${H})
set(HLSDK_VALVE_COMMIT ${HLSDK_COMMIT})
set(HLSDK_VALVE_SERVER_SRCS ${HLSDK_SERVER_SRCS})
set(HLSDK_VALVE_CLIENT_SRCS ${HLSDK_CLIENT_SRCS})
set(hl_overlay_games valve)
set(exports_valve "")
if(HL_GAME_OVERLAY)
    foreach(game ${HL_GAMES})
        include(${CMAKE_CURRENT_LIST_DIR}/games/${game}.cmake)
        list(APPEND hl_overlay_games ${game})
        set(exports_${game} -${game})
    endforeach()
endif()
foreach(game ${hl_overlay_games})
    string(TOUPPER ${game} up)
    set(G ${HLSDK_${up}_PATCHED})
    if(game STREQUAL "valve")
        set(suffix "")
    else()
        set(suffix _${game})
    endif()
    if(HL_GAME_OVERLAY)
        set(overlay OVERLAY ${game})
    else()
        set(overlay "")
    endif()
    set(hlsdk_includes ${G}/dlls ${G}/common ${G}/engine ${G}/pm_shared ${G}/game_shared ${G}/public)
    if(game STREQUAL "gearbox")
        list(APPEND hlsdk_includes ${G}/dlls/gearbox)
    endif()
    set(srcs ${HLSDK_${up}_SERVER_SRCS})
    list(TRANSFORM srcs PREPEND ${G}/)
    xash_static_lib(server${suffix} ${overlay} TABLE server
        SRCS ${srcs}
        EXPORTS ${CMAKE_CURRENT_LIST_DIR}/exports/server${exports_${game}}.txt
        C_OPTIONS ${upstream_c_opts} -Os ${hlsdk_float_math}
        CXX_OPTIONS ${upstream_cxx_opts} -Os ${hlsdk_float_math}
        DEFINES ${hlsdk_defines}
        INCLUDES ${hlsdk_includes})
    set(srcs ${HLSDK_${up}_CLIENT_SRCS})
    list(TRANSFORM srcs PREPEND ${G}/)
    xash_static_lib(client${suffix} ${overlay} TABLE client
        SRCS ${srcs}
        EXPORTS ${CMAKE_CURRENT_LIST_DIR}/exports/client.txt
        C_OPTIONS ${upstream_c_opts} -Os ${hlsdk_float_math}
        CXX_OPTIONS ${client_cxx_opts} -frtti -Os ${hlsdk_float_math}
        DEFINES ${hlsdk_defines} CLIENT_DLL INTERNAL_VGUI_SUPPORT
        INCLUDES ${G}/cl_dll ${hlsdk_includes} ${G}/utils/vgui/include ${G}/freevgui)
endforeach()

# The engine's table of the static libraries (waf's xshlib.py,
# generated_library_tables.h)
set(externs "")
set(table "")
foreach(name ${static_libs})
    string(APPEND externs "extern table_t lib_${name}_exports[];\n")
    string(APPEND table "{ \"${name}\", &lib_${name}_exports },\n")
endforeach()
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/generated_library_tables.h CONTENT
    "${externs}struct { const char *name; void *func; } libs[] = {\n${table}{ 0, 0 }\n};\n" @ONLY)

# ---- Hot functions in PSRAM ----
#
# hot/functions.txt as input sections of hot/hot.ld.in. The main project's
# CMakeLists.txt adds the script to the app's link, ahead of ESP-IDF's own,
# and runs hot/fill_image.py after it.
if(HL_HOT_PSRAM)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/hot/functions.txt)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE HL_HOT_KB=${HL_HOT_KB})
    file(STRINGS hot/functions.txt hot_lines REGEX "^(engine|maths) ")
    set(HL_HOT_INPUT "")
    foreach(line ${hot_lines})
        string(REGEX REPLACE "^(engine|maths) (.*)$" "\\2" name "${line}")
        if(line MATCHES "^engine")
            set(from "*libxash3d.a:*")
        else()
            set(from "*libc.a:libm_*")
        endif()
        # With the compiler's copies of it (.isra.0, .constprop.0, .part.0)
        string(APPEND HL_HOT_INPUT
            "        ${from}(.text.${name} .text.${name}.isra.* .text.${name}.constprop.* .text.${name}.part.* .rodata.${name})\n")
    endforeach()
    configure_file(hot/hot.ld.in ${CMAKE_CURRENT_BINARY_DIR}/hot.ld @ONLY)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,-u,hl_hot_load" "-Wl,-u,hl_hot_image")
    set_property(GLOBAL PROPERTY HL_HOT_SCRIPT ${CMAKE_CURRENT_BINARY_DIR}/hot.ld)
    set_property(GLOBAL PROPERTY HL_HOT_FILL ${CMAKE_CURRENT_LIST_DIR}/hot/fill_image.py)
endif()

# ---- The game overlay ----
#
# The server and the client go into <game>.ovl, which the main project's
# CMakeLists.txt links after the app, against its symbols
# (overlay/link_overlay.py). The app must keep every function the game code
# calls: overlay_externs.rsp lists them for the app's link.
if(HL_GAME_OVERLAY)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE HL_OVERLAY_AREA_KB=${HL_OVERLAY_AREA_KB})
    # One head per game: its name and the commit of its game code.
    set(overlay_objects "")
    foreach(game ${hl_overlay_games})
        string(TOUPPER ${game} up)
        add_library(hl_overlay_head_${game} OBJECT EXCLUDE_FROM_ALL overlay/hl_overlay_head.c)
        target_compile_definitions(hl_overlay_head_${game} PRIVATE HLSDK_COMMIT="${HLSDK_${up}_COMMIT}"
            HLSDK_BRANCH="${game}")
        target_include_directories(hl_overlay_head_${game} PRIVATE overlay)
        list(APPEND overlay_objects ${overlay_objects_${game}})
        set_property(GLOBAL PROPERTY HL_OVERLAY_OBJECTS_${game} ${overlay_objects_${game}})
    endforeach()
    set_property(GLOBAL PROPERTY HL_OVERLAY_GAMES ${hl_overlay_games})

    idf_build_get_property(python PYTHON)
    get_filename_component(tool_dir ${CMAKE_C_COMPILER} DIRECTORY)
    set(externs ${CMAKE_CURRENT_BINARY_DIR}/overlay_externs.rsp)
    add_custom_command(OUTPUT ${externs}
        COMMAND ${python} ${CMAKE_CURRENT_LIST_DIR}/overlay/overlay_externs.py --nm ${tool_dir}/riscv32-esp-elf-nm
            --out ${externs} ${overlay_objects}
        DEPENDS ${CMAKE_CURRENT_LIST_DIR}/overlay/overlay_externs.py ${overlay_objects}
        COMMENT "Listing what the game code uses from the app"
        VERBATIM)
    add_custom_target(hl_overlay_externs DEPENDS ${externs})

    # For the main project's CMakeLists.txt
    set_property(GLOBAL PROPERTY HL_OVERLAY_EXTERNS ${externs})
    set_property(GLOBAL PROPERTY HL_OVERLAY_DIR ${CMAKE_CURRENT_LIST_DIR}/overlay)
endif()
