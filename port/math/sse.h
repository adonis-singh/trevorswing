// Private helpers for port/math: exact SSE instruction semantics.
#pragma once
#include <immintrin.h>

#include <cstdint>

#include "msm2/math.h"

namespace msm2::detail {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline double D(uint64_t bits) { return __builtin_bit_cast(double, bits); }

// Float versions (used by other ports; plain float arithmetic around them is not NaN-exact).
inline float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
inline double sqrt_sd(double x) { return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(), _mm_set_sd(x))); }
inline float floor_ss(float x) { return _mm_cvtss_f32(_mm_round_ss(_mm_setzero_ps(), _mm_set_ss(x), _MM_FROUND_FLOOR)); }
inline double floor_sd(double x) {
  return _mm_cvtsd_f64(_mm_round_sd(_mm_setzero_pd(), _mm_set_sd(x), _MM_FROUND_FLOOR));
}
inline double dabs_bits(double x) {
  return __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, x) & 0x7fffffffffffffffull);
}
inline float fneg_bits(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }
inline double dneg_bits(double x) {
  return __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, x) ^ 0x8000000000000000ull);
}
using msm2::sqrt_ss;
using msm2::sqrt_sd;

// vroundss/vroundsd mode 1 (floor).
inline sf floor_ss(sf x) {
  float r;
  __asm__("vroundss $1, %1, %1, %0" : "=x"(r) : "x"(x.v));
  return r;
}
inline sd floor_sd(sd x) {
  double r;
  __asm__("vroundsd $1, %1, %1, %0" : "=x"(r) : "x"(x.v));
  return r;
}

inline sd dabs_bits(sd x) {
  return __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, x.v) & 0x7fffffffffffffffull);
}
inline sf fneg_bits(sf x) { return -x; }
inline sd dneg_bits(sd x) { return -x; }

// Build a Vec3 / Quat from strict components.
inline Vec3 V3(sf x, sf y, sf z) { return {x.v, y.v, z.v}; }
inline Quat Q4(sf x, sf y, sf z, sf w) { return {x.v, y.v, z.v, w.v}; }

// Strict views of the value types.
struct V3s {
  sf x, y, z;
};
struct V4s {
  sf x, y, z, w;
};
inline V3s S(const Vec3& v) { return {v.x, v.y, v.z}; }
inline V4s S(const Quat& q) { return {q.x, q.y, q.z, q.w}; }
inline V4s S(const Vec4& q) { return {q.x, q.y, q.z, q.w}; }
inline Vec3 V3(const V3s& v) { return {v.x.v, v.y.v, v.z.v}; }
inline Quat Q4(const V4s& q) { return {q.x.v, q.y.v, q.z.v, q.w.v}; }
inline Vec4 W4(sf x, sf y, sf z, sf w) { return {x.v, y.v, z.v, w.v}; }

}  // namespace msm2::detail
