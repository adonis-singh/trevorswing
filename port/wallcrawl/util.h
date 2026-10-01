// Helpers shared by the wall crawl sources.
#pragma once
#include <cmath>
#include <cstdint>

#include "msm2/camera.h"
#include "msm2/wallcrawl.h"

namespace msm2::wallcrawl::util {

using camera::MulMat3;

constexpr float F(uint32_t b) { return FloatFromBits(b); }

// (a1*b1 + a2*b2) + a3*b3
inline float D(float a1, float b1, float a2, float b2, float a3, float b3) {
  return float((sf(a1) * b1 + sf(a2) * b2) + sf(a3) * b3);
}
inline Vec3 V(const Vec4& v) { return {v.x, v.y, v.z}; }
inline float Abs(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) & 0x7fffffffu); }
// vmaxss(vmaxss(|z|,|y|),|x|) > 0: the test of the inline Norm.
inline bool Nonzero(const Vec3& v) { return fmax_sse(fmax_sse(Abs(v.z), Abs(v.y)), Abs(v.x)) > 0.0f; }
inline Mat3 Wall(const MoveLocal& d) { return {{V(d.b.wall.r[0]), V(d.b.wall.r[1]), V(d.b.wall.r[2])}}; }
inline bool Eq0(float x) { return !std::islessgreater(x, 0.0f); }

}  // namespace msm2::wallcrawl::util
