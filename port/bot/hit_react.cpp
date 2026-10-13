// BotStateHitReactGame (vtable 0x5303418): the reaction of a bot that is hit, does not die and is not in a synced move. OnEnter 0x843cf0 on
// BotStateHitReact's 0x32ffac0, vf28 0x843fe0 on 0x33003a0, the markers 0x32e9220, vf31 0x843960, Update 0x3300690 with 0x32e8ec0, vf12 0x8441b0 on
// 0x3300e00, the abort event's handler 0x843bb0, vf7 0x843c20 on 0x32ff8a0. docs/re/enemy-react.md "Round twenty-six".
// Checked against the exe by tests/bot/hitreact_oracle.cpp, on the takes by tests/bot/hitreact_replay.cpp.
#include <cmath>
#include <cstring>

#include "msm2/bot_react.h"
#include "msm2/math.h"

namespace msm2::bot {
namespace {
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float Bits(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
uint32_t BitsOf(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}
float Abs(float a) { return Bits(BitsOf(a) & 0x7fffffffu); }
float Neg(float a) { return Bits(BitsOf(a) ^ 0x80000000u); }
float Mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
float Mn(float a, float b) { return a < b ? a : b; }  // vminss a, b
bool Same(float a, float b) { return !(a < b || a > b); }  // vucomiss / je: an unordered pair counts as equal
bool Finite(float v) { return (BitsOf(v) & 0x7f800000u) != 0x7f800000u; }
// An event's time, or the fallback for the engine's "none" (-1; vcmpeqss: a NaN stays).
float Or(float t, float fallback) { return t == -1.0f ? fallback : t; }

// |(x, z)| the exe's way: over the larger magnitude first; 0 when that is not above 0.
float Len2(float x, float z) {
  const float m = Mx(Abs(z), Abs(x));
  const float inv = 1.0f / m;
  const float a = x * inv, b = z * inv;
  const float len = std::sqrt(b * b + a * a) * m;
  return 0.0f < m ? len : 0.0f;
}

// The transform's scale (+0x70), ones without a transform (0x837c650).
void Scale(const uint8_t* xf, float s[3]) {
  if (xf) std::memcpy(s, xf + 0x70, 12);
  else s[0] = s[1] = s[2] = 1.0f;
}

// A rate that plays `span` seconds of clip in `time`: within -20 .. 20; an infinite or NaN quotient sets nothing.
void SetRate(uint8_t* inst, float span, float time) {
  const float v = span / time;
  if (!Finite(v)) return;
  Put<uint32_t>(inst, 8, Get<uint32_t>(inst, 8) | 1);
  Put<float>(inst, 0x404, Mn(Mx(v, -20.0f), 20.0f));
}
void SetRateOne(uint8_t* inst) {
  Put<uint32_t>(inst, 8, Get<uint32_t>(inst, 8) | 1);
  Put<float>(inst, 0x404, 1.0f);
}

// 0x32e8ec0: the clip is inside its scale window (+0x64 .. +0x68): no window (-1 and 1e30), no instance, or its time above the start and not at the end.
bool InWindow(const uint8_t* st, HitReactEnv& env) {
  if (Same(-1.0f, Get<float>(st, kHrScaleOn)) && Same(1e30f, Get<float>(st, kHrScaleOff))) return true;
  const uint8_t* inst = env.Instance(Get<int32_t>(st, kHrAnim));
  if (!inst) return true;
  const float t = Get<float>(inst, 0x400) * Get<float>(inst, 0x3f4);
  if (!(t > Get<float>(st, kHrScaleOn))) return false;
  return !(t >= Get<float>(st, kHrScaleOff));
}

// 0x33003a0, BotStateHitReact's vf28: the instance.
void BaseStart(uint8_t* st, const uint8_t* params, HitReactEnv& env) {
  const uint32_t flags = Get<uint32_t>(params, kHpFlags);
  if (flags & 0x4000) {
    Put<int32_t>(st, kHrAnim, env.Playing());
    HitReactRanges(st, env);
  }
  if (Get<int32_t>(st, kHrAnim) <= 0) {
    if (const uint32_t custom = Get<uint32_t>(params, kHpCustomClass)) env.Request(st, custom, Get<float>(st, kHrBlend));
  }
  if (Get<int32_t>(st, kHrAnim) <= 0) env.Request(st, Get<uint32_t>(params, kHpClass), Get<float>(st, kHrBlend));
  if ((flags & 4) && Get<int32_t>(st, kHrAnim) <= 0 && Get<uint32_t>(params, kHpClass) != kClassReactKnockback)
    env.Request(st, kClassReactKnockback, Get<float>(st, kHrBlend));
}

// 0x32ffac0, BotStateHitReact's OnEnter.
void BaseEnter(uint8_t* st, const uint8_t* params, HitReactEnv& env) {
  env.Note(HitReactEnv::kBaseEnter, 0);
  const uint32_t flags = Get<uint32_t>(params, kHpFlags);
  st[kHrEnded] = 0;
  st[kHrStill] = (flags >> 7) & 1;
  st[kHrSpeedUp] = (flags >> 15) & 1;
  Put<float>(st, kHrBlend, Get<float>(params, kHpShake));
  Put<float>(st, kHrSpeed, env.Speed());
  if (!env.Anim()) return;
  env.Note(HitReactEnv::kDirTags, 0);
  if (!env.Movable()) return;
  env.Note(HitReactEnv::kLevel, Get<uint32_t>(params, kHpLevel));
  env.SetFloat(kTagDistance, Get<float>(params, kHpDistance));
  HitReactStart(st, params, env);  // vf28
  Put<uint32_t>(st, kHrDirTag, env.Tag(kTagHitDirection));
  std::memcpy(st + kHrDir, params + kHpDir, 12);
  st[kHrAlong] = (flags >> 4) & 1;
  st[kHrBit6] = (flags >> 6) & 1;
  Put<uint32_t>(st, kHrPush, Get<uint32_t>(params, kHpPush));
  uint8_t* inst = env.Instance(Get<int32_t>(st, kHrAnim));
  // The facing's turn: away from the hit direction (bit 9), to it (bit 8), else by the kHitDirection tag (bit 0).
  float dir[3];
  std::memcpy(dir, st + kHrDir, 12);
  if (inst && (flags & 0x200)) {
    const float back[3] = {Neg(dir[0]), Neg(dir[1]), Neg(dir[2])};
    env.Turn(back, inst);
  } else if (inst && (flags & 0x100)) {
    env.Turn(dir, inst);
  } else if (flags & 1) {
    env.TurnByTag(dir, Get<uint32_t>(st, kHrDirTag));
  }
  Put<float>(st, kHrLength, Get<float>(params, kHpLength));
  Put<float>(st, kHrTail, Get<float>(params, kHpLength + 4));
  Put<float>(st, kHrEarly, -1.0f);
  Put<float>(st, kHrReReact, -1.0f);
  if (inst) {
    const float startTime = Get<float>(params, kHpStartTime);
    if (startTime > 0.0f) env.StartAt(inst, startTime);
    const float playTime = Get<float>(params, kHpPlayTime);
    if (playTime > 0.0f) {
      SetRate(inst, Get<float>(inst, 0x400) - Get<float>(params, kHpStartTime), playTime);
    } else if (const float length = Get<float>(st, kHrLength); length > 0.0f) {
      SetRate(inst, Get<float>(st, kHrScaleOff), length);
    }
    Put<float>(st, kHrEarly, Or(env.EventOf(inst, kEventAllowEarlyTransition), Get<float>(inst, 0x400)));
    Put<float>(st, kHrReReact, Or(env.EventOf(inst, kEventAnimReReact), Get<float>(inst, 0x400)));
  }
  st[kHrOver] = 0;
  st[kHrReReacted] = 0;
  Put<float>(st, kHrScaleY, 1.0f);
  Put<float>(st, kHrScaleXZ, 1.0f);
  if (inst) {
    const float distance = Get<float>(params, kHpDistance);
    if (!(0.0f >= distance)) {
      // The clip's ground travel from now to its end marker is made the Distance by scaling the part of it that lies inside the scale window.
      const float length = Get<float>(inst, 0x400);
      const float end = Or(env.EventOf(inst, kEventScaleToDistanceEnd), length);
      float whole[3], part[3], s[3];
      env.RootBetween(inst, length * Get<float>(inst, 0x3f4), end, whole);
      env.RootBetween(inst, Mx(Get<float>(inst, 0x3f4) * Get<float>(inst, 0x400), Get<float>(st, kHrScaleOn)), Mn(Get<float>(st, kHrScaleOff), end), part);
      Scale(env.Transform(), s);
      for (int i = 0; i < 3; ++i) whole[i] *= s[i], part[i] *= s[i];
      const float partLen = Len2(part[0], part[2]);
      if (partLen > 0.0f) {
        const float wholeLen = Len2(whole[0], whole[2]);
        Put<float>(st, kHrScaleXZ, Mx(((distance - wholeLen) + partLen) / partLen, 0.0f));
      }
    } else if (const float scale = Get<float>(params, kHpScale); !Same(scale, 1.0f)) {
      Put<float>(st, kHrScaleXZ, scale);
    }
  }
  env.Note(HitReactEnv::kAnimSettle, 0);
  st[kHrFace] = (flags >> 12) & 1;
  if (!(flags & 8)) {
    uint8_t* mover = env.Mover();
    if (!mover) return;
    Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) & 0xffffe3ffu);
  }
  HitReactShove(st, env);  // vf31
  if (flags & 0x400) env.Note(HitReactEnv::kVf71, 0);
  float pos[3];
  env.BotPosition(pos);
  Put<float>(st, kHrY, pos[1]);
  if (flags & 0x40) env.Note(HitReactEnv::kObj130, 0);
  if (uint8_t* mover = env.Mover()) {
    Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) & 0xfffeffffu);
    Put<uint32_t>(mover, 0x77c, Get<uint32_t>(mover, 0x77c) | 0x10000000u);
  }
  if ((flags & 0x800) && env.ArcWanted(inst))
    Put<uint32_t>(st, kHrArc, env.AddArc(Get<int32_t>(st, kHrAnim), Get<float>(st, kHrScaleXZ), Get<float>(st, kHrScaleY), Get<float>(inst, 0x404), (flags & 8) != 0));
  if (const float pause = Get<float>(params, kHpPause); pause > 0.0f) {
    const float shake[3] = {0.05f * Get<float>(st, kHrDir), 0.0f, 0.05f * Get<float>(st, kHrDir + 8)};
    Put<uint32_t>(st, kHrPause, env.HitPause(pause, shake));
  }
  Put<float>(st, kHrClock, 0.0f);
  if (env.Machine()) env.Note(HitReactEnv::kStartEvent, 0);
}
}  // namespace

void HitReactRanges(uint8_t* st, HitReactEnv& env) {
  const uint8_t* inst = env.Instance(Get<int32_t>(st, kHrAnim));
  if (!inst) return;
  Put<float>(st, kHrScaleOn, Or(env.Marker(inst, kEventScaleTranslationOn), 0.0f));
  Put<float>(st, kHrScaleOff, Or(env.Marker(inst, kEventScaleTranslationOff), Get<float>(inst, 0x400)));
  Put<float>(st, kHrTurnOn, Or(env.Marker(inst, kEventScaleRotationOn), 0.0f));
  Put<float>(st, kHrTurnOff, Or(env.Marker(inst, kEventScaleRotationOff), Get<float>(inst, 0x400)));
}

void HitReactStart(uint8_t* st, const uint8_t* params, HitReactEnv& env) {
  env.PauseShare(Get<uint64_t>(st, kHrDamager));
  if (Get<uint32_t>(params, kHpFlags84) & 1) {
    Put<float>(st, kHrBlend, Mx(Get<float>(st, kHrBlend), 0.01f));
  } else if (env.HitPaused() || !(0.0f >= Get<float>(params, kHpPause))) {
    Put<float>(st, kHrBlend, 0.0f);
  }
  BaseStart(st, params, env);
  if (!(Get<uint32_t>(params, kHpFlags) & 0x4000)) {
    const float impact = env.EventTime(kEventSyncedAnimImpact);
    if (impact > 0.0f) env.SetTime(impact);
  }
  uint8_t* inst = env.Instance(Get<int32_t>(st, kHrAnim));
  if (inst) {
    const float playTime = Get<float>(params, kHpPlayTime);
    if (playTime > 0.0f && !(playTime >= Get<float>(inst, 0x400))) {
      SetRateOne(inst);
      Put<float>(st, kHrEnd, playTime);
    }
  }
  env.Note(HitReactEnv::kBreakoutSetup, inst != nullptr);
  Put<float>(st, kHrBreakout, env.EventOf(inst, kEventReactBreakout));
}

void HitReactShove(uint8_t* st, HitReactEnv& env) {
  uint8_t* manager = env.Manager();
  float x = 0.0f, y = 0.0f, z = 0.0f;
  if (env.Instance(env.Playing())) {
    float t[3];
    env.RootAll(t);
    x = t[0], y = t[1], z = t[2];
    const float m = Mx(Mx(Abs(z), Abs(y)), Abs(x));
    if (m > 0.0f) {
      const float inv = 1.0f / m;
      const float a = x * inv, b = y * inv, c = z * inv;
      const float n = 1.0f / std::sqrt((b * b + a * a) + c * c);
      x = n * a, y = n * b, z = n * c;
    }
  }
  const float lift = Get<float>(manager, 0xd98);
  const float raised = lift * 1.2f;
  Put<float>(st, kHrLift, lift);
  const float v[3] = {x * 0.2f, (raised - lift) + y * 0.2f, z * 0.2f};
  if (!(Same(raised, Get<float>(manager, 0xd98)) && Same(4.0f, Get<float>(manager, 0xda4)))) {
    Put<uint32_t>(manager, 0xd9c, Get<uint32_t>(manager, 0xda0));
    Put<float>(manager, 0xd98, raised);
    Put<float>(manager, 0xda4, 4.0f);
    Put<uint32_t>(manager, 0xdac, 0);
  }
  env.Note(HitReactEnv::kManagerTouch, 0);
  env.LiftFeet(v);
}

void HitReactEnter(uint8_t* st, const uint8_t* params, HitReactEnv& env) {
  env.Note(HitReactEnv::kReactBegin, 0);
  env.Note(HitReactEnv::kReactDamager, env.DamagerId(Get<uint64_t>(params, kHpDamager)));
  if (uint8_t* target = env.Target()) Put<uint32_t>(target, 0x10c, Get<uint32_t>(target, 0x10c) | 0x40);
  Put<uint32_t>(st, kHrEnd, 0);
  BaseEnter(st, params, env);
  Put<uint64_t>(st, kHrDamager, Get<uint64_t>(params, kHpDamager));
  Put<double>(st, kHrAbortAt, -1.0);
  Put<uint32_t>(st, kHrAbortDelay, Get<uint32_t>(params, kHpAbortDelay));
  if (params[kHpAbort]) {
    const uint32_t event = Get<uint32_t>(params, kHpAbortEvent);
    if (event == kEventBase) env.Note(HitReactEnv::kAbortRefused, 0);
    else env.AbortOn(event);
  }
  env.Note(HitReactEnv::kAttacker, 0);
  const uint8_t bit = (Get<uint32_t>(params, kHpFlags84) >> 1) & 1;
  st[kHrFlagsF0] = uint8_t((st[kHrFlagsF0] & 0xfe) | bit);
  if (bit) env.Note(HitReactEnv::kMoverVf46, 0);
}

void HitReactUpdate(uint8_t* st, float dt, HitReactEnv& env) {
  const float zero[3] = {0.0f, 0.0f, 0.0f};
  if (env.HitPaused()) {
    float forward[3] = {0.0f, 0.0f, 1.0f};
    if (const uint8_t* xf = env.Transform()) {
      const float scale = Get<float>(xf, 0x78);
      const float inv = scale > 0.0f ? 1.0f / scale : 0.0f;
      forward[2] = inv * Get<float>(xf, 0x28), forward[1] = inv * Get<float>(xf, 0x24), forward[0] = inv * Get<float>(xf, 0x20);
    }
    env.Move(zero, forward, dt);
    return;
  }
  uint8_t* inst = env.Instance(Get<int32_t>(st, kHrAnim));
  const float tail = Get<float>(st, kHrTail);
  Put<float>(st, kHrClock, dt + Get<float>(st, kHrClock));
  if (tail > 0.0f && inst) {  // the exe reads the instance unchecked here
    // Past the scale window's end the rest of the clip is played in +0xb4.
    const float length = Get<float>(inst, 0x400), end = Get<float>(st, kHrScaleOff);
    if (length * Get<float>(inst, 0x3f4) >= end) {
      const float rest = length - end;
      if (rest > 0.0f) SetRate(inst, rest, tail);
      else SetRateOne(inst);
    }
  }
  const bool in = InWindow(st, env);
  const uint8_t* block = env.RootBlock();
  float t[3], s[3];
  std::memcpy(t, block + 0x14, 12);
  const uint8_t* xf = env.Transform();
  Scale(xf, s);
  for (int i = 0; i < 3; ++i) t[i] *= s[i];
  // The actor's rows without their scale.
  float r[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
  if (xf) {
    float inv[3];
    for (int i = 2; i >= 0; --i) {
      const float scale = Get<float>(xf, 0x70 + 4 * i);
      inv[i] = scale > 0.0f ? 1.0f / scale : 0.0f;
    }
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) r[i][j] = inv[i] * Get<float>(xf, 0x10 * i + 4 * j);
  }
  const Vec3 turned = Rotate({r[2][0], r[2][1], r[2][2]}, Get<Quat>(block, 4));
  float facing[3] = {turned.x, turned.y, turned.z};
  float delta[3] = {0.0f, 0.0f, 0.0f};
  if (!env.ArcStep(delta)) {
    if (in) {
      t[0] = Get<float>(st, kHrScaleXZ) * t[0], t[2] = Get<float>(st, kHrScaleXZ) * t[2];
      t[1] = t[1] * Get<float>(st, kHrScaleY);
    }
    for (int j = 0; j < 3; ++j) delta[j] = (t[1] * r[1][j] + t[0] * r[0][j]) + t[2] * r[2][j];
  }
  if (st[kHrAlong] && in) {
    const float len = Len2(delta[0], delta[2]);
    const float hx = Get<float>(st, kHrDir), hy = Get<float>(st, kHrDir + 4), hz = Get<float>(st, kHrDir + 8);
    const float n2 = (hx * hx + hy * hy) + hz * hz;
    const float f = len / std::sqrt(n2);
    const bool none = n2 < 1e-15f;
    delta[0] = none ? len : hx * f;
    delta[1] = none ? 0.0f : hy * f;
    delta[2] = none ? 0.0f : hz * f;
  }
  if (st[kHrFace]) {
    float target[3];
    env.FaceTarget(facing, target);
    env.Face(facing, target, Get<float>(st, kHrTurnOn), Get<float>(st, kHrTurnOff));
  }
  env.Move(st[kHrStill] ? zero : delta, facing, dt);
  if (st[kHrSpeedUp]) {
    float speed = Get<float>(st, kHrSpeed);
    if (in) speed = speed + 0.01f;
    env.SetSpeed(speed);
  }
}

void HitReactTick(uint8_t* st, HitReactEnv& env) {
  if (!st[kHrOver]) {
    const double at = Get<double>(st, kHrAbortAt);
    if (at >= 0.0) st[kHrOver] = double(Get<float>(st, kHrAbortDelay)) + at >= env.Clock();
  }
  if (const uint8_t* inst = env.Instance(Get<int32_t>(st, kHrAnim))) {
    const float early = Get<float>(st, kHrEarly);
    if (!st[kHrOver] && !Same(early, -1.0f)) st[kHrOver] = Get<float>(inst, 0x400) * Get<float>(inst, 0x3f4) >= early;
    const float reReact = Get<float>(st, kHrReReact);
    if (!st[kHrReReacted] && !Same(reReact, -1.0f) && Get<float>(inst, 0x400) * Get<float>(inst, 0x3f4) >= reReact) {
      env.Note(HitReactEnv::kReReact, 0);
      if (env.Movable()) {
        env.Note(HitReactEnv::kMovableVf11, 0);
        st[kHrReReacted] = 1;
      }
    }
  }
  if (Get<int32_t>(st, kHrPush) > 0) env.Note(HitReactEnv::kPush, 0);
}

void HitReactAbort(uint8_t* st, HitReactEnv& env) {
  if (0.0 > Get<double>(st, kHrAbortAt)) Put<double>(st, kHrAbortAt, env.Clock());
}

bool HitReactOver(const uint8_t* st, HitReactEnv& env) {
  const float end = Get<float>(st, kHrEnd);
  if (!(0.0f >= end) && float(env.Now() - Get<double>(st, kHrStart)) >= end) return true;
  if (env.Breakout()) return true;
  return st[kHrOver] || st[kHrEnded] || env.ClipOver();
}

}  // namespace msm2::bot
