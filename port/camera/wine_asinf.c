/* asinf of Wine's builtin ucrtbase (musl libm, libs/musl/src/math/asinf.c), used by the TargetFacing type 8
 * direction 0x9ad8a0 through the CRT import asinf (0x506fcb3). Not yet in port/math.
 *
 * origin: FreeBSD /usr/src/lib/msun/src/e_asinf.c
 * Conversion to float by Ian Lance Taylor, Cygnus Support, ian@cygnus.com.
 * ====================================================
 * Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
 *
 * Developed at SunPro, a Sun Microsystems, Inc. business.
 * Permission to use, copy, modify, and distribute this
 * software is freely granted, provided that this notice
 * is preserved.
 * ====================================================
 */
#include <immintrin.h>
#include <stdint.h>
#include <string.h>

static uint32_t word(float f) {
  uint32_t w;
  memcpy(&w, &f, 4);
  return w;
}

static double sqrt_sd(double x) { return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(), _mm_set_sd(x))); }

static const double pio2 = 1.570796326794896558e+00;

static const float pS0 = 1.6666586697e-01, pS1 = -4.2743422091e-02, pS2 = -8.6563630030e-03,
                   qS1 = -7.0662963390e-01;

static float R(float z) {
  float p = z * (pS0 + z * (pS1 + z * pS2));
  float q = 1.0f + z * qS1;
  return p / q;
}

float msm2cam_wine_asinf(float x) {
  uint32_t hx = word(x), ix = hx & 0x7fffffff;
  if (ix >= 0x3f800000) {
    if (ix == 0x3f800000) return (float)(x * pio2 + 0x1p-120f);
    if (ix > 0x7f800000) return x;
    volatile float zero = 0.0f;
    return zero / (x - x);
  }
  if (ix < 0x3f000000) {
    if (ix < 0x39800000 && ix >= 0x00800000) return x;
    return x + x * R(x * x);
  }
  float z = (1 - __builtin_fabsf(x)) * 0.5f;
  double s = sqrt_sd(z);
  float r = (float)(pio2 - 2 * (s + s * R(z)));
  return (hx >> 31) ? -r : r;
}
