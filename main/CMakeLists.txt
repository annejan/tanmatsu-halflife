# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
# Debug builds time the panel's refreshes (refresh_watch.c).
if(NOT CONFIG_LOG_DEFAULT_LEVEL_NONE)
	set(refresh_watch "refresh_watch.c")
endif()
idf_component_register(
	SRCS
		"main.c"
		${refresh_watch}
		"entry.c"
		"font/font8x8.c"
	PRIV_REQUIRES
		esp_app_format
		esp_driver_dma
		esp_timer
		fatfs
		nvs_flash
		badge-bsp
		xash3d
		tpk_badge_hid
		tpk_display
		tpk_audio
		tpk_sdlog
		tpk_crashlog
		tpk_profiler
	INCLUDE_DIRS
		"."
)
# The engine's exit() goes back to the launcher (main.c, __wrap_exit).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=exit")
# Our own entry point drops stale flash cache lines left by the AppFS
# bootloader, then calls call_start_cpu0 (entry.c). -e on the command line
# takes precedence over ENTRY() in ESP-IDF's linker script.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,-e,hl_call_start_cpu0" "-Wl,-u,hl_call_start_cpu0")
if(NOT CONFIG_LOG_DEFAULT_LEVEL_NONE)
	target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=dw_gdma_channel_enable_ctrl")
endif()
