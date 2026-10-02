// HeroStateJumpLandIdleLocal (docs/re/abilities/landing.md).
#include "msm2/state_jump_land_idle.h"

namespace msm2::state {

namespace {

constexpr float kHardHold = 0.1f;   // .rdata 0x52f7de8
constexpr float kLateEvent = 0.1f;  // .rdata 0x52f7de8

}  // namespace

bool JumpLandIdleCheckTransitions(JumpLandIdleDriver& d, JumpLandIdleCheckEnv& env) {
  uint32_t clip;
  if (env.CurrentClip(&clip) && clip != d.clip && d.clipWindows) {
    const bool reset = 0.0f > d.windowTime;
    d.clip = clip;
    if (reset) env.WindowReset();
    const float run = env.ClipRange(0x4e54fa8f);
    d.runFrom = run >= 0.0f ? run : d.windowTime;
    const float jump = env.ClipRange(0x1f2f2bea);
    d.jumpFrom = jump >= 0.0f ? jump : d.windowTime;
  }
  const float t = env.GraphTime();
  const bool done = !env.GraphA0() || env.GraphA8();
  bool leave = true, jump = true, run = true;
  if (d.clipWindows) {
    leave = done || t >= d.windowTime;
    jump = done || t >= d.jumpFrom;
    run = done || t >= d.runFrom;
  }
  if (d.hard && env.TimeInState() > kHardHold) {
    env.Lock60Release();
    if (env.Actor3471260() && env.Tm398()) return true;
    d.hard = 0;
    return false;
  }
  if (env.Tm6f8() || env.Tm700() || env.TmB0({0.0f, 0.0f, 0.0f}) || env.Tm7c0()) return true;
  if (leave) {
    if (d.comp2d8 && env.End2d8()) d.comp2d8 = 0;
    if (env.Tm728()) return true;
  }
  const int32_t mode = env.TrackerMode();
  const uint32_t anim = mode == 1 ? 0xb6859d1a : 0;
  AnimTransitionRequest q;
  q.anim = anim;
  q.f14 = 2;
  if (env.AnimTransition(q)) return true;
  if (leave ? env.DriverVf20() : jump && env.Tm2a8()) return true;
  if (run && env.Tm70(2)) return true;
  const bool late = env.GraphEvent() && env.TimeInState() > kLateEvent;
  if (!done && !late) return false;
  return env.Tm68(true, mode == 1, anim);
}

}  // namespace msm2::state
