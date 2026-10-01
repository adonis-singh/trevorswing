// HeroStateWallRunBaseLocal vf23 0x1414990 (lane jump) and vf24 0x1414cb0 (lane jump dodge).
#include "msm2/wallrun_lane.h"

namespace msm2::wallrun {

namespace {

constexpr sf k0 = 0.0f, k1 = 1.0f;

// blendvps(-1, 1, 0 <= v): NaN gives -1.
sf Sign(sf v) { return k0 <= v ? k1 : sf(-1.0f); }

}  // namespace

bool LaneJump(uint32_t f7c0, const Vec3& stick, const Vec3& point, const Vec3& normal, WallRunLaneCalls& c) {
  if (f7c0 >> 10 & 1 || f7c0 >> 14 & 1) return false;
  const Vec3 p = c.ActorPosition();
  if (!c.FindVolume(p)) return false;
  c.Tm113df60();
  float half_width;
  const Mat4& m = c.VolumeBox(&half_width);
  const Vec4 &r0 = m.r[0], &t = m.r[3];
  const sf dot = (sf(r0.y) * sf(stick.y) + sf(r0.x) * sf(stick.x)) + sf(r0.z) * sf(stick.z);
  const sf lx = ((sf(p.x) - sf(t.x)) * sf(r0.x) + (sf(p.y) - sf(t.y)) * sf(r0.y)) + (sf(p.z) - sf(t.z)) * sf(r0.z);
  bool edge = false;
  if (Sign(dot) == Sign(lx))
    edge = fabs_bits(dot) * sf(0.75f) + sf(0.5f) > fabs_bits(sf(half_width) - fabs_bits(lx));
  if (!c.Pressed(0x5f911068) && !edge) return false;
  if (!(fabs_bits(dot) >= sf(0.5f)) && !edge) return false;
  if (!c.LaneComponent(c.VolumeLane(dot > k0))) return false;
  Vec3 a, b;
  c.LaneEnds(p, &a, &b);
  return c.RequestLaneJump(point, normal, a, b);
}

bool LaneJumpDodge(uint32_t f7c0, const Vec3& point, const Vec3& normal, WallRunLaneCalls& c) {
  if (f7c0 >> 5 & 1) return false;
  const Mat4 m = c.ActorMatrix();
  if (c.HasButtons()) {
    const bool jump = c.Pressed(0xd69724b0);
    const bool other = c.Pressed(0x5f911068);
    if (!jump && !other) return false;
    if (!c.DodgeAllowed()) return false;
  }
  if (!c.FindVolume({m.r[3].x, m.r[3].y, m.r[3].z})) return false;
  WallRunDodgeRequest q{point, normal, {}, 0, 0, 0.0f};
  float t = 0.0f;
  if (!c.VolumeDodge(&q.a, &q.b, &t)) return false;
  c.Volume29ba730();
  const Vec3 v = c.TmVelocity();
  const sf mx = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))), fabs_bits(sf(v.x)));
  const sf inv = k1 / mx;
  const sf x = inv * sf(v.x), y = inv * sf(v.y), z = inv * sf(v.z);
  const sf len = sqrt_ss((y * y + x * x) + z * z) * mx;
  q.speed = float(k0 < mx ? len : k0);
  const sf ts = t;
  q.target = {float(ts * sf(m.r[1].x) + sf(m.r[3].x)), float(ts * sf(m.r[1].y) + sf(m.r[3].y)),
              float(ts * sf(m.r[1].z) + sf(m.r[3].z))};
  return c.RequestDodge(q);
}

}  // namespace msm2::wallrun
