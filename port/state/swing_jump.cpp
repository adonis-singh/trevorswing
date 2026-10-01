// HeroTransitionManager::TransitionSwingJump 0x111a4b0: release into HeroStateSwingJump (docs/re/swing-release.md).
#include "msm2/state.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
float Sqrt(float x) {
  float r;
  __asm__("vsqrtss %1, %1, %0" : "=x"(r) : "x"(x));
  return r;
}
bool Small(const Vec3& v) {  // every |component| <= 0.01 (ja: ordered >)
  float e = F(0x3c23d70a);
  return !(fabs_bits(v.x) > e) && !(fabs_bits(v.y) > e) && !(fabs_bits(v.z) > e);
}

}  // namespace

bool TransitionSwingJump(TransitionManager& tm, const Vec3& vel, const SwingJumpData& d, uint8_t type, uint32_t flags,
                         const Vec3& planeN, SwingJumpEnv& env) {
  float x = vel.x, z = vel.z;
  float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
  Vec3 dir{x, 0.0f, z};
  if (m > 0.0f) {
    float i = 1.0f / m;
    float zi = i * z, xi = i * x;
    float r = 1.0f / Sqrt(zi * zi + xi * xi);
    dir = {r * xi, 0.0f, r * zi};
  }
  if (Small(dir)) dir = tm.facing;
  uint32_t t = type == 0xff ? 0x11u : type;

  SwingJumpRequest r{};
  r.anim = d.anim ? d.anim : 0x2d8ca290u;
  float blend = (tm.f7ff & 4) ? F(0x3dcccccd) : 0.25f;  // 0.1
  bool blendType = t == 0x12 || t == 0x3b;

  // 0x12ded50: project dir off the plane normal, normalise unless ~0.
  float dot = (dir.x * planeN.x + dir.y * planeN.y) + dir.z * planeN.z;
  Vec3 p{dir.x - dot * planeN.x, dir.y - dot * planeN.y, dir.z - dot * planeN.z};
  r.dir = Small(p) ? p : Norm(p);
  r.f74 = tm.f7d4;
  // 0x12df2d0.
  if (t == 0x2a) {
    r.type = 3;
    r.flags = 0x100;
  } else {
    r.type = (uint8_t)t;
  }

  float i = 1.0f / m;
  float zi = i * z, xi = i * x;
  float hs = Sqrt(zi * zi + xi * xi) * m;
  r.hspeed = 0.0f < m ? hs : 0.0f;
  r.gravity = d.gravity;
  r.f7c = d.f20;
  r.jumpGravity = d.jumpGravity;
  float b = blendType ? blend : 0.0f;
  r.blend = d.blend < 0.0f ? b : d.blend;
  r.hash30 = 0x25270fc4;
  r.f84 = d.f30;
  r.vy = vel.y;
  r.f80 = d.f2c;
  if ((flags >> 13) & 1) r.flags |= 0x200;
  if (d.flag400) r.flags |= 0x400;
  if (d.facingMode4) r.flags |= 0x800;
  if ((tm.f7d0 >> 13) & 1) r.fa0 |= 2;
  if ((tm.f7d0 >> 19) & 1) r.fa0 |= 1;
  if ((tm.f7d0 >> 12) & 1) r.fa0 |= 4;
  r.trk97 = env.TrackerFcd0();
  if ((flags >> 9) & 1) r.flags |= 0x10;
  env.TrackerF32fc0((flags >> 9) & 1);
  if (flags & 8) r.flags |= 1;
  if (!env.RequestSwingJump(r)) return false;
  if (!env.HeroE38()) env.JumpEvent();
  tm.fb48 = 0;
  return true;
}

}  // namespace msm2::state
