// HeroTransitionManager 0x1129240 TransitionWallRunJump.
#include <cstring>

#include "msm2/wallrun_wrjump.h"

namespace msm2::wallrun {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }

}  // namespace

bool TransitionWallRunJump(const WallRunJumpTm& tm, const Vec3& normal, const Vec3& vel_dir, float speed,
                           WallRunJumpCalls& c) {
  if (tm.f7c3 & 1) return false;
  const float window = fmin_sse(fmax_sse(c.JumpWindow(), F(0x3e800000)), F(0x3f000000));
  const bool pressed = c.Pressed(window);
  const wallprobe::ContourResult& rec = c.LedgeContour();
  if (!rec.ok) return false;
  if (tm.f7ff & 4) return false;

  const sf vy = vel_dir.y, zero = 0.0f, one = F(0x3f800000);
  bool ok = false;
  if (vy >= F(0x3ecccccd) && (vy >= F(0x3f400000) || !(F(0x3d4ccccd) > tm.f7d4))) {
    const sf t = fmin_sse(fmax_sse((vy - F(0x3ecccccd)) * F(0x400e38e3), zero), one);
    const sf d = (sf(tm.f76c.y) * normal.y + sf(tm.f76c.x) * normal.x) + sf(tm.f76c.z) * normal.z;
    ok = -d >= (one - t) * F(0x3f333333);
  }

  const sf h = fmax_sse(sf(rec.pos.y) - tm.pos.y, zero);
  const bool press = pressed || tm.fb1e;
  const sf v = vy * speed;
  const sf lim = fmin_sse(fmax_sse(v * F(0x3fc00000), sf(F(0x41000000))), sf(F(0x41a00000)));
  if (h >= lim) {
    if (!press || !ok || !rec.ok2) return false;
    const sf a = fmax_sse(v + one, sf(F(0x41a00000)));
    const sf q = sf(Ramp(float(v), F(0x41200000), F(0x41a00000))) * F(0x40400000) + F(0x40c00000);
    const sf k = sf(F(0x40000000)) / ((h - q) / a);
    const sf k2 = k + k;
    WallRunJumpRequest r;
    r.point = tm.pos;
    r.normal = normal;
    r.handle = c.WallEntityKey();
    r.vel = {float(k2 * normal.x), float(k2 * normal.y + a), float(k2 * normal.z)};
    r.anim = 0x3292ba7a;
    r.f58 = float(k * k2);
    return c.RequestJump(r);
  }
  if (!ok) return false;
  c.StampA44();
  if (!press) return false;
  return c.TopCrest(rec, float(v));
}

}  // namespace msm2::wallrun
