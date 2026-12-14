# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Copy the parts of the pinned upstream trees that the badge build compiles
# into the build folder, and apply the patches in patches/ to the copies. The
# submodules themselves stay unmodified. The copy is made again when a patch
# or a submodule commit changes (the stamp).
#
# Sets XASH_PATCHED, HLSDK_PATCHED, XASH_COMMIT, XASH_COMMIT_DATE and HLSDK_COMMIT,
# and for each game branch of hlsdk-portable (HL_GAMES: gearbox from the
# opfor branch, bshift from bshift) HLSDK_<GAME>_PATCHED and HLSDK_<GAME>_COMMIT.

set(_up_xash ${CMAKE_CURRENT_LIST_DIR}/xash3d-fwgs)
set(_up_hlsdk ${CMAKE_CURRENT_LIST_DIR}/hlsdk-portable)
set(_up_patches ${CMAKE_CURRENT_LIST_DIR}/../../patches)
set(XASH_PATCHED ${CMAKE_BINARY_DIR}/upstream/xash3d-fwgs)
set(HLSDK_PATCHED ${CMAKE_BINARY_DIR}/upstream/hlsdk-portable)

find_program(_up_patch patch REQUIRED)
find_package(Git REQUIRED)

function(_up_head dir out)
    execute_process(COMMAND ${GIT_EXECUTABLE} -C ${dir} rev-parse HEAD
        OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    set(${out} ${head} PARENT_SCOPE)
endfunction()

execute_process(COMMAND ${GIT_EXECUTABLE} -C ${_up_xash} log -1 --format=%h
    OUTPUT_VARIABLE XASH_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND ${GIT_EXECUTABLE} -C ${_up_xash} log -1 --format=%cd --date=short
    OUTPUT_VARIABLE XASH_COMMIT_DATE OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND ${GIT_EXECUTABLE} -C ${_up_hlsdk} log -1 --format=%h
    OUTPUT_VARIABLE HLSDK_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE)

# (source tree, copy, patch folder, parts to copy)
function(_up_prepare src dst patchdir)
    set(parts ${ARGN})
    # A new, changed or removed patch makes CMake run again.
    file(GLOB patches CONFIGURE_DEPENDS ${patchdir}/*.patch)
    list(SORT patches)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${patches})
    set(stamp_text "parts: ${parts}\n")
    foreach(part . ${parts})
        if(EXISTS ${src}/${part}/.git)
            _up_head(${src}/${part} head)
            string(APPEND stamp_text "${part} ${head}\n")
        endif()
    endforeach()
    foreach(p ${patches})
        file(SHA256 ${p} sum)
        string(APPEND stamp_text "${p} ${sum}\n")
    endforeach()
    set(stamp ${dst}.stamp)
    if(EXISTS ${stamp})
        file(READ ${stamp} old)
        if(old STREQUAL stamp_text)
            return()
        endif()
    endif()
    message(STATUS "Copying and patching ${src}")
    file(REMOVE_RECURSE ${dst})
    foreach(part ${parts})
        get_filename_component(parent ${dst}/${part} DIRECTORY)
        file(COPY ${src}/${part} DESTINATION ${parent} PATTERN .git EXCLUDE)
    endforeach()
    foreach(p ${patches})
        execute_process(COMMAND ${_up_patch} -p1 -s --no-backup-if-mismatch -i ${p}
            WORKING_DIRECTORY ${dst} RESULT_VARIABLE rc)
        if(NOT rc EQUAL 0)
            message(FATAL_ERROR "Patch ${p} does not apply to ${src}")
        endif()
    endforeach()
    file(WRITE ${stamp} "${stamp_text}")
endfunction()

_up_prepare(${_up_xash} ${XASH_PATCHED} ${_up_patches}/xash3d-fwgs
    common engine filesystem public pm_shared ref/soft ref/common ref/gl/gl_export.h
    3rdparty/library_suffix 3rdparty/mainui 3rdparty/MultiEmulator 3rdparty/miniz 3rdparty/bzip2)
_up_prepare(${_up_hlsdk} ${HLSDK_PATCHED} ${_up_patches}/hlsdk-portable
    cl_dll dlls common engine pm_shared game_shared public utils/vgui/include freevgui)

# The other games: the same patches on their branches of hlsdk-portable.
set(HL_GAMES gearbox bshift)
set(_up_branch_gearbox opfor)
set(_up_branch_bshift bshift)
foreach(game ${HL_GAMES})
    string(TOUPPER ${game} up)
    set(src ${CMAKE_CURRENT_LIST_DIR}/hlsdk-${_up_branch_${game}})
    set(HLSDK_${up}_PATCHED ${CMAKE_BINARY_DIR}/upstream/hlsdk-${game})
    execute_process(COMMAND ${GIT_EXECUTABLE} -C ${src} log -1 --format=%h
        OUTPUT_VARIABLE HLSDK_${up}_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE)
    _up_prepare(${src} ${HLSDK_${up}_PATCHED} ${_up_patches}/hlsdk-portable
        cl_dll dlls common engine pm_shared game_shared public utils/vgui/include freevgui)
endforeach()

# bzip2's version header (3rdparty/bzip2/wscript)
set(BZ_VERSION 1.1.0-fwgs)
configure_file(${XASH_PATCHED}/3rdparty/bzip2/bzip2/bz_version.h.in
    ${XASH_PATCHED}/3rdparty/bzip2/bzip2/bz_version.h @ONLY)
