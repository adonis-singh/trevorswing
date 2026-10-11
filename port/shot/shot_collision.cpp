// BasicShotMotion::IssueCollision 0x361a0a0 (msm2/shot_motion.h), from the disassembly: every float operation in the
// asm's operand order (sf), unordered compares as the instructions give them.
#include "msm2/shot_motion.h"

namespace msm2::shot {

namespace {
constexpr float kEps = FloatFromBits(0x38d1b717);  // 0x52f7dd4: 1e-4

// vmaxss chain, vmulss / vaddss, vsqrtss and the `0 < m` blend of the inline robust length at 0x361a376..0x361a3de.
// m is vmaxss(x, vmaxss(z, y)) with the first-listed operand first in each; the sum is (x^2 + y^2) + z^2.
sf RobustLenA(sf x, sf y, sf z) {
  const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
  const sf s = sf(1.0f) / m;
  const sf zs = z * s, ys = y * s, xs = x * s;
  const sf r = sqrt_ss((xs * xs + ys * ys) + zs * zs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}
// The second use (0x361a433..0x361a47c): m is vmaxss(vmaxss(|z|, |y|), |x|); the scaled terms are s * v.
sf RobustLenB(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  const sf s = sf(1.0f) / m;
  const sf zs = s * z, ys = s * y, xs = s * x;
  const sf r = sqrt_ss((xs * xs + ys * ys) + zs * zs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}
}  // namespace

void IssueCollision(CollisionMotion& m, float dt, CollisionEnv& env) {
  if (!(m.flags & 1)) {
    // `ja` after vcomiss on |component| against 1e-4: an unordered pair does not branch.
    const bool moving = sf(fabs_bits(m.velocity.x)) > sf(kEps) || sf(fabs_bits(m.velocity.y)) > sf(kEps) ||
                        sf(fabs_bits(m.velocity.z)) > sf(kEps);
    if (!moving) {
      const Vec3 t = env.Travel();
      const sf q = (sf(t.x) * sf(t.x) + sf(t.y) * sf(t.y)) + sf(t.z) * sf(t.z);
      if (!(sf(fabs_bits(q)) > sf(kEps))) {
        m.hitMain = m.hitSweepImpact = m.extraMain = m.extraImpact = 0xffff;
        return;
      }
    }
  }
  const ShotLook& shot = env.Shot();
  env.RequestInit();
  env.RequestFilter(env.ShotOwner());
  Vec3 from = shot.position;
  Vec3 end = env.PredictEnd(from, dt);
  m.end = end;
  env.Vf56(&from, &end);
  // vcomiss radius, 1e-4; jae: the sweep when radius >= 1e-4, the ray when it is smaller or unordered.
  m.hitMain = sf(m.radius) >= sf(kEps) ? env.IssueSweep(from, end, m.radius) : env.IssueRay(from, end);
  if (!(sf(m.radius) >= sf(m.radiusImpact))) {
    env.Vf57(&from);
    env.Vf57(&end);
    env.RequestCommit();
    m.hitSweepImpact = env.IssueSweep(from, end, m.radiusImpact);
    env.ExclusionRelease();
  }
  if (m.useExtra) {
    const ShotLook& s2 = env.Shot();
    const sf len = RobustLenA(s2.aim.x, s2.aim.y, s2.aim.z);
    if (len > sf(kEps)) {
      const Vec3 ahead = {float(sf(s2.aim.x) + from.x), float(sf(s2.aim.y) + from.y), float(sf(s2.aim.z) + from.z)};
      const sf dz = sf(from.z) - sf(end.z), dy = sf(from.y) - sf(end.y), dx = sf(from.x) - sf(end.x);
      const sf scaled = RobustLenB(dx, dy, dz) * sf(m.extraScale);
      (void)env.Shot();
      const Vec3 q = env.ExtraOffset(float(scaled));
      const Vec3 to = {float(sf(q.x) + end.x), float(sf(q.y) + end.y), float(sf(q.z) + end.z)};
      m.extraMain = sf(m.radius) >= sf(kEps) ? env.IssueSweep(ahead, to, m.radius) : env.IssueRay(ahead, to);
      if (!(sf(m.radius) >= sf(m.radiusImpact))) {
        env.RequestCommit();
        m.extraImpact = env.IssueSweep(ahead, to, m.radiusImpact);
      }
    }
  }
  m.flags2 |= 1;
  env.RequestRelease();
}

}  // namespace msm2::shot
