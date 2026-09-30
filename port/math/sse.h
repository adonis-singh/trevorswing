// Private helpers for port/math: exact SSE instruction semantics.
#pragma once
#include <immintrin.h>

#include <cstdint>

namespace msm2::detail {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline double D(uint64_t bits) { return __builtin_bit_cast(double, bits); }

// vsqrtss / vsqrtsd (no errno path).
inline float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
inline double sqrt_sd(double x) { return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(), _mm_set_sd(x))); }

// vroundss/vroundsd mode 1 (floor).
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

}  // namespace msm2::detail
