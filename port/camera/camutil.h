// Helpers shared by the camera port sources.
#pragma once
#include <immintrin.h>

#include <cstdint>
#include <cstring>

#include "msm2/math.h"

namespace msm2::camera::detail {

inline float F(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}

inline float floor_ss(float x) { return _mm_cvtss_f32(_mm_round_ss(_mm_setzero_ps(), _mm_set_ss(x), 1)); }
inline float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }

// a - floor(a/(2*pi) + 0.5)*2*pi, the inline wrap used throughout the camera code.
inline float WrapAngle(float a) { return a - floor_ss(a * F(0x3e22f983) + F(0x3f000000)) * F(0x40c90fdb); }

}  // namespace msm2::camera::detail
