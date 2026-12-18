# SPDX-FileCopyrightText: 2024 Nicolai Electronics
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
cmake_minimum_required(VERSION 3.16)
# tanmatsu-port-kit's components (the submodule port-kit/)
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/port-kit/components)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(application)

# make build SMALL=1 (sdkconfigs/small): no log texts from ESP-IDF and the
# other components (about 70 KB), info lines from our own.
idf_build_get_property(hl_sdkconfig_defaults SDKCONFIG_DEFAULTS)
if("${hl_sdkconfig_defaults}" MATCHES "sdkconfigs/small")
    set(hl_own main xash3d tpk_display tpk_audio tpk_sdlog tpk_crashlog tpk_profiler)
    idf_build_get_property(hl_components BUILD_COMPONENTS)
    foreach(component ${hl_components})
        idf_component_get_property(lib ${component} COMPONENT_LIB)
        idf_component_get_property(name ${component} COMPONENT_NAME)
        get_target_property(type ${lib} TYPE)
        if(type STREQUAL "INTERFACE_LIBRARY")
            continue()
        endif()
        if(name IN_LIST hl_own)
            target_compile_definitions(${lib} PRIVATE LOG_LOCAL_LEVEL=ESP_LOG_INFO)
        else()
            target_compile_definitions(${lib} PRIVATE LOG_LOCAL_LEVEL=ESP_LOG_NONE)
        endif()
    endforeach()
endif()

# The engine's busiest functions, linked to run from PSRAM
# (components/xash3d/hot/). Their bytes go into the app's read-only data
# right after the link, before the app's image and the overlays are made.
get_property(hl_hot_script GLOBAL PROPERTY HL_HOT_SCRIPT)
if(hl_hot_script)
    idf_build_get_property(exe EXECUTABLE)
    idf_build_get_property(python PYTHON)
    get_property(hl_hot_fill GLOBAL PROPERTY HL_HOT_FILL)
    target_link_options(${exe} PRIVATE "-T" "${hl_hot_script}")
    set_property(TARGET ${exe} APPEND PROPERTY LINK_DEPENDS ${hl_hot_script} ${hl_hot_fill})
    add_custom_command(TARGET ${exe} POST_BUILD
        COMMAND ${python} ${hl_hot_fill} $<TARGET_FILE:${exe}>
        VERBATIM)
endif()

# The game overlay (components/xash3d/CMakeLists.txt): linked after the app,
# against its symbols, to build/<device>/valve.ovl. The app keeps what the
# game code uses (overlay_externs.rsp), so it is linked after the game
# code is compiled. After tanmatsu-scummvm's plugins.
get_property(hl_overlay_games GLOBAL PROPERTY HL_OVERLAY_GAMES)
if(hl_overlay_games)
    idf_build_get_property(exe EXECUTABLE)
    idf_build_get_property(python PYTHON)
    get_property(externs GLOBAL PROPERTY HL_OVERLAY_EXTERNS)
    get_property(overlay_dir GLOBAL PROPERTY HL_OVERLAY_DIR)
    add_dependencies(${exe} hl_overlay_externs)
    set_property(TARGET ${exe} APPEND PROPERTY LINK_DEPENDS ${externs})
    target_link_options(${exe} PRIVATE "-Wl,@${externs}")
    get_filename_component(tool_dir ${CMAKE_C_COMPILER} DIRECTORY)
    set(outs "")
    # One <game>.ovl per game: valve (Half-Life), gearbox (Opposing Force),
    # bshift (Blue Shift).
    foreach(game ${hl_overlay_games})
        get_property(objects GLOBAL PROPERTY HL_OVERLAY_OBJECTS_${game})
        set(out ${CMAKE_BINARY_DIR}/${game}.ovl)
        add_custom_command(OUTPUT ${out}
            COMMAND ${python} ${overlay_dir}/link_overlay.py --name ${game} --app $<TARGET_FILE:${exe}>
                --head $<TARGET_OBJECTS:hl_overlay_head_${game}> --lds ${overlay_dir}/overlay.ld --out ${out}
                --cc ${CMAKE_C_COMPILER} --nm ${tool_dir}/riscv32-esp-elf-nm
                --objcopy ${tool_dir}/riscv32-esp-elf-objcopy ${objects}
            DEPENDS ${exe} hl_overlay_head_${game} ${objects} ${overlay_dir}/link_overlay.py ${overlay_dir}/overlay.ld
            COMMENT "Linking the game overlay ${game}.ovl"
            VERBATIM)
        list(APPEND outs ${out})
    endforeach()
    add_custom_target(hl_overlays ALL DEPENDS ${outs})
endif()
