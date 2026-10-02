// HeroStateJumpLandLocal (docs/re/abilities/landing.md).
#include <cmath>
#include <cstring>

#include "msm2/state_jump_land.h"

namespace msm2::state {

namespace {

constexpr float kUnread = 1e30f;          // .rdata 0x52f96c0
constexpr float kFallFromDefault = 0.12f; // .rdata 0x536b8c0
constexpr float kLateEvent = 0.15f;       // .rdata 0x52f9958

// Run +0x210: the clip's 0x372bbe14 anim (vf40 0x12e68f0), used with +0x34f bit 3.
uint32_t RunClipAnim(const RunDriver& r) {
  uint32_t v;
  std::memcpy(&v, r.pad20c + 4, 4);
  return v;
}

}  // namespace

bool JumpLandIdle(const JumpLandDriver& d, bool a, uint32_t anim, JumpLandCheckEnv& env) {
  return env.Tm68(a, (d.run.f34f >> 3) & 1, anim);
}

bool JumpLandCheckTransitions(JumpLandDriver& d, JumpLandCheckEnv& env) {
  if (std::isnan(d.clipEnd) || d.clipEnd == kUnread) {
    float end, fallFrom, length;
    if (env.ClipRanges(env.ProcAnim(), &end, &fallFrom, &length)) {
      d.clipEnd = end >= 0.0f ? end : length;
      d.fallFrom = fallFrom < 0.0f ? kFallFromDefault : fallFrom;
    }
  }
  const uint32_t cur = env.CurrentAnim();
  const float t = env.GraphTime();
  if (!env.Ready()) return false;
  if (env.Tm1c0() || env.TmF8() || env.Tm1f8() || env.Tm170() || env.TmC8() || env.Tm330() || env.Tm6f8() ||
      env.Tm700())
    return true;
  if (!d.noFall && t >= d.fallFrom && env.TmB0(env.MoverVelocity())) return true;
  if (env.Tm78() || env.Tm260() || env.Tm270() || env.Tm3e0() || env.Tm490()) return true;
  if (env.DriverVf37() && env.Tm688()) return true;
  if (env.Tm7c0() || env.Jump() || env.Tm640() || env.Tm6b8()) return true;
  StrafeStandData s{};
  s.on = 1;
  s.anim = 0x4551371c;
  s.lock = env.Lock128();
  if (env.Tm6f0(s)) return true;

  const bool clipAnimOn = d.run.f34f & 8;
  uint32_t anim = clipAnimOn ? 0xc4a88e8a : 0;
  if (RunClipAnim(d.run) && clipAnimOn) anim = RunClipAnim(d.run);
  if (t >= d.run.f204 && JumpLandIdle(d, false, anim, env)) return true;
  if (cur != 0x6c238546 && d.strafe && env.Tm6e8()) return true;
  if (env.Tm250()) return true;

  const uint32_t procAnim = env.ProcAnim();
  const bool held = d.run.gaitHeld && t > (d.f368 > d.run.f204 ? d.f368 : d.run.f204);
  const float tis = env.TimeInState();
  const bool ended = (tis > 0.0f && (!env.GraphA0() || env.GraphA8())) || env.GraphTime() >= d.clipEnd;
  const bool late = env.GraphEvent() && env.TimeInState() > kLateEvent;
  const bool changed = procAnim != cur;
  const bool idle = ended || late || (t > d.run.f204 && changed);
  const bool leave = ended || late || held || changed;
  if (static_cast<int8_t>(d.run.f34c) < 0 && env.Tm70(5)) return true;
  if (leave && (env.Tm6e8() || env.Tm70(d.sprint != 0))) return true;
  return idle && JumpLandIdle(d, leave, anim, env);
}

}  // namespace msm2::state
