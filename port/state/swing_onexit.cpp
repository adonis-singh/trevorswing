// 0x1330b80 HeroStateSwingLocal::OnExit (docs/re/swing-state-machine.md, "Swing state entry and exit").
#include <cstring>

#include "msm2/state_swing_proc.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

uint8_t& Byte(SwingLocal& s, size_t off) { return reinterpret_cast<uint8_t*>(&s)[off]; }

// 0xf33110 / 0xf33280 / 0xf332d0 / 0xf32890 / 0xf32190 / 0xf2d780: tracker setters.
void TrackerBlend(TraversalTrackerExit& t, float a, float b, SwingOnExitEnv& env) {
  t.f770 &= 0xfe;
  t.blendMax = fmax_sse(a, b);
  t.blendMin = fmin_sse(a, b);
  t.f3bc = 0.0f;
  if (!(t.f76e & 0x40)) {
    env.TrackerEvent(0x1f);
    t.f76e |= 0x40;
  }
}
void TrackerJumpBlend(TraversalTrackerExit& t, float a, float b, SwingOnExitEnv& env) {
  t.f3e0 = a;
  t.f3e4 = b;
  if (a > 0.0f && !(t.f76f & 1)) {
    env.TrackerEvent(0x16);
    t.f76f |= 1;
  }
}
void TrackerF332d0(TraversalTrackerExit& t, float a, SwingOnExitEnv& env) {
  t.f3d0 = fmax_sse(a, 0.0f);
  if (!(t.f76e & 0x80)) {
    env.TrackerEvent(0x1c);
    t.f76e |= 0x80;
  }
}
void TrackerF32890(TraversalTrackerExit& t, float a, SwingOnExitEnv& env) {
  t.f3d8 = fmax_sse(a, 0.0f);
  if (!(t.f76f & 8)) {
    env.TrackerEvent(0x2b);
    t.f76f |= 8;
  }
}
void TrackerF32190(TraversalTrackerExit& t, float releaseAngle, float time) {
  if (releaseAngle > -10.0f && time > 0.5f && !(t.f738 >= 1.0f)) t.f738 = fmin_sse(t.f738 + F(0x3eb33333), 1.0f);
}
void TrackerLoop(TraversalTrackerExit& t, const SwingLoopConfig& c) {
  const float v = fmin_sse(fmax_sse(fmin_sse(c.f1028, c.f1054) - t.f398, 0.0f), c.f1050) + t.f398;
  t.f39c = fmax_sse(t.f39c, c.f1058);
  t.f398 = v;
}

}  // namespace

void SwingDriverOnExit(SwingLocal& s, const SwingExitObjects& o, SwingOnExitEnv& env) {
  // 0x119f330 HeroStateBaseLocal::OnExit.
  if ((Byte(s, 0x138) & 1) && o.cacheD0) {
    *o.cacheD0 &= ~1u;
    Byte(s, 0x138) &= 0xfe;
  }
  if ((Byte(s, 0x138) & 2) && o.cacheD0) {
    *o.cacheD0 &= ~0x10000u;
    Byte(s, 0x138) &= 0xfd;
  }

  float jumpBlend = -1.0f;
  if (s.releaseHigh) jumpBlend = s.releaseAuto == 0 ? F(0x3ecccccd) : 1.0f;  // 0.4
  const float jumpBlendB = fmax_sse(jumpBlend, F(0x3eb33333));              // 0.35
  const float camBlend = s.releaseAuto == 0 ? 0.0f : F(0x3e99999a);          // 0.3
  if (o.obj258) *o.obj258 = s.releaseBlendIn;
  if (o.obj248) {  // 0x10bfb90
    const uint8_t off = !(camBlend > 0.0f);
    o.obj248[0xf9d - 0xf98] = off;
    const float v = off ? -1.0f : camBlend;
    std::memcpy(o.obj248, &v, 4);
  }
  if (o.trk) {
    TraversalTrackerExit& t = *o.trk;
    TrackerBlend(t, s.releaseBlendIn, s.releaseBlendOut, env);
    TrackerJumpBlend(t, jumpBlend, jumpBlendB, env);
    TrackerF332d0(t, s.releaseBlendIn, env);
    TrackerF32890(t, s.releaseBlendIn, env);
    TrackerF32190(t, s.releaseAngle, env.TimeInState());
    t.f76e &= 0xef;
    const float* m = s.attachM;
    const Vec3& a = s.localA;
    t.releaseAttach = {(a.z * m[8] + a.x * m[0]) + (a.y * m[4] + m[12]),
                       (a.z * m[9] + a.x * m[1]) + (a.y * m[5] + m[13]),
                       (a.z * m[10] + a.x * m[2]) + (a.y * m[6] + m[14])};
    t.releaseVel = s.vel;
    float mo[4];
    if (SwingReleaseMomentum(s, s.releaseAuto, o.traversalConfig, env, mo) && !s.f729)
      env.TrackerMomentum(mo[0], mo[1], mo[2], mo[3]);
    if (s.f675 && s.mode == 1) TrackerLoop(t, env.LoopConfig());
  }

  if (s.releaseAuto && s.mode != 3 && env.HasNext() && o.rumbleA && o.traversalConfig) {
    float c90, c94;
    env.TraversalConfig(&c90, &c94);
    float k = 1.0f;
    if (s.mode == 0) k = 1.0f - Ramp(NegElev(s.vel) * F(0x42652ee0), 5.0f, 20.0f);
    const float a = k * c90;
    if (a > F(0x38d1b717)) env.RumbleA(a);
    if (o.rumbleB) env.RumbleB(-(k * c94));
  }

  bool tmCalls = env.HasNext();
  if (o.cam) {
    env.CameraExit();
    std::memset(o.cam + 0x14c, 0, 12);
    o.cam[0x158] = 0;
    if (tmCalls && env.NextIsJump() && s.releaseVel.y > F(0x38d1b717)) {
      const float g = fabs_bits(s.releaseGravity);
      env.CameraRelease(s.releaseVel.y, g > F(0x38d1b717) ? fabs_bits(s.releaseVel.y / s.releaseGravity) : 0.25f);
    }
  }
  if (tmCalls) {
    uint8_t* tm = reinterpret_cast<uint8_t*>(o.tm);
    if (!env.SsmE38()) {  // 0x1139bb0
      const uint32_t f = env.FrameValue();
      std::memcpy(tm + 0xa28, &f, 4);
    }
    const double t = (double)0.25f + env.Now();  // 0x113a410
    std::memcpy(tm + 0xa90, &t, 8);
  }
  env.ExitEvent();
}

}  // namespace msm2::state
