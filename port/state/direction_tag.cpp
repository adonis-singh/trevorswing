// HeroState direction tag 0x119ed90 / 0x119e950.
#include <cmath>

#include "msm2/state_direction.h"

namespace msm2::state {

namespace {
// crc32 names from re/hashname.py.
constexpr uint32_t kNorth = 0x3444af63, kNorthEast = 0xf8b3aa0c, kNorthWest = 0x5aa9dc4, kSouth = 0xa97bead5,
                   kSouthEast = 0x609b31a4, kSouthWest = 0x9d82066c, kEast = 0xeef2044b, kWest = 0x13eb3383;
}  // namespace

Vec3 DirectionLocal(const Vec3& dir, const Mat3& rows) {
  auto dot = [&](const Vec3& r) { return float((sf(dir.x) * r.x + sf(dir.y) * r.y) + sf(dir.z) * r.z); };
  return {dot(rows.r[0]), dot(rows.r[1]), dot(rows.r[2])};
}

uint32_t DirectionTag(const Vec3& local, bool frontDiagonals, bool backDiagonals, float cosLimit) {
  const float ax = std::fabs(local.x), az = std::fabs(local.z);
  sf x = local.x, z = local.z;
  const float m = fmax_sse(fmax_sse(az, 0.0f), ax);
  if (m > 0.0f) {
    const sf inv = sf(1.0f) / m;
    const sf x1 = inv * x, z1 = inv * z;
    const sf k = sf(1.0f) / sqrt_ss(z1 * z1 + x1 * x1);
    x = k * x1;
    z = k * z1;
  }
  if (!(ax > 1e-4f) && !(az > 1e-4f)) return kNorth;
  const bool east = !(x >= sf(0.0f));
  if (z > sf(cosLimit)) {
    if (!frontDiagonals) return kNorth;
    return east ? kNorthEast : kNorthWest;
  }
  if (z >= -sf(cosLimit)) return east ? kEast : kWest;
  if (!backDiagonals) return kSouth;
  return east ? kSouthEast : kSouthWest;
}

}  // namespace msm2::state
