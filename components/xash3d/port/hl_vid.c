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

#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hl_port.h"
#include "tpk_display.h"

static uint16_t* pictures[2];
static int       current;

void Platform_Minimize_f(void) {}

void GL_SwapBuffers(void) {}

#if !CONFIG_LOG_DEFAULT_LEVEL_NONE
// hl_mark <name> (debug builds): the frames and the time since the last mark,
// to compare two settings in turns within one unattended run (tools/badgerun).
static void mark_f(void) {
    static unsigned last_frames;
    static int64_t  last_us;
    const int64_t   now    = esp_timer_get_time();
    const unsigned  frames = host.framecount - last_frames;
    ESP_LOGI("halflife", "MARK %s: %u frames, %u ms", Cmd_Argc() > 1 ? Cmd_Argv(1) : "", frames,
             (unsigned)((now - last_us) / 1000));
    last_frames = host.framecount;
    last_us     = now;
}
#endif

qboolean R_Init_Video(ref_graphic_apis_t type) {
    if (type != REF_SOFTWARE) {
        return false;
    }
    if (!VID_SetMode()) {
        return false;
    }
    host.renderinfo_changed = false;
#if !CONFIG_LOG_DEFAULT_LEVEL_NONE
    static bool added;
    if (!added) {
        Cmd_AddCommand("hl_mark", mark_f, "tanmatsu: log the frames and the time since the last mark");
        added = true;
    }
#endif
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

// The picture converted on core 1 (patch 0026): the renderer's own pixels
// (RGB332 in the high byte, the low bits interleaved in the low byte) become
// RGB565 through two 256-entry tables, 96000 lookups a frame, 8% of play in
// c2a1 on core 0 (build 27 profile). blit_task converts the engine's own
// buffer into a panel picture and presents it, while the engine runs the
// game for its next frame; R_BeginFrameHook (patch 0033) waits until the
// conversion has read the buffer before the next frame draws into it.
// Builds 28 to 40 copied the picture first, 192 KB a frame and 3.7% of the
// engine's core (build 29 profile).
#define BLIT_TASK_PRIORITY 4
#define BLIT_TASK_STACK    3072
static TaskHandle_t      blit_task;
static SemaphoreHandle_t blit_work, blit_free, blit_read;
static const uint16_t*   blit_src;  // vid.buffer, read by blit_task
static bool              blit_pending;
void                     R_BeginFrameHook(void);
static uint16_t          blit_major[256], blit_minor[256];  // internal RAM

static void blit_task_entry(void* arg) {
    (void)arg;
    for (;;) {
        xSemaphoreTake(blit_work, portMAX_DELAY);
        uint16_t* dst = pictures[current];
        // The picture that went to the panel two frames ago: wait until the
        // PPA has read it.
        while (tpk_display_picture_busy(dst)) {
            vTaskDelay(1);
        }
        const uint16_t* src = blit_src;
        for (int i = 0; i < HL_RENDER_WIDTH * HL_RENDER_HEIGHT; i++) {
            const uint16_t p = src[i];
            dst[i]           = blit_major[p >> 8] | blit_minor[p & 0xFF];
        }
        xSemaphoreGive(blit_read);  // the engine may draw again
        tpk_display_present_async(dst);
        current ^= 1;
        xSemaphoreGive(blit_free);
    }
}

// Before the restart to the launcher (main.c, hl_leave): let the blit task
// finish its picture, then keep it from starting another. esp_restart()
// does not reset the PPA; a restart while it writes the panel can leave the
// badge hung (build 35: both cores stuck in esp_restart's power code).
void hl_vid_stop(uint32_t timeout_ms) {
    if (blit_task == NULL) {
        return;
    }
    if (xSemaphoreTake(blit_free, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        ESP_LOGW("halflife", "The picture task did not finish in %u ms", (unsigned)timeout_ms);
    }
    vTaskSuspend(blit_task);
}

qboolean R_BlitScreenHook(const uint16_t* src, const uint16_t* major, const uint16_t* minor, int width, int height) {
    if (pictures[0] == NULL || width != HL_RENDER_WIDTH || height != HL_RENDER_HEIGHT) {
        return false;
    }
    if (blit_task == NULL) {
        blit_work = xSemaphoreCreateBinary();
        blit_free = xSemaphoreCreateBinary();
        blit_read = xSemaphoreCreateBinary();
        if (blit_work == NULL || blit_free == NULL || blit_read == NULL ||
            xTaskCreatePinnedToCore(blit_task_entry, "hl-blit", BLIT_TASK_STACK, NULL, BLIT_TASK_PRIORITY,
                                    &blit_task, 1) != pdPASS) {
            Con_Printf(S_WARN "%s: no memory, the picture is converted on the engine's core\n", __func__);
            if (blit_work != NULL) {
                vSemaphoreDelete(blit_work);
            }
            if (blit_free != NULL) {
                vSemaphoreDelete(blit_free);
            }
            if (blit_read != NULL) {
                vSemaphoreDelete(blit_read);
            }
            blit_work = blit_free = blit_read = NULL;
            blit_task                         = NULL;
            return false;
        }
        xSemaphoreGive(blit_free);
    }
    R_BeginFrameHook();                        // a blit without a frame in between
    xSemaphoreTake(blit_free, portMAX_DELAY);  // the last picture is presented
    memcpy(blit_major, major, sizeof(blit_major));
    memcpy(blit_minor, minor, sizeof(blit_minor));
    blit_src     = src;
    blit_pending = true;
    xSemaphoreGive(blit_work);
    hl_frame_done();
    return true;
}

// The start of the engine's next frame (patch 0033): wait until blit_task
// has read vid.buffer. The game's own work since the blit (server, client,
// sound) usually covers the conversion.
void R_BeginFrameHook(void) {
    if (blit_pending) {
        xSemaphoreTake(blit_read, portMAX_DELAY);
        blit_pending = false;
    }
}

ref_window_type_t R_GetWindowHandle(void** handle, ref_window_type_t type) {
    (void)handle;
    (void)type;
    return REF_WINDOW_TYPE_NULL;
}

void VID_Info_f(void) {
    Con_Printf("Tanmatsu: %dx%d RGB565, doubled to 800x480\n", HL_RENDER_WIDTH, HL_RENDER_HEIGHT);
}
