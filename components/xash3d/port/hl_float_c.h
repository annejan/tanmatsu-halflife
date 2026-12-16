// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Force-included (-include) in the C code of the engine and the renderer.
// It stores floats but names the double functions: sqrt( x ) of a float is a
// run of soft float calls on the P4, which has no double precision hardware.
//
// Only a call with a float argument changes. A double argument (the engine's
// clocks) and an integer one keep the double function. sqrt, floor, ceil and
// fabs of a float, stored in a float, are the same in float; sin, cos and the
// others differ by at most a unit in the last place or so.

#ifndef HL_FLOAT_C_H
#define HL_FLOAT_C_H

#if !defined(__cplusplus) && !defined(__ASSEMBLER__)
#include <math.h>

#define HL_FLOAT_FN(fn, x) _Generic((x), float: fn##f, default: fn)(x)

#undef sqrt
#undef floor
#undef ceil
#undef fabs
#undef sin
#undef cos
#undef tan
#undef asin
#undef acos
#undef atan
#undef atan2
#undef fmod

#define sqrt(x)  HL_FLOAT_FN(sqrt, x)
#define floor(x) HL_FLOAT_FN(floor, x)
#define ceil(x)  HL_FLOAT_FN(ceil, x)
#define fabs(x)  HL_FLOAT_FN(fabs, x)
#define sin(x)   HL_FLOAT_FN(sin, x)
#define cos(x)   HL_FLOAT_FN(cos, x)
#define tan(x)   HL_FLOAT_FN(tan, x)
#define asin(x)  HL_FLOAT_FN(asin, x)
#define acos(x)  HL_FLOAT_FN(acos, x)
#define atan(x)  HL_FLOAT_FN(atan, x)
// the sum is a float only when neither argument is a double
#define atan2(y, x) _Generic((y) + (x), float: atan2f, default: atan2)(y, x)
#define fmod(x, y)  _Generic((x) + (y), float: fmodf, default: fmod)(x, y)
#endif

#endif
