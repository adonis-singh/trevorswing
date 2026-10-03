// HeroStateJumpLandIdleLocal (docs/re/abilities/landing.md).
#include "msm2/state_jump_land_idle.h"

namespace msm2::state {

namespace {

constexpr float kHardHold = 0.1f;    // .rdata 0x52f7de8
constexpr float kLateEvent = 0.1f;   // .rdata 0x52f7de8
constexpr float kUnread = 1e30f;     // 0x7149f2ca
constexpr float kStill = 0.4f;       // .rdata 0x5308774
constexpr float kLandRate = 0.001f;  // .rdata 0x52fcc00

}  // namespace

void JumpLandIdleProcOnEnter(JumpLandIdleProc& p, const JumpLandIdleData& d, JumpLandIdleProcEnv& env) {
  p.type = d.type;
  p.fallDist = d.fallDist;
  p.noAnim = d.f4d != 0;
  p.anim = d.anim;
  p.chosen = 0;
  p.soft = 1;
  p.move = d.f4f != 0;
  const bool locked = env.Flag(0x100);
  uint32_t var = 0xbe49abbe;
  if (!(env.RunLandMaxFall() >= p.fallDist) && !locked) {
    var = 0x3b482ae0;
    p.soft = 0;
  }
  env.SetGraphVar(0x7e41973b, var);
  env.SetGraphVar(0xe2e03384, 0x093ecf2a);
  env.SetFlag(0x40);
  env.IdleOnEnter(d);
  env.ClipFlag();
  env.SetGraphRate(kLandRate);
  p.slowed = 1;
  p.idle[0x160] = 0;
}

void JumpLandIdleProcReset(JumpLandIdleProc& p, JumpLandIdleProcEnv& env) {
  env.IdleReset();
  p.animRead = 0;
}

void JumpLandIdleProcOnExit(JumpLandIdleProcEnv& env) {
  env.IdleOnExit();
  env.ClearFlag(0x40);
}

void JumpLandIdleProcMove(const JumpLandIdleProc& p, JumpLandIdleProcEnv& env) {
  if (!p.move) {
    env.MoverStop();
    return;
  }
  float mag;
  const bool still = env.StickMag(&mag) && !(mag >= kStill);
  Quat q;
  Vec3 t;
  env.GraphRoot(&q, &t);
  const Mat4& m = env.Transform();
  Vec3 disp{0.0f, 0.0f, 0.0f};
  if (!still) {
    const sf a = t.x, b = t.y, c = t.z;
    disp.x = float(sf(m.r[1].x) * b + sf(m.r[0].x) * a + sf(m.r[2].x) * c);
    disp.y = float(sf(m.r[0].y) * a + sf(m.r[1].y) * b + sf(m.r[2].y) * c);
    disp.z = float(sf(m.r[1].z) * b + sf(m.r[0].z) * a + sf(m.r[2].z) * c);
  }
  env.Move(disp, Rotate({m.r[2].x, m.r[2].y, m.r[2].z}, q));
}

uint32_t JumpLandIdleProcAnim(JumpLandIdleProc& p, uint32_t arg, JumpLandIdleProcEnv& env) {
  if (p.noAnim) return 0;
  if (p.anim) return p.anim;
  if (p.chosen) return p.chosen;
  if (env.Mode2a8() == 1) env.Blend2a8();
  uint32_t a = 0x98901568;
  if (!p.animRead) {
    if (!env.GraphHas(a)) p.anim = a = env.IdleAnim(arg);
    p.animRead = 1;
  }
  p.chosen = a;
  return a;
}

void JumpLandIdleProcEvent(JumpLandIdleProc& p, JumpLandIdleProcEnv& env) {
  if (p.slowed) {
    env.SetGraphRate(1.0f);
    p.slowed = 0;
  }
  env.IdleEvent();
}

void JumpLandIdleDriverOnEnter(JumpLandIdleDriver& d, const JumpLandIdleData& data, JumpLandIdleEnv& env) {
  env.IdleOnEnter(data);
  d.vy = data.vy;
  d.clipWindows = data.f4e != 0;
  d.f17d = uint8_t((d.f17d & ~2) | ((data.f50 << 1) & 2));
  d.hard = data.f51;
  d.runFrom = kUnread;
  d.jumpFrom = kUnread;
  d.clip = 0;
  d.f1c2 = 0;
  d.comp2d8 = 0;
  env.WindowInit();
  if (d.hard) env.Lock60Hold();
  if (env.Begin2d8()) d.comp2d8 = 1;
}

void JumpLandIdleDriverOnExit(JumpLandIdleDriver& d, JumpLandIdleEnv& env) {
  env.IdleOnExit();
  if (d.hard) env.Lock60Release();
  if (d.comp2d8 && env.End2d8()) d.comp2d8 = 0;
}

bool JumpLandIdleDriverVf23(JumpLandIdleEnv& env) {
  if (env.HasGraph() && env.GraphA0() && !env.GraphA8()) return false;
  return env.IdleVf23();
}

bool JumpLandIdleCheckTransitions(JumpLandIdleDriver& d, JumpLandIdleEnv& env) {
  uint32_t clip;
  if (env.CurrentClip(&clip) && clip != d.clip && d.clipWindows) {
    const bool reset = 0.0f > d.window.end;
    d.clip = clip;
    if (reset) env.WindowReset();
    const float run = env.ClipRange(0x4e54fa8f);
    d.runFrom = run >= 0.0f ? run : d.window.end;
    const float jump = env.ClipRange(0x1f2f2bea);
    d.jumpFrom = jump >= 0.0f ? jump : d.window.end;
  }
  const float t = env.GraphTime();
  const bool done = !env.GraphA0() || env.GraphA8();
  bool leave = true, jump = true, run = true;
  if (d.clipWindows) {
    leave = done || t >= d.window.end;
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
  q.jumpFlags = 2;
  if (env.AnimTransition(q)) return true;
  if (leave ? env.DriverVf20() : jump && env.Tm2a8()) return true;
  if (run && env.Tm70(2)) return true;
  const bool late = env.GraphEvent() && env.TimeInState() > kLateEvent;
  if (!done && !late) return false;
  return env.Tm68(true, mode == 1, anim);
}

}  // namespace msm2::state
