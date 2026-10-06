// HeroState direction tag 0x119ed90 / 0x119e950 / 0x119ef80.
#include <cmath>

#include "msm2/state_direction.h"

namespace msm2::state {

namespace {
// crc32 names from re/hashname.py.
constexpr uint32_t kNorth = 0x3444af63, kNorthEast = 0xf8b3aa0c, kNorthWest = 0x5aa9dc4, kSouth = 0xa97bead5,
                   kSouthEast = 0x609b31a4, kSouthWest = 0x9d82066c, kEast = 0xeef2044b, kWest = 0x13eb3383;

Vec3 Neg(const Vec3& v) { return {-v.x, -v.y, -v.z}; }

// 0x12fb230
Vec3 Snap(const Vec3& basisDir, const Vec3& v) {
  const sf limit = Cos(FloatFromBits(0x3f490fdbu));
  const Mat3 b = BasisFromDir(basisDir, {0.0f, 1.0f, 0.0f});
  auto dot = [&](const Vec3& r) { return (sf(r.x) * v.x + sf(r.y) * v.y) + sf(r.z) * v.z; };
  const sf d2 = dot(b.r[2]);
  if (d2 > limit) return b.r[2];
  if (!(d2 >= -limit)) return Neg(b.r[2]);
  return dot(b.r[0]) >= sf(0.0f) ? b.r[0] : Neg(b.r[0]);
}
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

uint32_t DirectionTagNorthSouth(const Vec3& dir, const Mat3& rows, float cosLimit) {
  auto dot = [&](const Vec3& r) { return (sf(r.x) * dir.x + sf(r.y) * dir.y) + sf(r.z) * dir.z; };
  const sf x = dot(rows.r[0]);
  sf z = dot(rows.r[2]);
  if (!(fabs_bits(x) > sf(1e-4f)) && !(fabs_bits(z) > sf(1e-4f))) return kNorth;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (m > sf(0.0f)) {
    const sf k = sf(1.0f) / m;
    const sf z1 = z * k, x1 = x * k;
    z = z1 / sqrt_ss(z1 * z1 + x1 * x1);
  }
  return z >= sf(cosLimit) ? kNorth : kSouth;
}

DodgeFacing FaceTarget(const Vec3& forward, const Vec3& position, const Vec3& requestDir, uint32_t kind,
                       const Vec3* targetPos) {
  switch (kind) {
    case 3:
    case 0xa:
      return {Neg(requestDir), forward, Neg(requestDir)};
    case 2:
    case 5:
    case 6:
    case 0xb: {
      const sf x = targetPos ? sf(targetPos->x) - position.x : sf(forward.x);
      const sf z = targetPos ? sf(targetPos->z) - position.z : sf(forward.z);
      Vec3 toward = forward;
      if (fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x)) > sf(0.0f)) {
        const XZ n = NormXZ_MaxZ0X(x, z);
        toward = {float(n.x), 0.0f, float(n.z)};
      }
      const Vec3 s = Snap(requestDir, toward);
      return {s, s, requestDir};
    }
    default:
      return {forward, Snap(requestDir, forward), requestDir};
  }
}

}  // namespace msm2::state
