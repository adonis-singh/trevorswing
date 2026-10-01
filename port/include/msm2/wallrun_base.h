// MSM2 HeroStateWallRunBaseLocal functions shared by the wall run drivers (WallRunMove, WallRunJumpLocal, ...):
// the base input vf20 0x1414470, the base OnEnter 0x1414180 and the hover 0x1413e00. L is a driver with the base
// fields at the base offsets; C has the engine calls named as in WallRunWorld.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallrun_layout.h"

namespace msm2::wallrun {

// One component j of x r0 + y r1 + z r2 (rows of m) as the original orders it: (X + Y) + Z, or (Y + X) + Z with
// yx; each product has the vector component first, or the matrix entry first for the components in mf (bit 0 x,
// 1 y, 2 z).
struct MulOrder {
  bool yx;
  unsigned mf;
};
constexpr MulOrder kXY{false, 0}, kYX{true, 0}, kXmY{false, 1}, kYXm{true, 1};
inline sf MulComp(const Mat4& m, int j, const Vec3& v, MulOrder o) {
  auto p = [&](int i) {
    const sf a = (&v.x)[i], b = (&m.r[i].x)[j];
    return o.mf >> i & 1 ? b * a : a * b;
  };
  const sf x = p(0), y = p(1), z = p(2);
  return (o.yx ? y + x : x + y) + z;
}
inline Vec3 MulDir(const Mat4& m, const Vec3& v, MulOrder ox, MulOrder oy, MulOrder oz) {
  return {float(MulComp(m, 0, v, ox)), float(MulComp(m, 1, v, oy)), float(MulComp(m, 2, v, oz))};
}

// (x, z) scaled by the larger of |a| and |b| (0 first), then normalized; unchanged when both are 0.
struct XZn {
  sf x, z;
};
inline XZn FlatNormal(sf x, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return {x, z};
  const sf s = sf(1.0f) / m;
  const sf a = s * z, b = s * x;
  const sf r = sf(1.0f) / sqrt_ss(a * a + b * b);
  return {r * b, r * a};
}

// 0x1413e00(actor, &point, &normal, k): r - min(edge, k / tan(angle(up, normal)), 0.75 r), r the hero config's
// +0xb0 (0.5 without), edge the nearest of the probe's slots 1 and 2 along the flattened normal (0 when neither
// is valid; the slope limit 0 when normal.y <= 1e-4). Wall run Idle passes k = 0.65, wall crawl to wall run 0.75.
// C has bool HeroConfigB0(float*) and const WallRunProbe* ProbeComponent().
template <class C>
float Hover(const Vec3& point, const Vec3& normal, float k, C& c) {
  float rv;
  const sf r = c.HeroConfigB0(&rv) ? sf(rv) : sf(0.5f);
  sf lim = 0.0f;
  if (!(sf(0.0001f) >= sf(normal.y))) lim = sf(k) / sf(crt_tanf(AngleBetween({0.0f, 1.0f, 0.0f}, normal)));
  const WallRunProbe* W = c.ProbeComponent();
  const XZn n = FlatNormal(normal.x, normal.z);
  const sf ax = -n.x, az = -n.z;
  sf s = 0.0f;
  if (W) {
    const sf big = __builtin_bit_cast(float, 0x7149f2cau);
    sf m = big;
    if (W->f11fd) {
      const Vec3& p = W->slot[1];
      m = fmin_sse((sf(p.z) - sf(point.z)) * az + (sf(p.x) - sf(point.x)) * ax, big);
    }
    if (W->f11fe) {
      const Vec3& p = W->slot[2];
      m = fmin_sse((sf(p.z) - sf(point.z)) * az + (sf(p.x) - sf(point.x)) * ax, m);
    }
    if (m < big || m > big) s = fmax_sse(m, sf(0.0f));
  }
  return float(r - fmin_sse(fmin_sse(s, lim), r * sf(0.75f)));
}

// 0x1414470.
template <class L, class C>
void BaseInput(L& d, C& c) {
  (void)c.TimeInState();
  d.base_held = c.CacheActionHeld(0x74465ea1);
  float mag = d.base_stick_mag;
  Vec3 v = c.StickWorld(&mag, nullptr);
  d.base_stick_mag = mag;
  d.base_stick_dir = v;
}

// 0x1414180(this, q) with q's +0x21, wall reference +0x24, point +0x2c and normal +0x38; vf19 is the driver's
// virtual vf19 (+0x98).
template <class L, class C, class F>
void BaseOnEnter(L& d, uint8_t f21, uint64_t wall_ref, const Vec3& point, const Vec3& normal, C& c, F&& vf19) {
  // 0x3678b70 StateDriverBase::OnEnter -> 0x3673ab0 State::OnEnter.
  d.state_flags |= 4;
  d.state_e9 = f21;
  d.driver_f100 = f21;
  BaseInput(d, c);
  c.AbilityLock();
  c.CameraEnterFlags();
  d.wall_handle = c.ResolveHandle(wall_ref);
  vf19();
  c.ProbeSetWall(point, normal, {0.0f, 0.0f, 0.0f});
  c.Cache2d8Enter();
}

}  // namespace msm2::wallrun
