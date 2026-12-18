// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// One opaque triangle of a model, to be drawn later (hl_triangles.c).
#pragma once

#include "r_local.h"

#define HL_TRIANGLE_ROWS 256  // the highest picture

typedef struct {
    int             vertex[3][6];  // u, v, s, t, light, 1/z
    affinetridesc_t skin;
} hl_triangle_t;

// The triangle in aliastriangleparms with the bound skin.
static inline void hl_triangle_take(hl_triangle_t* t) {
    const finalvert_t* const v[3] = {aliastriangleparms.a, aliastriangleparms.b, aliastriangleparms.c};
    for (int i = 0; i < 3; i++) {
        t->vertex[i][0] = v[i]->u;
        t->vertex[i][1] = v[i]->v;
        t->vertex[i][2] = v[i]->s;
        t->vertex[i][3] = v[i]->t;
        t->vertex[i][4] = v[i]->l;
        t->vertex[i][5] = v[i]->zi;
    }
    t->skin = r_affinetridesc;
}

// One call at a time, on any core.
void hl_triangle_draw(const hl_triangle_t* t);
