// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Force-included (-include) in the game code (hlsdk-portable) only: its
// maths calls take float and store float, but name the double functions.
// The P4 has no double precision hardware, so each sin, cos or sqrt in
// double is a run of soft float calls in ROM. A c2a1 play profile (build
// 26) still had about 5% in double sin and cos, much of it in the client's
// studio model bones (AngleQuaternion, QuaternionSlerp, AngleMatrix) and
// AngleVectors, and double sqrt in every Vector::Length.
//
// sqrt, floor, ceil, fabs and fmod give the same float in float as in
// double; sin, cos and the others differ by at most a unit in the last
// place. The engine keeps its double maths (patch 0025 changes only the
// shared maths there).

#ifndef HL_FLOAT_MATH_H
#define HL_FLOAT_MATH_H

// The headers first: C++'s <cmath> declares float overloads named sin(),
// which the macros below must not reach.
#include <math.h>
#ifdef __cplusplus
#include <cmath>
#include <cstdlib>
#endif

#define sin(x)      sinf(x)
#define cos(x)      cosf(x)
#define tan(x)      tanf(x)
#define asin(x)     asinf(x)
#define acos(x)     acosf(x)
#define atan(x)     atanf(x)
#define atan2(y, x) atan2f(y, x)
#define sqrt(x)     sqrtf(x)
#define floor(x)    floorf(x)
#define ceil(x)     ceilf(x)
#define fabs(x)     fabsf(x)
#define fmod(x, y)  fmodf(x, y)

#endif
