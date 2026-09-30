// 0x13371b0 swing InitVelocity (docs/re/swing-state-machine.md, "Swing entry velocity").
#include <cstring>

#include "msm2/state_enter.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

float At(const SwingLocal& s, size_t off) {
  float v;
  std::memcpy(&v, reinterpret_cast<const uint8_t*>(&s) + off, 4);
  return v;
}

// 0xf415c0 StickTurnDirection(camFwd, velDir, stick, &reversed); same as port/attach/input.cpp.
Vec3 StickTurnDirection(const Vec3& camFwd, const Vec3& velDir, const Vec3& stick, uint8_t* reversed) {
  const Vec3 mid = SlerpDir(camFwd, velDir, Sat(AngleBetween(camFwd, velDir) * F(0x3ff47645) - 1.0f));
  const float ang = AngleBetween(stick, mid) * F(0x42652ee0);
  *reversed = 0;
  if (!(ang > 90.0f)) return stick;
  if (ang >= 135.0f) {
    *reversed = 1;
    return SlerpDir(stick, -mid, Sat((ang - 135.0f) * F(0x3cea0ea1)) * F(0x3f266666) + F(0x3eb33333));
  }
  const float d = (stick.x * mid.x + stick.y * mid.y) + stick.z * mid.z;
  return Norm({stick.x - d * mid.x, stick.y - d * mid.y, stick.z - d * mid.z});
}

}  // namespace

void SwingInitVelocity(SwingLocal& s, SwingInitVelEnv& env) {
  Vec3 v = env.MoverVelocity();
  env.HunterVelOverride(&v);
  const float speed = float(LenXZ_MaxZX(v.x, v.z));

  const XZ c = NormXZ_MaxZ0X(At(s, 0x434), At(s, 0x43c));  // camera matrix (+0x414) row 2
  const Vec3 camDir = {float(c.x), 0.0f, float(c.z)};
  Vec3 dir = camDir;
  if (speed >= F(0x3a83126f)) {  // 0.001
    const float m = fmax_sse(fmax_sse(0.0f, fabs_bits(v.z)), fabs_bits(v.x));
    const float i = 1.0f / m;
    const float x = i * v.x, y = i * 0.0f, z = i * v.z;
    const float k = 1.0f / float(sqrt_ss((y * y + x * x) + z * z));
    dir = {k * x, k * y, k * z};
  }

  const Vec3 st = StickTurnDirection(camDir, dir, s.stickDir, &s.f729);
  const float turn = Sat(AngleBetween(dir, st) * F(0x3ff47645) - F(0x3f2aaaab));  // 6/pi, 2/3
  const float slow = 1.0f - Sat((speed - 10.0f) * F(0x3d23d70a));                // 0.04
  const float stick = Sat((s.stickMag - F(0x3dcccccd)) * F(0x40555555));          // 0.1, 3.3333333
  float w, h = speed;
  if (!s.f729) {
    const float k = (turn * slow) * stick;
    w = k + (1.0f - k) * env.HunterCamTurnBlend();
  } else {
    h = fmin_sse(speed, 6.0f);
    w = 1.0f;
  }
  const Vec3 d = SlerpDir(dir, st, w);
  s.vel = {h * d.x, h * d.y + v.y, h * d.z};
  s.f5f8 = w < F(0x38d1b717) ? 1.0f : 0.0f;  // 0.0001
}

}  // namespace msm2::state
