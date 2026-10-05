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
  std::memcpy(&v, &r.allowIdleValue, 4);
  return v;
}

}  // namespace

void JumpLandProcOnEnter(JumpLandProc& p, const JumpLandData& d, JumpLandProcEnv& env) {
  p.type = d.type;
  p.fall = d.fallDist;
  p.anim = d.anim;
  p.strafe = d.f59 != 0;
  const int32_t mode = env.Mode2a8();
  const bool locked = env.Flag(0x100);
  p.mode1 = mode == 1;
  p.mode2 = mode == 2;
  p.soft = 1;
  const bool combat = env.Combat();
  float fall = 0.0f, speed = 0.0f;
  env.RunLandLimits(&fall, &speed);
  uint32_t var = 0xbe49abbe;
  if ((!(fall >= p.fall) || d.speed > speed) && !combat && !locked) {
    var = 0x3b482ae0;
    p.soft = 0;
  }
  env.SetGraphVar(0x7e41973b, var);
  env.SetFlag(0x40);
  env.RunOnEnter(d);
}

void JumpLandProcReset(JumpLandProc& p, JumpLandProcEnv& env) {
  env.RunReset();
  env.Clear2d8();
  p.run[0x17f] = 1;
  p.animRead = 0;
}

void JumpLandProcOnExit(JumpLandProcEnv& env) {
  env.RunOnExit();
  env.ClearFlag(0x40);
}

uint32_t JumpLandProcAnim(JumpLandProc& p, JumpLandProcEnv& env) {
  if (p.anim) return p.anim;
  uint32_t a = p.strafe ? 0x6c238546 : 0x98901568;
  if (p.animRead) return a;
  if (!env.GraphHas(a)) p.anim = a = env.RunAnim();
  p.animRead = 1;
  return a;
}

bool JumpLandProcVf25(float* out, JumpLandProcEnv& env) {
  if (env.RunVf25(out)) return true;
  if (!out) return false;
  *out = 1.0f;
  return true;
}

void JumpLandDriverReset(JumpLandDriver& d, JumpLandEnterEnv& env) {
  env.RunReset();
  d.run.f34f |= 4;
  d.run.f243 = 0;
  d.run.gaitHold = 1;
  d.eventJump = d.events = d.clipRead = d.f373 = 0;
  d.eventAnim = 0;
  d.camLand = d.sprint = 0;
  d.f368 = -1.0f;
  d.noFall = 0;
  d.fallFrom = -1.0f;
}

void JumpLandDriverOnEnter(JumpLandDriver& d, const JumpLandData& data, JumpLandEnterEnv& env) {
  env.RunOnEnter(data);
  d.type = data.type;
  d.run.f34c |= 0x70;
  d.vy = data.vy;
  d.sprint = d.run.sprint;
  d.clipEnd = kUnread;
  d.strafe = data.f59 != 0;
  d.noFall = data.f5a;
  if (data.type != 0xc && env.CameraMode() == 8) {
    env.CameraLandBlend();
    d.camLand = 1;
  }
  env.SubscribeEvents();
}

void JumpLandEvent(JumpLandDriver& d, uint32_t type, uint32_t e144, uint8_t e138) {
  if (!d.events) return;
  if (type == 0x2d62526c) {
    d.eventAnim = e144;
    d.eventJump = 1;
    return;
  }
  d.eventJump = 0;
  d.events = e138 == 0;
}

void JumpLandMotionPrologue(JumpLandDriver& d, JumpLandMotionEnv& env) {
  float time;
  if (!d.clipRead && env.Clip(&time)) {
    const float stop = env.ClipRange(0x36671470);
    const bool on = stop >= -0.0001f;
    uint8_t f = uint8_t((d.run.f34c & 0xdf) | (on << 5));
    if (on) {
      d.run.f34c = uint8_t(((f | 0x10) & 0xdf) | (stop > time ? 0x20 : 0));
      d.run.prevDir = env.ActorForward();
      env.SubscribeStopTurn();
    } else {
      d.run.f34c = uint8_t(f & 0xef);
    }
    if (env.QuickRecovery() && !env.LockedSix()) d.events = env.ClipRange(0x2d62526c) >= 0.0f;
    d.f368 = env.ClipRange(0xdaec0b0d);
    d.clipRead = 1;
  }
  d.f373 = d.events && !d.eventJump && (d.f373 || env.JumpPressed(0.25f));
}

bool JumpLandJump(const JumpLandDriver& d, JumpLandJumpEnv& env) {
  env.TmSetA58(d.events);
  if (!d.events || env.Indoors()) return env.RunJump();
  if (!d.eventJump) return false;
  SwingJumpData j;
  j.anim = d.eventAnim;
  if (!env.Tm2a8(0x33, 0x8002 + (d.f373 != 0), j)) return false;
  env.TrackerJumped();
  return true;
}

bool JumpLandIdle(const JumpLandDriver& d, bool a, uint32_t anim, JumpLandCheckEnv& env) {
  return env.Tm68(a, (d.run.f34f >> 3) & 1, anim);
}

bool JumpLandCheckEnv::Vf52(const JumpLandDriver& d, bool a, uint32_t anim) { return JumpLandIdle(d, a, anim, *this); }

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
  if (t >= d.run.f204 && env.Vf52(d, false, anim)) return true;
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
  return idle && env.Vf52(d, leave, anim);
}

}  // namespace msm2::state
