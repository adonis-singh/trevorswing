// HeroTransitionManager::TransitionSwing 0x1119d70: swing start conditions (docs/re/swing-state-machine.md).
#include "msm2/state.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
float Sqrt(float x) {
  float r;
  __asm__("vsqrtss %1, %1, %0" : "=x"(r) : "x"(x));
  return r;
}

}  // namespace

bool TransitionSwing(TransitionManager& tm, const FrameClock& clk, const SwingRequest* p, SwingStartEnv& env) {
  if (tm.f7c0 < 0 || env.HunterF68() != 0 || (tm.f803 & 1)) {
    tm.holdTime = 0.0f;
    return false;
  }
  uint32_t handle = 0;
  bool hit = env.HunterPoint(&handle);
  if (hit) tm.hunterHitTime = clk.frameValue;
  float trig = 0.0f;
  env.SwingTrigger(&trig);
  bool held = trig > F(0x3df5c28f);  // 0.12; seta
  bool autoStart;
  bool assist = env.AssistSetting();
  if (assist) held = (tm.f802 >> 5) & 1;
  if (assist && held) {
    if (p) {
      if (p->minAge >= 0.0f && (float)(clk.now - tm.stateTime) > p->minAge) held = false;
      autoStart = p->autoStart != 0;
    } else {
      autoStart = false;
    }
  } else {
    autoStart = p && p->autoStart != 0;
  }
  if (!held) {
    tm.holdTime = 0.0f;
    tm.swingFailed = 0;
    return false;
  }
  float hold = (float)clk.inputDt + tm.holdTime;
  tm.holdTime = hold;
  if (!(hold >= F(0x3d4ccccd)) && !autoStart) {  // 0.05
    tm.swingFailed = 0;
    return false;
  }
  tm.swingPressTime = clk.frameValue;
  float press = 0.0f;
  env.SwingPress(&press);
  bool pressShort = !(press >= F(0x3e19999a));  // 0.15; setb

  float limit = 0.5f;
  if (p && p->dive && env.DiveAssist()) limit = 8.0f - Ramp(env.Setting5b(), F(0x3dcccccd), 0.5f) * 4.0f;
  float m440 = fabs_bits(env.MoverF440());
  if (!(m440 >= limit)) return false;  // jb

  if (!hit) {
    double since = clk.now - tm.failTime;
    if (pressShort && since > 0.5) {
      env.SwingFailEvent();
      tm.failTime = since;
    }
    tm.hunterDelay = fmax_sse(tm.hunterDelay, 2.0f);
    tm.retryTime = clk.now + __builtin_bit_cast(double, 0x3fd6666660000000ull);  // 0.35f as double
    tm.swingFailed = 1;
    return false;
  }

  Vec3 d = (p && p->hasDir) ? p->dir : tm.heroVel;
  float m = fmax_sse(fabs_bits(d.x), fabs_bits(d.z));
  float inv = 1.0f / m;
  float z = d.z * inv, x = d.x * inv;
  float hs = Sqrt(z * z + x * x) * m;
  hs = 0.0f < m ? hs : 0.0f;
  float y = d.y;
  if (hs > 0.5f && !(F(0x3dcccccd) >= tm.f7d4)) {  // 0.1; jae
    Vec3 n = Norm({d.x, 0.0f, d.z});
    float a = AngleBetween(n, tm.camDir);
    float lim = 40.0f - Ramp(a * F(0x42652ee0), 20.0f, 60.0f) * 30.0f;
    if (env.AssistMode()) lim = 4.0f - Ramp(m440, 0.5f, 8.0f) * 14.0f;
    if (y > lim) return false;
  }

  SwingStartData data{};
  data.f64 = F(0x3e4ccccd);  // 0.2
  data.trk7e = 0xff;
  if (p) {
    const uint32_t order[8] = {2, 3, 0, 1, 4, 5, 6, 7};
    for (int i = 0; i < 8; i++) data.req[i] = p->w[order[i]];
    if (p->f31) data.flags |= 0x20;
    if (p->dive) data.flags |= 0x40;
    if (p->f33) data.flags |= 0x80;
    if (p->f35) data.flags |= 0x400;
    if (p->hasDir) {
      data.dir = p->dir;
      data.flags |= 2;
    }
  }
  data.trk7e = env.TrackerFcd0();
  data.trk7f = env.TrackerFcb0();
  data.trk80 = env.TrackerFcc0();
  if (p && p->dive && env.HunterFbc9() && env.DivePerk()) {
    data.dir = {hs * tm.swingDirScale.x, hs * tm.swingDirScale.y + y, hs * tm.swingDirScale.z};
    data.flags |= 0x200;
  }
  if (env.TrackerF310d0()) data.flags |= 0x100;
  if (!env.RequestSwing(handle, data)) return false;
  env.CommitHistory();
  tm.hunterDelay = F(0x3a83126f);  // 0.001
  return true;
}

}  // namespace msm2::state
