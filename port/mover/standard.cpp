// MoverStandard frame functions (docs/re/mover.md).
#include "msm2/mover.h"

namespace msm2::mover {

int MovementMode(MoverStandard& m, MoverWorld& w) {
  if (m.flags & 0x1000000) return 2;
  if (m.flags & 4) return 0;
  const GroundRecord& g = m.ground;
  if (!g.sweepValid) return m.mode;
  if (!g.found) return 2;
  const Vec3& ru = m.refUp;
  const sf h = ((sf(m.target.x) - g.point.x) * ru.x + (sf(m.target.y) - g.point.y) * ru.y) +
               (sf(m.target.z) - g.point.z) * ru.z;
  const sf zero(0.0f), one(1.0f);
  const sf inv = sf(m.moveTime) > zero ? one / m.moveTime : zero;
  const Vec3& e = m.publishedUp;
  const sf vx = sf(m.move.x) * inv, vy = sf(m.move.y) * inv, vz = inv * m.move.z;
  const sf q = (sf(e.x) * e.x + sf(e.y) * e.y) + sf(e.z) * e.z;
  const sf num = (vx * e.x + sf(e.y) * vy) + sf(e.z) * vz;
  const sf s = sf(FloatFromBits(0x26901d7d)) < fabs_bits(q) ? num / q : zero;  // 1e-15
  const sf px = sf(e.x) * s, py = sf(e.y) * s, pz = sf(e.z) * s;
  const Vec3& up = m.up;
  sf vu = zero;
  if ((py * up.y + sf(up.x) * px) + pz * up.z > zero) {
    const sf mm = fmax_sse(fabs_bits(px), fmax_sse(fabs_bits(pz), fabs_bits(py)));
    const sf k = one / mm;
    const sf a = k * px, b = k * py, c = k * pz;
    const sf len = sqrt_ss((a * a + b * b) + c * c) * mm;
    vu = zero < mm ? len : zero;
  }
  const bool vertical = (m.flags2 >> 13) & 1;
  // The steepness test below uses the cosine from before this update.
  const float cosLimit = m.slopeCos;
  if (m.maxSlope < m.slopeCached || m.maxSlope > m.slopeCached) {
    m.slopeCached = m.maxSlope;
    m.slopeCos = crt_cosf(m.maxSlope);
  }
  const Vec3& n = m.surfaceNormal;
  const sf su = ((sf(n.y) * up.y + sf(up.x) * n.x) + sf(n.z) * up.z) * m.vyLimit;
  const sf rise = su + vu;
  const sf kRise(FloatFromBits(0x3ba3d70a));  // 0.005
  if (zero > sf(m.contactTime) || (vertical && rise >= kRise)) {
    if (h > sf(FloatFromBits(0x38d1b717)) && h > sf(m.leaveHeight)) return 2;  // 1e-4
    if (vertical && rise > kRise) return 2;
  } else {
    const Vec3& d = m.targetDelta;
    const sf drop = (sf(d.y) * ru.y + sf(ru.x) * d.x) + sf(d.z) * ru.z;
    const sf h2 = drop < sf(FloatFromBits(0xbd4ccccd)) ? h - drop : h;  // -0.05
    if (h2 > sf(m.stepA) || !(h2 >= sf(m.stepB))) return 2;
  }
  const uint16_t mask = w.GroundMask(m.filter);
  const Vec3 gn = Norm(g.normal);
  const sf slope = (sf(gn.y) * ru.y + sf(gn.x) * ru.x) + sf(gn.z) * ru.z;
  const bool skip = m.skipMaterial == int32_t(g.material) && m.skipMaterial != -1;
  return (mask & g.flags) && !(m.flags2 & 0x400000) && slope >= sf(cosLimit) && !skip ? 0 : 1;
}

}  // namespace msm2::mover
