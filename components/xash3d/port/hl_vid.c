// SPDX-FileCopyrightText: 2020 mittorn
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video backend of Xash3D FWGS for the Tanmatsu, after the engine's DOS
// backend (engine/platform/dos/vid_dos.c): software rendering only, one
// fixed mode. The renderer converts its picture into an RGB565 buffer
// (ref/soft/r_glblit.c), which tpk_display scales and rotates onto the panel
// with the PPA. Two buffers: the renderer fills one while the other is on its
// way to the panel.

#include "platform/platform.h"
#include "input.h"
#include "client.h"
#include "vid_common.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hl_port.h"
#include "tpk_display.h"

static uint16_t* pictures[2];
static int       current;

void Platform_Minimize_f(void) {}

void GL_SwapBuffers(void) {}

qboolean R_Init_Video(ref_graphic_apis_t type) {
    if (type != REF_SOFTWARE) {
        return false;
    }
    if (!VID_SetMode()) {
        return false;
    }
    host.renderinfo_changed = false;
    return true;
}

void R_Free_Video(void) {
    ref.dllFuncs.GL_ClearExtensions();
}

qboolean VID_SetMode(void) {
    R_ChangeDisplaySettings(0, 0, WINDOW_MODE_FULLSCREEN);  // there is one mode
    return true;
}

rserr_t R_ChangeDisplaySettings(int width, int height, window_mode_t window_mode) {
    (void)window_mode;
    width  = HL_RENDER_WIDTH;
    height = HL_RENDER_HEIGHT;
    Con_Reportf("%s: %dx%d, doubled on the panel\n", __func__, width, height);
    if (!ref.dllFuncs.R_SetDisplayTransform(REF_ROTATE_NONE, 0, 0, 1.0f, 1.0f)) {
        Con_Printf(S_WARN "failed to set up the screen transform\n");
    }
    R_SaveVideoMode(width, height, width, height, false);
    return rserr_ok;
}

int GL_SetAttribute(int attr, int val) {
    (void)attr;
    (void)val;
    return 0;
}

int GL_GetAttribute(int attr, int* val) {
    (void)attr;
    (void)val;
    return 0;
}

int R_MaxVideoModes(void) {
    return 0;
}

vidmode_t* R_GetVideoMode(int num) {
    (void)num;
    return NULL;
}

void* GL_GetProcAddress(const char* name) {
    (void)name;
    return NULL;
}

void GL_UpdateSwapInterval(void) {}

qboolean SW_CreateBuffer(int width, int height, uint* stride, uint* bpp, uint* r, uint* g, uint* b) {
    if (width != HL_RENDER_WIDTH || height != HL_RENDER_HEIGHT) {
        Con_Printf(S_ERROR "%s: %dx%d asked, the badge draws %dx%d\n", __func__, width, height, HL_RENDER_WIDTH,
                   HL_RENDER_HEIGHT);
        return false;
    }
    if (pictures[0] == NULL) {
        if (tpk_display_init(width, height) != ESP_OK) {
            return false;
        }
        for (int i = 0; i < 2; i++) {
            pictures[i] = tpk_display_alloc_buffer(width, height);
            if (pictures[i] == NULL) {
                return false;
            }
        }
    }
    *stride = width;
    *bpp    = 2;
    *r      = 31 << 11;
    *g      = 63 << 5;
    *b      = 31;
    return true;
}

void* SW_LockBuffer(void) {
    // The buffer that went to the panel two frames ago: wait until the PPA
    // has read it.
    while (tpk_display_picture_busy(pictures[current])) {
        vTaskDelay(1);
    }
    return pictures[current];
}

void SW_UnlockBuffer(void) {
    tpk_display_present_async(pictures[current]);
    current ^= 1;
    hl_frame_done();
}

ref_window_type_t R_GetWindowHandle(void** handle, ref_window_type_t type) {
    (void)handle;
    (void)type;
    return REF_WINDOW_TYPE_NULL;
}

void VID_Info_f(void) {
    Con_Printf("Tanmatsu: %dx%d RGB565, doubled to 800x480\n", HL_RENDER_WIDTH, HL_RENDER_HEIGHT);
}
