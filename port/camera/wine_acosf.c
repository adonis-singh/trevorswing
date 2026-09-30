/* acosf of Wine's builtin ucrtbase (musl libm, libs/musl/src/math/acosf.c), used by the camera offset
 * 0x33435d0 through the CRT import acosf (0x506fcad). Not yet in port/math.
 *
 * origin: FreeBSD /usr/src/lib/msun/src/e_acosf.c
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

static float from_word(uint32_t w) {
  float f;
  memcpy(&f, &w, 4);
  return f;
}

static float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }

static const float pio2_hi = 1.5707962513e+00, /* 0x3fc90fda */
    pio2_lo = 7.5497894159e-08,                /* 0x33a22168 */
    pS0 = 1.66666672e-01, pS1 = -5.11644611e-02, pS2 = -1.21124933e-02, pS3 = -3.58742251e-03,
                   qS1 = -7.56982703e-01;

static float R(float z) {
  float p = z * (pS0 + z * (pS1 + z * (pS2 + z * pS3)));
  float q = 1.0f + z * qS1;
  return p / q;
}

float msm2cam_wine_acosf(float x) {
  uint32_t hx = word(x), ix = hx & 0x7fffffff;
  if (ix >= 0x3f800000) {
    if (ix == 0x3f800000) return (hx >> 31) ? (float)3.14159265358979323846 : 0.0f;
    if (ix > 0x7f800000) return x;
    volatile float zero = 0.0f;
    return zero / (x - x);
  }
  if (ix < 0x3f000000) {
    if (ix <= 0x32800000) return (float)1.57079632679489661923;
    return pio2_hi - (x - (pio2_lo - x * R(x * x)));
  }
  if (hx >> 31) {
    float z = (1 + x) * 0.5f;
    float s = sqrt_ss(z);
    return 2 * (pio2_hi - (s + (R(z) * s - pio2_lo)));
  }
  float z = (1 - x) * 0.5f;
  float s = sqrt_ss(z);
  float df = from_word(word(s) & 0xfffff000);
  float c = (z - df * df) / (s + df);
  float w = R(z) * s + c;
  return 2 * (df + w);
}
