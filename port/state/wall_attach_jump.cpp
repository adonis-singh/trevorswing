// HeroTransitionManager vf90 0x1112330 (the wall crawl's jump) and the motion part of 0xf3ba60.
#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/state_wall_attach_jump.h"

namespace msm2::state {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }
constexpr sf k0 = 0.0f, k1 = 1.0f;

}  // namespace

void JumpSwingData(SwingJumpData& d, uint32_t type, uint32_t anim, const JumpMotionConfig& c, float height,
                   float heroGravity) {
  d.anim = anim;
  const sf h = height, top = c.jumpHeight, rise = c.timeToPeak, fall = c.timeToFall;
  sf extra = k0;
  if (top > k0) extra = ((h / top) * F(0x3f28f5c3)) * rise;
  const sf inv = k1 / (extra + rise);
  const sf a = top + h;
  const sf vy = (a + a) * inv;
  d.f14 = float(vy);
  d.gravity = float(vy * inv);
  const sf inv2 = k1 / rise;
  const sf g = ((top + top) * inv2) * inv2;
  d.jumpGravity = float(fmax_sse(g, sf(heroGravity)));
  if (fall > k0) d.jumpGravity = float(((rise * rise) / (fall * fall)) * g);
  if (type == 0xb) {
    d.f14 = 0.0f;
    d.anim = 0x2eb2f752;
  }
}

bool TransitionWallAttachJump(const Vec3& up, const Vec3& stick, float f7d4, float stickMin, uint32_t typeId,
                              WallAttachJumpEnv& env) {
  SwingJumpData sj;
  const JumpMotionConfig mc = env.MotionConfig();
  JumpSwingData(sj, 0x18, kWallAttachJumpAnim, mc, 0.0f, env.HeroGravity());

  sf dx = up.x, dz = up.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), k0), fabs_bits(dx));
  if (m > k0) {
    const sf i = k1 / m;
    const sf z = i * dz, x = i * dx;
    const sf k = k1 / sqrt_ss(z * z + x * x);
    dx = k * x;
    dz = k * z;
  }
  const Vec3 d{float(dx), 0.0f, float(dz)};
  const Vec3 s = sf(stickMin) > sf(f7d4) ? d : stick;
  const sf dot = sf(s.z) * dz + sf(s.x) * dx;
  Vec3 out = s;
  if (!(dot >= sf(F(0xbf333333)))) {
    out = d;
  } else if (!(dot >= sf(F(0x3f5db22d)))) {
    const sf cross = -dx * sf(s.z) + sf(s.x) * dz;
    out = Rotate(d, AxisAngle({0.0f, 1.0f, 0.0f}, cross <= k0 ? F(0xbf060a92) : F(0x3f060a92)));
  }

  const JumpSpeedConfig sc = env.SpeedConfig();
  const sf mag = sf(f7d4) < sf(stickMin) ? sf(F(0x3ea8f5c3)) : sf(f7d4);

  FallData jd;
  std::memset(&jd, 0, sizeof jd);
  jd.typeId = typeId;
  jd.size = 0x9c;
  jd.minStartY = F(0xf149f2ca);
  jd.f7c = -1.0f;
  jd.f80 = -1.0f;
  jd.f84 = F(0x7149f2ca);
  jd.f88 = -1.0f;
  jd.f92 = 0x3e;
  jd.trk97 = 0xff;
  jd.flags |= 1;
  jd.dir = abilities::JumpDataDirection(out, {0.0f, 1.0f, 0.0f});
  jd.f74 = f7d4;
  jd.type = 0x18;  // 0x12df2d0
  jd.anim = sj.anim;
  jd.vy = sj.f14;
  jd.hspeed = float((sf(sc.runSpeedMaxMin) - sc.minLaunchSpeed) * mag + sc.minLaunchSpeed);
  jd.gravity = sj.gravity;
  jd.jumpGravity = sj.jumpGravity;
  if (!env.RequestJump(jd)) return false;
  if (!env.InputHeld()) env.Consume();
  return true;
}

}  // namespace msm2::state
