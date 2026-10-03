// HeroStateIdle processor and HeroStateIdleLocal driver (docs/re/abilities/idle.md).
#include "msm2/state_idle.h"

#include <cstring>

namespace msm2::state {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

constexpr Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

const Mat4& ActorOrIdentity(IdleProcEnv& env) {
  const Mat4* m = env.ActorMatrix();
  return m ? *m : kIdentity;
}

// 0x38b4f0 RandomRange(a, b): (r >> 8) * 0x33800001 * (b - a) + a.
float RandomRange(float a, float b, IdleProcEnv& env) {
  const uint32_t r = env.Random() >> 8;
  return float(sf(float(r)) * F(0x33800001) * (sf(b) - a) + a);
}

// The timers' vcomiss / ja / jb: true (count down) unless dt >= t and dt >= 0, so a NaN counts down.
bool Runs(float t, float dt) { return sf(t) > sf(dt) || !(sf(dt) >= sf(0.0f)); }

// vf21's speed: the planar velocity's length by max-abs, vmaxss(vmaxss(|z|, |y|), |x|) and ((y*y + x*x) + z*z).
float PlanarSpeed(const MoverStandard& m) {
  const Vec3 v = MoverPlanarVelocity(m);
  const sf px = v.x, py = v.y, pz = v.z;
  const sf mx = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
  const sf s = sf(1.0f) / mx;
  const sf nx = px * s, ny = py * s, nz = pz * s;
  return float(sf(0.0f) < mx ? sqrt_ss((ny * ny + nx * nx) + nz * nz) * mx : sf(0.0f));
}

constexpr uint32_t kSpeedTag = 0x6341694;
constexpr uint32_t kCombatFidget = 0xe39ceff0, kComboFidget = 0xee0cc8e1;
constexpr uint32_t kTagStand = 0xdbbbceaf, kTagCrouch = 0x248b72be;
constexpr uint32_t kLegL = 0x6c8e2082, kLegR = 0x96811de1;

}  // namespace

IdleData MakeIdleData(uint32_t typeId) {
  IdleData d{};
  TransitionDataInitBase(reinterpret_cast<uint8_t*>(&d));
  d.typeId = typeId;
  d.size = 0x3e;
  d.stance = -1;
  d.speedScale = 1.0f;
  return d;
}

bool TransitionIdle(const TransitionIdleArgs& a, uint32_t tm7c0, uint32_t typeId, TransitionIdleEnv& env) {
  const uint32_t anim = a.anim == 0xffffffffu ? 0xc4a88e8au : a.anim;
  uint32_t dataAnim = a.animFlag ? anim : 0;
  if (env.TmA0(0)) return true;
  if (env.Alerted() && env.TmA298(dataAnim, a.force)) return true;
  if (!a.force && !(tm7c0 >> 4 & 1) && env.Gate()) return false;
  uint32_t cls = kIdleClass;
  bool animFlag = a.animFlag;
  if (!(sf(env.TrackerCharge()) <= F(0x38d1b717))) {
    if (!env.InChargeJump()) {
      cls = kIdleChargeJumpClass;
      animFlag = true;
      dataAnim = 0xf6231f8bu;
    }
  } else if (const int32_t* stance = env.CombatStance(); stance && (*stance == 1 || *stance == 2)) {
    cls = kAlertedIdleClass;
  }
  uint8_t stance = 1;
  if (env.HasGoto()) stance = env.GotoStance();
  IdleData d = MakeIdleData(typeId);
  d.stance = int8_t(stance);
  uint16_t flags = 0;
  if (a.a3) flags |= 1;
  if (a.a4) flags |= 2;
  if (animFlag) flags |= 8;
  if (a.a9) flags |= 4;
  d.f3a = a.ease;
  if (a.a10) flags |= 0x20;
  d.speedScale = a.speedScale;
  d.anim = dataAnim;
  if (a.a12) flags |= 0x100;
  const bool gotoDone = env.HasGoto() && env.GotoDone();
  const bool keep = a.a14 && !gotoDone;
  if (a.a11) {
    flags |= 0x80;
    if (!keep) flags |= 0x40;
  } else if (gotoDone) {
    flags |= 0x40;
  }
  if (a.dir) {
    d.facing = *a.dir;
    flags |= 0x10;
  }
  d.flags = uint8_t(flags);
  d.f35 = uint8_t(flags >> 8);
  return env.Request(cls, d);
}

bool PathBlockedStop(const TransitionManager& tm, bool stick, const Vec3* dir, float stickMin, PathBlockedEnv& env) {
  if (tm.f7c0 >> 4 & 1) return false;
  bool blocked = TmGet<uint8_t>(tm, 0x84) >> 1 & 1;
  if (stick) blocked = sf(stickMin) > sf(tm.f7d4);
  if (!blocked && !dir) return false;
  const Vec3 d = dir ? *dir : TmGet<Vec3>(tm, 0x68);
  Vec3 a = d, b = d;
  if (env.PathProbe(&a, &b) && !(sf(a.x) * sf(b.x) + sf(a.y) * sf(b.y) + sf(b.z) * sf(a.z) >= sf(0.0f))) return false;
  if (TmGet<uint8_t>(tm, 0x7d3) & 1) return false;
  TransitionIdleArgs i{};
  i.force = i.animFlag = true;
  i.anim = 0xcfaf971bu;
  i.dir = &d;
  i.speedScale = 1.0f;
  return env.Idle(i);
}

void IdleProcReset(IdleProc& p, const IdleGlobals& g, IdleProcEnv& env) {
  env.InitProcessor();
  env.SetProcFlags(0x41);
  p.pitchRange = float(F(0x3fc90fdb));
  p.yawRange = float(F(0x40490fdb));
  p.lookPitchMax = g.lookPitchMax;
  p.lookYawMax = g.lookYawMax;
  p.pitch = p.yaw = 0.0f;
  p.altFidgets = 0;
  p.noFidget = p.played = 0;
  p.f16c = 0;
  p.noLegIk = p.moverFlags = 0;
  p.exitBlocked = 0;
  p.fidgets = p.combatFidgets = 1;
  p.f128 = p.exitEvent = -1.0f;
  env.SubscribeEvent();
}

void IdleProcOnEnter(IdleProc& p, const IdleData& d, IdleProcEnv& env) {
  env.BaseOnEnter();
  env.Hook320(true);
  env.IsClass();
  p.facing = d.flags >> 4 & 1 ? d.facing : env.DataFacing(d);
  p.anim = d.anim;
  p.lastFidget = p.combatFidget = -1;
  p.lastAlt = 0;
  p.timerDone = 0;
  p.randomStart = p.blendOnce = d.flags & 1;
  p.f169 = d.flags >> 1 & 1;
  p.f16c = d.flags >> 5 & 1;
  p.noLegIk = d.flags >> 6 & 1;
  p.moverFlags = d.flags >> 7 & 1;
  bool fidget = d.flags >> 3 & 1;
  if (fidget && !env.IsFidgetClip(p.anim)) {
    p.anim = 0;
    fidget = false;
  }
  float a, b, c, e;
  env.Vf29(&a, &b, &c, &e);
  p.mode = fidget ? 3 : 0;
  p.fidgetTimer = RandomRange(a, b, env);
  p.timer118 = RandomRange(c, e, env);
  float start = 0.0f;
  if (d.flags & 1) start = float(sf(float(env.Random() >> 8)) * F(0x31cccccf));
  p.speedTag = env.GraphTag(kSpeedTag);
  p.stanceTag = d.stance >= 0 ? env.GlobalTag(d.stance) : p.speedTag;
  p.playing = 0;
  env.TraversalEvent(0x28320e0e);
  env.Vf30();
  env.SetGraphFloat(0x19ffe9a0, 0.0f);  // 0x307b620("Hands_Open" 0x545f088, 0xedb88320)
  env.Vf32();
  if (fidget && p.anim == 0xcfaf971b)
    IdleProcTurn(p, p.facing, env);
  else
    env.Vf27(start);
  p.combat = env.CombatHandle();
  env.Lock60Set();
  env.CameraTag(0x63e3d5e8);
  env.Clear2d8();
  env.MoverLimits(-8.0f, -30.0f, float(F(0x41490fdb)));
  if (p.moverFlags) env.MoverFlags(true);
}

void IdleProcOnExit(IdleProcEnv& env) {
  env.BaseOnExit();
  if (env.HasIk()) {
    env.IkPelvis(false);
    env.IkChainOff(kLegL);
    env.IkChainOff(kLegR);
  }
  if (env.HasGraph()) env.SetGraphVar(0x5357f7e0, 0xe933da1c);
  env.Hook320(false);
  env.MoverFlags(false);
}

void IdleProcMessage(IdleProc& p, IdleProcEnv& env) {
  uint8_t turn = 0;
  if (env.MessageField(0xa0cce306, &turn, 1) && turn == 1) {
    const Vec4& f = ActorOrIdentity(env).r[2];
    Vec3 dir{f.x, f.y, f.z};
    env.MessageField(0xc57bdcae, &dir, 0xc);
    IdleProcTurn(p, dir, env);
  }
  Vec3 v;
  const bool motion = env.MessageField(0xcb86ef8f, &v, 0xc);
  const bool facing = env.MessageField(0xb37847ee, &v, 0xc);
  if (motion || facing) {
    uint8_t snap = 0;
    env.MessageField(0x7a248ff0, &snap, 1);
    env.MessageBase(snap);
  }
  env.Vf28();
}

void IdleProcUpdate(IdleProc& p, float dt, IdleProcEnv& env) {
  switch (p.mode) {
    case 0:
      IdleProcTick(p, dt, env);
      return;
    case 1:
      if (!env.GraphA0() || env.GraphA8()) {
        p.mode = 0;
        env.Vf27(0.0f);
      }
      return;
    case 2: {
      const uint32_t combat = env.CombatHandle();
      env.MoverHold();
      if (combat != p.combat || env.Busy2b8() || env.GraphNearEnd()) {
        p.mode = 0;
        env.Vf27(0.0f);
      }
      return;
    }
    case 3:
      env.Vf22(dt);
      return;
    default:
      return;
  }
}

void IdleProcLegIk(const IdleProc& p, IdleProcEnv& env) {
  const uint32_t tag = env.GraphTag(kSpeedTag);
  if (!env.HasIk()) return;
  const float speed = PlanarSpeed(env.Mover());
  if (sf(1.0f) < sf(speed) || tag == kTagStand) {
    if (env.IkChainOn(kLegL)) {
      env.IkChainOff(kLegL);
      env.IkChainOff(kLegR);
    }
  } else if (!env.IkChainOn(kLegL) && !p.noLegIk) {
    env.IkChainSet(kLegL, 0x1b8547c2);
    env.IkChainSet(kLegR, 0xa0d49c6e);
  }
  if (p.noLegIk || sf(F(0x38d1b717)) <= sf(speed) || tag == kTagStand || tag == kTagCrouch)
    env.IkPelvis(false);
  else
    env.IkPelvis(true);
}

void IdleProcVf22(IdleProc& p, float dt, IdleProcEnv& env) {
  IdleProcTick(p, dt, env);
  if (env.GraphA0() && !env.GraphA8()) return;
  p.mode = 0;
  env.Vf27(0.0f);
}

void IdleProcVf23(const Vec3& dir, IdleProcEnv& env) {
  if (!env.HasGraph()) return;
  env.SetGraphFloat(0xb26c1350, env.Vf24(dir));
}

float IdleProcFacingAngle(const Vec3& dir, IdleProcEnv& env) {
  const Mat4& m = ActorOrIdentity(env);
  const Vec4 &right = m.r[0], &up = m.r[1], &fwd = m.r[2];
  const sf dot = (sf(up.x) * dir.x + sf(up.y) * dir.y) + sf(up.z) * dir.z;
  const Vec3 p = Norm({float(sf(dir.x) - sf(up.x) * dot), float(sf(dir.y) - sf(up.y) * dot),
                       float(sf(dir.z) - sf(up.z) * dot)});
  const float a = AngleBetween(p, {fwd.x, fwd.y, fwd.z});
  const sf side = (sf(right.y) * p.y + sf(right.x) * p.x) + sf(right.z) * p.z;
  const sf deg = (sf(0.0f) <= side ? F(0x42652ee0) : F(0xc2652ee0)) * a;
  return float(fmin_sse(fmax_sse(deg, F(0xc3340000)), F(0x43340000)));
}

uint32_t IdleProcAnim(const IdleProc& p, int32_t mode, IdleProcEnv& env) {
  if (env.AnimOverride()) return 0x155b3cff;
  if (mode == 1) return 0xcfaf971b;
  if (mode == 2) return 0x1912c2ca;
  if (mode == 3) return p.anim;
  return 0xecb475a5;
}

void IdleProcPlay(IdleProc& p, float start, IdleProcEnv& env) {
  p.clipEnd = p.allowIdle = p.f128 = -1.0f;
  if (p.mode != 0) {
    const uint32_t h = env.GraphClip(env.Vf25(p.mode));
    if (!env.ClipValid(h)) p.mode = 0;
    if (p.mode == 1) env.ClipAngle(h, env.Vf24(p.facing));
    if (p.mode == 1 || p.mode == 3) {
      p.clipEnd = env.ClipRange(h, 0x3bff28c9);
      const float allow = env.ClipRange(h, 0x372bbe14);
      p.allowIdle = sf(allow) >= sf(0.0f) ? allow : p.clipEnd;
      p.f128 = env.ClipRange(h, 0x4ebe743d);
      p.exitEvent = -1.0f;
      p.exitBlocked = 0;
      uint32_t at;
      uint8_t e138;
      if (env.ClipEvent(h, 0x1f2f2bea, &at, &e138)) {
        std::memcpy(&p.exitEvent, &at, 4);
        p.exitBlocked = e138 == 0;
      }
    }
    env.ReleaseClip(h);
  }
  const uint32_t anim = env.Vf25(p.mode);
  if (anim == 0) return;
  const uint32_t cur = env.Layer0Class();
  const int32_t var = env.GraphVar158(0xe2e03384);
  const int32_t pose = p.mode != 3 || p.f16c ? 0x93ecf2a : var;
  if (p.played && pose == var && p.stanceTag == p.speedTag && p.mode == 0) {
    if (anim == cur) return;
  } else if (cur == anim && p.mode == 3) {
    p.played = 1;
    return;
  }
  env.GraphRestart();
  env.SetGraphVar(kSpeedTag, p.stanceTag);
  env.SetGraphVar(0xe2e03384, uint32_t(pose));
  env.SetGraphVar(0x5357f7e0, 0xe933da1c);
  p.speedTag = p.stanceTag;
  bool flip = false;
  if (anim == p.anim) {
    float r[4];
    if (env.Layer0Range(r)) {
      flip = !(sf(r[1]) >= sf(r[2]));
      if (sf(0.0f) > sf(r[0])) {
        env.SetGraphInt(0xa8ee1a0a, 0);
      } else {
        const sf x = (sf(r[2]) - r[1]) * r[3] + r[1];
        if (x >= sf(0.0f)) {
          env.SetGraphInt(0xa8ee1a0a, 0);
        } else {
          env.SetGraphInt(0xa8ee1a0a, 1);
          flip = !flip;
        }
      }
    }
    env.SetGraphRate(0.0f);
  }
  const float blend = env.Vf26(p.mode);
  const float b = env.NoBlend() ? 0.0f : blend;
  if (flip) env.Graph74(~0x100u, 4);
  const uint32_t h = env.Request(anim, b);
  if (env.Instance(h)) {
    env.InstFlag(h, kSpeedTag);
    env.InstFlag(h, 0x5398d53b);
    if (anim == p.anim) {
      env.InstFlag(h, 0xe2e03384);
      env.SetPlaying(anim);
    }
    p.playing = anim;
    p.played = 1;
  }
  if (flip) env.Graph74(~0u, 0x104);
  if (sf(start) > sf(F(0x38d1b717))) env.SetGraphTime(start);
}

void IdleProcLook(IdleProc& p, IdleProcEnv& env) {
  if (env.MessageField(0x3cb31d7d, &p.yaw, 4) && env.MessageField(0x3ecc7218, &p.pitch, 4)) {
    const float pitch = Ramp(p.pitch, float(-sf(p.pitchRange)), p.pitchRange);
    env.SetGraphFloat(0xb9381d66, Ramp(p.yaw, float(-sf(p.yawRange)), p.yawRange));
    env.SetGraphFloat(0x9de5bef1, pitch);
    float yaw = 0.0f, pit = 0.0f;
    env.LookClamp(p.yaw, p.pitch, p.lookYawMax, p.lookPitchMax, &yaw, &pit);
    const float a = Ramp(pit, float(-sf(p.lookPitchMax)), p.lookPitchMax);
    env.SetGraphFloat(0x18f48f09, Ramp(yaw, float(-sf(p.lookYawMax)), p.lookYawMax));
    env.SetGraphFloat(0x2be47be1, a);
  }
  if (env.MessageField(0xbed7d58d, &p.stanceTag, 4) && p.stanceTag != p.speedTag && p.stanceTag != kTagStand &&
      env.Vf25(p.mode) == p.playing) {
    const uint32_t stance = p.stanceTag;
    if (env.GraphTag(kSpeedTag) != stance) env.SetGraphVar(kSpeedTag, stance);
    p.speedTag = p.stanceTag;
    const uint32_t h = env.Request(p.playing, -1.0f);
    if (env.Instance(h)) {
      env.InstFlag(h, kSpeedTag);
      env.InstFlag(h, 0x5398d53b);
    }
  }
}

void IdleProcTimes(float* a, float* b, float* c, float* d, IdleProcEnv& env) {
  const uint8_t* t = env.IdleTimesBlock();
  if (a) std::memcpy(a, t + 8, 4);
  if (b) std::memcpy(b, t + 0xc, 4);
  if (c) std::memcpy(c, t + 0x10, 4);
  if (d) std::memcpy(d, t + 0x14, 4);
}

void IdleProcCombatMode(const IdleProc& p, IdleProcEnv& env) {
  int32_t mode = 2;
  if (!env.Combat115b5a0()) {
    mode = 3;
    if (((p.mode - 1) & ~2) == 0 && !(sf(env.TimeInPhase()) >= sf(p.allowIdle)) &&
        (!p.f16c || env.TraversalF50() != 0))
      mode = 2;
  }
  env.CombatMode(mode);
}

bool IdleProcTurn(IdleProc& p, const Vec3& dir, IdleProcEnv& env) {
  if (p.mode == 1) return false;
  const Vec4& up = ActorOrIdentity(env).r[1];
  const sf dot = (sf(dir.x) * up.x + sf(dir.y) * up.y) + sf(dir.z) * up.z;
  p.facing = {float(sf(dir.x) - dot * up.x), float(sf(dir.y) - dot * up.y), float(sf(dir.z) - dot * up.z)};
  p.mode = 1;
  env.Vf27(0.0f);
  if (p.mode == 1) env.Vf23(p.facing);
  return true;
}

bool IdleProcPickFidget(IdleProc& p, IdleProcEnv& env) {
  if (!env.HasGraph()) return false;
  const uint32_t base = env.Vf25(2);
  uint8_t on[8], alt[8];
  int32_t nBase = env.FidgetVariants(base, on);
  int32_t nAlt = 0;
  uint32_t altAnim = 0;
  if (p.altFidgets && env.GraphTag(0x2b3256bf) != 0x56cd1468 && env.CombatAltFidget(&altAnim))
    nAlt = env.FidgetVariants(altAnim, alt);
  uint32_t n = uint32_t(nAlt + nBase);
  if (int32_t(n) <= 0) {
    p.fidgets = 0;
    return false;
  }
  if (int32_t(n) > 1 && p.lastFidget != -1) {
    n--;
    if (!p.lastAlt) nBase = nBase - 1 < 0 ? 0 : nBase - 1;
  }
  const uint32_t r = env.Random() % n;
  int32_t pick = -1;
  uint32_t anim = base;
  if (int32_t(r) < nBase) {
    for (int32_t i = 0, k = 0; i < 8; i++) {
      if (!on[i] || (p.lastFidget == i && !p.lastAlt && n != 1)) continue;
      if (k == int32_t(r)) {
        pick = i;
        break;
      }
      k++;
    }
  } else {
    anim = altAnim;
    for (int32_t i = 0, k = 0; i < 8; i++) {
      if (!alt[i] || (p.lastFidget == i && p.lastAlt)) continue;
      if (k == int32_t(r) - nBase) {
        pick = i;
        break;
      }
      k++;
    }
  }
  if (pick == -1) {
    p.fidgets = 0;
    return false;
  }
  p.lastFidget = pick;
  p.lastAlt = anim == altAnim;
  env.SetGraphVar(0x6db5aa73, env.GlobalTag(0x22 + pick));
  const int32_t h = int32_t(env.Request(anim, -1.0f));
  const bool ok = h > 0;
  if (!ok) anim = p.playing;
  p.fidgets = ok;
  p.playing = anim;
  if (!p.played && !ok) return false;
  p.played = 1;
  if (ok) env.SetPlaying(anim);
  return p.fidgets;
}

void IdleProcTick(IdleProc& p, float dt, IdleProcEnv& env) {
  env.MoverHold();
  bool done = false;
  if (Runs(p.timer118, dt)) {
    p.timer118 = float(sf(p.timer118) - dt);
  } else {
    done = true;
    p.timer118 = 0.0f;
  }
  p.timerDone |= done;
  if (p.fidgets && !env.Busy2b8()) {
    if (Runs(p.fidgetTimer, dt)) {
      p.fidgetTimer = float(sf(p.fidgetTimer) - dt);
    } else {
      p.fidgetTimer = 0.0f;
      if (!p.noFidget) {
        if (env.Lock60Has(0x2c)) {
          p.fidgets = 0;
        } else {
          float a, b;
          const bool global = env.Global9937b60();
          env.Vf29(&a, &b, nullptr, nullptr);
          bool next = global;
          if (!global) {
            bool picked = false;
            if (p.combatFidgets && !env.CombatBusy() && p.timerDone && env.HasGraph()) {
              const int32_t i = env.FidgetIndex(kCombatFidget, p.combatFidget);
              if (i != -1) {
                uint32_t anim = kCombatFidget;
                if (env.CombatCombo()) {
                  env.GraphRestart();
                  anim = kComboFidget;
                }
                p.combatFidget = i;
                env.SetGraphVar(0x6db5aa73, env.GlobalTag(0x22 + i));
                const bool ok = int32_t(env.Request(anim, -1.0f)) > 0;
                p.fidgets = ok;
                p.played = p.played || ok;
                if (ok) {
                  p.playing = anim;
                  env.CombatPlayed();
                  picked = true;
                }
              } else {
                p.fidgets = 0;
              }
            }
            if (!picked) picked = IdleProcPickFidget(p, env);
            if (picked) p.mode = 2;
            next = picked;
          }
          if (next) p.fidgetTimer = RandomRange(a, b, env);
        }
      }
    }
  }
  if (p.mode == 0 && env.Vf25(p.mode) != env.Layer0Class()) env.Vf27(0.0f);
}

}  // namespace msm2::state
