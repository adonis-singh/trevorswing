// Helpers of SyncedAnimManagerGame's ports that are not in the math library.
#pragma once
#include "msm2/math.h"

namespace msm2::syncanim {

// 0x8a2460: the rows of a times b, in its operand order (row 1 sums its x and z terms the other way round).
inline Mat3 MulRows(const Mat3& a, const Mat3& b) {
  const Vec3 &b0 = b.r[0], &b1 = b.r[1], &b2 = b.r[2];
  Mat3 o;
  for (int i = 0; i < 3; ++i) {
    const sf x(a.r[i].x), y(a.r[i].y), z(a.r[i].z);
    const sf ox = i == 1 ? sf(b1.x) * y + sf(b0.x) * x : sf(b0.x) * x + sf(b1.x) * y;
    const sf oz = i == 1 ? sf(b1.z) * y + x * b0.z : sf(b0.z) * x + sf(b1.z) * y;
    o.r[i] = {float(ox + z * b2.x), float((sf(b0.y) * x + sf(b1.y) * y) + sf(b2.y) * z),
              float(oz + (i == 0 ? sf(b2.z) * z : z * b2.z))};
  }
  return o;
}

}  // namespace msm2::syncanim
