// Helpers shared by the camera port sources.
#pragma once
#include <cstdint>
#include <cstring>

#include "msm2/math.h"
#include "tse/simd.h"

namespace msm2::camera::detail {

inline float F(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}

inline float floor_ss(float x) { return simd::cvtss_f32(simd::round_ss<simd::kRoundFloor>(simd::setzero_ps(), simd::set_ss(x))); }
using simd::sqrt_ss;

// a - floor(a/(2*pi) + 0.5)*2*pi, the inline wrap used throughout the camera code.
inline float WrapAngle(float a) { return a - floor_ss(a * F(0x3e22f983) + F(0x3f000000)) * F(0x40c90fdb); }

}  // namespace msm2::camera::detail
