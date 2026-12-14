# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
idf_component_register(
	SRCS
		"main.c"
		"font/font8x8.c"
	PRIV_REQUIRES
		esp_app_format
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
