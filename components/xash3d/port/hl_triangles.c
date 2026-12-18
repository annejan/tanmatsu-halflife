// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The renderer's triangle code (ref/soft/r_polyse.c) a second time, with
// variables of its own, so that core 1 can draw a triangle while the engine's
// core prepares the next ones or draws a see-through one. The same source, so
// the same pixels.
#include "hl_triangles.h"

#define aliastriangleparms                 hl2_aliastriangleparms
#define r_affinetridesc                    hl2_affinetridesc
#define d_pdrawspans                       hl2_pdrawspans
#define R_DrawTriangle                     hl2_DrawTriangle
#define R_PolysetFillSpans8                hl2_PolysetFillSpans8
#define R_PolysetDrawSpans8_33             hl2_PolysetDrawSpans8_33
#define R_PolysetDrawSpansBlended          hl2_PolysetDrawSpansBlended
#define R_PolysetDrawSpansAdditive         hl2_PolysetDrawSpansAdditive
#define R_PolysetDrawSpansTextureAdditive  hl2_PolysetDrawSpansTextureAdditive
#define R_PolysetDrawSpansGlow             hl2_PolysetDrawSpansGlow
#define R_PolysetDrawSpansTextureBlended   hl2_PolysetDrawSpansTextureBlended
#define R_TriangleHook()                   false
#define gEngfuncs                          hl2_engfuncs

static affinetridesc_t hl2_affinetridesc;

// FloorDivMod reports an overflow: not from core 1.
static void no_print(const char* format, ...) { (void)format; }
static const struct {
    void (*Con_Printf)(const char* format, ...);
} hl2_engfuncs = {no_print};

#include "r_polyse.c"

void hl_triangle_draw(const hl_triangle_t* t) {
    // Upstream has MAXHEIGHT rows (38 KB) on the stack; R_SceneSplitHook
    // checks the height.
    static spanpackage_t spans[HL_TRIANGLE_ROWS + 1];

    memcpy(r_p0, t->vertex[0], sizeof(r_p0));
    memcpy(r_p1, t->vertex[1], sizeof(r_p1));
    memcpy(r_p2, t->vertex[2], sizeof(r_p2));
    r_affinetridesc.pskin      = t->skin;
    r_affinetridesc.pal        = t->palette;
    r_affinetridesc.skinwidth  = t->width;
    r_affinetridesc.skinheight = t->height;

    d_xdenom     = (r_p0[0] - r_p2[0]) * (r_p0[1] - r_p1[1]) - (r_p0[0] - r_p1[0]) * (r_p0[1] - r_p2[1]);
    a_spans      = spans;
    d_pdrawspans = R_PolysetFillSpans8;
    R_PolysetSetEdgeTable();
    R_RasterizeAliasPolySmooth();
}
