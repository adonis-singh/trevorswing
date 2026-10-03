// HeroStateIdleLocal, the Idle driver: enter / exit, the motion message vf19, the exits vf20..vf23 and the two
// batch phases (docs/re/abilities/idle.md).
#include "msm2/math.h"
#include "msm2/state_idle.h"

namespace msm2::state {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

constexpr uint32_t kSpeedTag = 0x6341694;
constexpr uint32_t kTagStand = 0xdbbbceaf, kTagCombat = 0x4796a3f6, kTagCrouch = 0x248b72be;
constexpr uint32_t kMotion = 0xcb86ef8f, kFacing = 0xb37847ee, kSnap = 0x7a248ff0, kStance = 0xbed7d58d;
constexpr uint32_t kYaw = 0x3cb31d7d, kPitch = 0x3ecc7218;
// 0xa019980 at run time.
constexpr Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

Vec3 Forward(IdleDriverEnv& env) {
  const Mat4* m = env.ActorMatrix();
  const Mat4& x = m ? *m : kIdentity;
  return {x.r[2].x, x.r[2].y, x.r[2].z};
}

// The stance change clip (vf22): from the last stance tag to the graph's, by the combat stance before (cs) and now.
uint32_t StanceClip(uint32_t from, uint32_t to, int32_t cs, int32_t c, bool* none) {
  *none = false;
  const auto byStance = [](int32_t s, uint32_t a0, uint32_t a1) { return s == 0 ? a0 : s == 1 ? a1 : 0u; };
  if (from == kTagStand) {
    if (to == kTagCombat) return byStance(c, 0xb6859d1a, 0xe981863f);
    *none = to == kTagStand;
    return 0;
  }
  if (from == kTagCombat) {
    if (to == kTagStand) return byStance(cs, 0x2ae98cda, 0x82c79b11);
    if (to == kTagCombat) {
      if (cs == 0) return c == 1 ? 0xa344365fu : 0u;
      return cs == 1 && c == 0 ? 0x3d7c2134u : 0u;
    }
    return to == kTagCrouch ? 0x319829a6u : 0u;
  }
  if (from == kTagCrouch) {
    if (to == kTagStand) return byStance(cs, 0x2ae98cda, 0x82c79b11);
    if (to == kTagCombat) return 0x604b2bb7;
    *none = to == kTagCrouch;
  }
  return 0;
}

}  // namespace

bool IdleProcExitReady(const IdleProc& p, float t, bool* hold) {
  if (!(sf(0.0f) > sf(p.exitEvent))) {
    *hold = *hold || p.exitBlocked;
    return sf(t) >= sf(p.exitEvent);
  }
  return sf(t) > fmin_sse(sf(p.allowIdle), sf(p.clipEnd));
}

void IdleDriverReset(IdleDriver& d, IdleDriverEnv& env) {
  env.InitDriver();
  d.moveType = env.MessageType(0x545f048);
  d.updateType = env.MessageType(0x545f060);
  env.Combat870(1);
  env.GraphHold(false);
  d.flags2 &= 0xf2;
  d.speedScale = 1.0f;
  d.lookHold = 0.0f;
  d.flags = (d.flags & 1) | 0x20;
  d.lookEase = 0.0f;
  env.Subscribe(0x1364650, 0xba79c80);
  env.Subscribe(0x1364690, 0xba79c90);
}

void IdleDriverOnEnter(IdleDriver& d, const IdleData& data, IdleDriverEnv& env) {
  env.BaseOnEnter();
  d.flags = (d.flags & 0xfe) | (data.flags >> 4 & 1);
  d.facing = data.facing;
  d.anim = data.anim;
  d.speedScale = data.speedScale;
  d.speed = float(F(0x7149f2ca));
  d.flags = (d.flags & 0xf7) | (data.f35 << 3 & 8);
  d.flags2 &= 0xfd;
  d.lookEase = data.f3a;
  d.runFacing = d.facing;
  if (data.flags & 4) {
    env.LookRefreshTarget();
    *env.LookFlags() |= 0x10;
    d.flags |= 4;
  }
  d.combatStance = env.CombatStance();
  d.stanceTag = env.GlobalTag(data.stance);
}

void IdleDriverOnExit(IdleDriver& d, IdleDriverEnv& env) {
  env.BaseOnExit();
  env.Combat870(0);
  env.GraphHold(true);
  if (uint8_t* l = env.LookFlags()) {
    const uint8_t b = *l;
    *l = b & 0xdf;
    if (d.flags & 4) *l = b & 0xcf;
  }
  if (d.flags2 & 1) env.Component54Release();
}

void IdleDriverMotion(IdleDriver& d, const IdleProc& p, float dt, IdleDriverEnv& env) {
  if (!IdleProcClipMode(p)) return;
  const Vec3 root = env.GraphRoot(), scale = env.ActorScale();
  const sf rx = sf(root.x) * scale.x, rz = sf(root.z) * scale.z;
  const Vec3 facing = d.flags & 1 ? d.facing : NormVK_MaxZYX(env.MoverFacing());
  sf speed = d.speed;
  if (!(speed < F(0x7149f2ca) || speed > F(0x7149f2ca))) {
    const float v = Len2(env.MoverVelocity());
    speed = d.flags & 8 ? sf(1000.0f) : sf(v);
    d.speed = float(speed);
  }
  const sf gait = env.GraphTag(kSpeedTag) == kTagCrouch ? F(0x3dcccccd) : sf(1.0f);
  const sf step = fmin_sse(LenXZ_MaxZX(rx, rz), speed * dt);
  const sf m = step * (gait * d.speedScale);
  Vec3 motion{float(m * facing.x), float(m * facing.y), float(sf(facing.z) * m)};
  if (env.DropEdge()) motion = {0.0f, 0.0f, 0.0f};
  Vec3 dir = facing;
  const uint8_t snap = env.GraphFacing(facing, &dir);
  const Vec3 out = snap ? dir : facing;
  env.MessageSet(kMotion, &motion, 12);
  env.MessageSet(kFacing, &out, 12);
  env.MessageSet(kSnap, &snap, 1);
  if (d.flags & 0x80) {
    env.MessageSet(kStance, &d.stanceTag, 4);
    d.flags &= 0x7f;
  }
}

bool IdleDriverTransitions(IdleDriverEnv& env) {
  if (env.Tm113b030()) return true;
  for (uint32_t vf : {0xb0u, 0x3b0u, 0x490u, 0x728u})
    if (env.Tm(vf)) return true;
  if (env.Tm113b8b0()) return true;
  for (uint32_t vf : {0x78u, 0x1c0u, 0xf8u, 0x1f8u, 0x688u, 0x98u, 0x270u, 0x3e0u, 0x6b0u, 0x740u, 0x170u, 0x260u,
                      0x4b0u, 0x2a8u, 0xc8u, 0x720u, 0x2a0u, 0x298u, 0x250u, 0x6b8u, 0x640u})
    if (env.Tm(vf)) return true;
  return env.Vf23();
}

bool IdleDriverRunExit(IdleDriver& d, const IdleProc& p, IdleDriverEnv& env) {
  const bool clip = IdleProcClipMode(p);
  const bool allow = !clip || IdleProcAllowIdle(p, env.ProcTimeInPhase());
  // 0x1363f40 also calls 0x1361c20; its result is unused, but it reads the clip clock again.
  if (clip) (void)IdleProcClipEnded(p, env.ProcTimeInPhase());
  bool hold = env.HoldButton();
  const bool ready = !clip || IdleProcExitReady(p, env.ProcTimeInPhase(), &hold);
  if (ready && env.TmRun(2 - hold)) return true;
  if (allow && env.TmRunFacing(d.flags & 0x40 ? &d.runFacing : nullptr)) return true;
  if (env.Tm113b4e0()) return true;
  return allow && env.Vf22();
}

bool IdleDriverStance(IdleDriver& d, const IdleProc& p, IdleDriverEnv& env) {
  if (d.flags2 & 4 && env.TmIdle(0)) return true;
  const int32_t c = env.CombatStance();
  const uint32_t tag = env.GraphTag(kSpeedTag);
  if (p.mode == 3 && d.stanceTag != tag && tag == kTagStand && IdleProcHasF128(p)) {
    d.flags |= 0x80;
    d.stanceTag = kTagStand;
  }
  if (c == d.combatStance && d.stanceTag == tag) return false;
  bool none;
  const uint32_t anim = StanceClip(d.stanceTag, tag, d.combatStance, c, &none);
  if (none) return false;
  return env.TmIdle(anim);
}

bool IdleDriverStrafeStand(IdleDriverEnv& env) { return env.TmStrafeStand(env.Alerted()); }

void IdleDriverPhaseA(IdleDriver& d, float dt, IdleDriverEnv& env) {
  env.MessageBegin(d.moveType);
  if (!(d.flags2 & 2)) {
    const Vec3 f = env.MoverFacing();
    env.MessageSet(kFacing, &f, 12);
  }
  env.Vf19(dt);
  env.SendMessageA();
  if (env.Has1a0()) {
    const bool charging = env.TmCharging();
    if (!charging) {
      if (d.flags2 & 1) {
        env.Toggle1a0(false);
        d.flags2 &= 0xfe;
      }
    } else if (!(d.flags2 & 1)) {
      env.Toggle1a0(true);
      d.flags2 |= 1;
    }
  }
  if (env.HasTracker()) {
    const uint8_t b = (d.flags2 & 0xf7) | (d.flags2 << 1 & 8);
    d.flags2 = (!(sf(0.0001f) >= sf(env.TrackerCharge())) ? 4 : 0) | (b & 0xfb);
  }
}

void IdleDriverPhaseB(IdleDriver& d, IdleProc& p, float dt, IdleDriverEnv& env) {
  const int32_t mode = p.mode;
  const sf sx = env.CameraStickX(), sy = env.CameraStickY();
  const bool moving = fmax_sse(fabs_bits(sy), fabs_bits(sx)) > F(0x3d4ccccd);
  const sf hold = moving ? sf(0.5f) : fmax_sse(sf(d.lookHold) - dt, sf(0.0f));
  d.lookHold = float(hold);
  p.noFidget = hold > F(0x38d1b717);
  if (d.flags & 0x10) {
    if (mode != 2 && moving) d.flags &= 0xef;
  } else {
    d.flags = (mode == 2 ? 0x10 : 0) | (d.flags & 0xef);
  }
  uint8_t& look = *env.LookFlags();
  look = (look & 0xdf) | (~d.flags & 0x20);
  env.LookUpdate();
  const sf yaw = env.LookYaw(), pitch = env.LookPitch();
  const sf e = d.lookEase;
  sf f = e < F(0xb8d1b717) ? sf(0.0f) : sf(1.0f);
  if (e > F(0x38d1b717)) {
    const sf t = env.TimeInState();
    const sf k = fmin_sse(fmax_sse((t - e) + (t - e), sf(0.0f)), sf(1.0f));
    f = (sf(1.0f) - sf(Cos(float(k * F(0x40490fdb))))) * sf(0.5f);
  }
  const float lookYaw = float(f * yaw), lookPitch = float(pitch * f);
  env.MessageBegin(d.moveType);
  env.MessageSet(kYaw, &lookYaw, 4);
  env.MessageSet(kPitch, &lookPitch, 4);
  env.SendMessageA();
  env.GraphUpdate();
  const Quat q = env.MoverTurn();
  d.facing = Rotate(d.facing, q);
  d.runFacing = Rotate(d.runFacing, q);
  if (!(sf(env.TimeInState()) > F(0x3ba3d70a)) || !(sf(env.TimeSinceMessage()) > F(0x3dcccccd))) return;
  env.MessageBegin(d.updateType);
  Vec3 dir = env.MoverFacing();
  const sf eps = F(0x3a83126f);
  if (!(fabs_bits(sf(dir.x)) > eps) && !(fabs_bits(sf(dir.y)) > eps) && !(fabs_bits(sf(dir.z)) > eps))
    dir = Forward(env);
  env.UpdateDirection(dir);
  env.UpdateTime();
  const Vec3 fwd = Forward(env);
  const float yawOut = WrapPi(float(sf(Atan2(fwd.x, fwd.z)) + lookYaw));
  const float pitchOut = WrapPi(float(sf(-Atan2(fwd.y, Len2(fwd))) + lookPitch));
  env.MessageSet(kYaw, &yawOut, 4);
  env.MessageSet(kPitch, &pitchOut, 4);
  env.SendUpdate();
}

}  // namespace msm2::state
