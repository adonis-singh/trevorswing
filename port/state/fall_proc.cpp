// HeroStateFall processor per-frame updates (docs/re/swing-state-machine.md, "HeroStateFall processor").
#include <cstring>

#include "msm2/state_fall_proc.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
float Neg(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }
bool In24(uint32_t s) { return s == 2 || s == 4; }

constexpr float kRad2Deg = 0x1.ca5dcp+5f;  // 0x42652ee0
constexpr uint32_t kFallAnimA = 0x2eb2f752, kFallAnimB = 0xa62bc4f0;
constexpr uint32_t kRemove = 0xcf48f8a7, kLoop = 0x6db5aa73, kLandCurve = 0xd7b720c7;

// 0x12d2690: event 0xf1554854 with two floats.
void FallEvent2690(FallProcEnv& env) { env.Event({0xf1554854, 0, 1, 0.0f, 0.0f}, env.ActorHandle()); }

float StateDt(const FallProc& p, FallProcEnv& env) { return narrow(sd(env.FrameDt())).v * p.dtScale; }

}  // namespace

float JumpVf28(const FallProc& p) { return p.f3a8 > 0.0f ? fmin_sse(p.f3a8, p.timeToLand) : p.timeToLand; }

uint32_t FallVf40(FallProc& p, uint32_t hash, FallProcEnv& env) {
  if (hash) {
    p.b4d2 = hash != kFallAnimA;
    return hash;
  }
  uint32_t s = env.TrackerState(env.Lookup(p.trkHandle));
  if (In24(s)) return kFallAnimB;
  return s == 5 ? kFallAnimB : kFallAnimA;
}

uint32_t JumpVf40(FallProc& p, uint32_t hash, FallProcEnv& env) {
  constexpr uint32_t kHang = 0x2dd17594, kHandsWall = 0x21cab2dc, kHandsOff = 0x76f6a41f;
  if (!(p.flags474 & 0x20)) return hash;
  const FallMover& m = env.Mover();
  uint64_t comp = env.FindComponent(0xb1f3ec0);
  float wall = comp ? env.ComponentF60(comp) : 0.0f;
  const Mat4& x = env.Transform();
  bool facing = p.f418.z * x.r[2].z + p.f418.x * x.r[2].x > 0.0f;
  auto horizontal = [&] {
    float mx = fmax_sse(fabs_bits(p.f418.x), fabs_bits(p.f418.z));
    float i = 1.0f / mx;
    float sx = p.f418.x * i, sz = p.f418.z * i;
    return 0.0f < mx ? simd::sqrt_ss(sz * sz + sx * sx) * mx : 0.0f;
  };
  float dt = narrow(sd(env.FrameDt())).v;
  float hang = 0.0f;
  if (2.0f > m.f448 && p.vy / p.f3b8 > 0.1f && env.TimeInState() >= (p.type == 0x19 ? 0.2f : 0.0f)) {
    hang = p.f404 += dt;
  } else {
    p.f404 = 0.0f;
  }
  float hands = 0.0f;
  if ((p.flags474 & 8) && !(horizontal() > 1.0f) && facing && (!m.f461 || !(p.f418.y + 0.25f >= m.f448))) {
    hands = p.f408 += dt;
  } else {
    p.f408 = 0.0f;
  }
  if (!(narrow(sd(env.FrameNow())).v - p.f3e8 >= 0.1f)) return hash;
  bool handsOn = hands > 0.1f;
  if (hang > 0.1f) return kHang;
  if (hash == kHang && !(2.1f >= m.f448)) return handsOn ? kHandsWall : kHandsOff;
  if (handsOn) return kHandsWall;
  if (hash != kHandsWall || !(wall > 0.2f)) return hash;
  if (!(p.flags474 & 8) || !facing) return kHandsOff;
  return horizontal() > 1.0f ? kHandsOff : hash;
}

uint32_t AirTrickVf40(FallProc&, uint32_t, FallProcEnv&) { return 0; }

uint32_t MeleeAirVf40(FallProc& p, uint32_t, FallProcEnv&) {
  uint32_t h;
  std::memcpy(&h, reinterpret_cast<const uint8_t*>(&p) + 0x4dc, 4);
  return h;
}

void FallLean(FallProc& p, float dt, FallProcEnv& env) {
  float vx = p.vel.x, vz = p.vel.z;
  float m = fmax_sse(fabs_bits(vx), fabs_bits(vz));
  float i = 1.0f / m;
  float sx = vx * i, sz = vz * i;
  float h = 0.0f < m ? simd::sqrt_ss(sz * sz + sx * sx) * m : 0.0f;
  float a = Atan2(p.vel.y, h);
  float k = fmin_sse(fmax_sse(a * F(0xbf5189f1), 0.0f), 1.0f);
  float tgt = k * 0.75f + 0.25f;
  float cur = p.f4cc;
  if (!(cur < 1e30f || cur > 1e30f)) {
    cur = p.b4d2 ? env.AnimGetVar(0x9d1aea3d) : tgt;
    p.f4cc = cur;
  }
  float r = MoveTowards(cur, tgt, 5.0f, dt);
  p.f4cc = r;
  env.AnimSetVar(0x9d1aea3d, r);
}

void FallAnimSelect(FallProc& p, bool force, int32_t state, FallProcEnv& env) {
  uint64_t trk = env.Lookup(p.trkHandle);
  bool landing = env.TrackerState(trk) == 2 || env.TrackerState(trk) == 4 || state == 2;
  if (p.b4d4) {
    uint32_t h = env.Anim28ce180(p.anim4ac, false);
    if (const FallAnimInstance* e = env.Instance(h)) {
      float a = env.Anim3257000(e, 0x88004466);
      float b = env.Anim3257000(e, 0x85074850);
      p.b4d3 = b > 0.0f;
      p.f4b8 = fmax_sse(a, 0.0f);
    }
    env.Anim28cc150(h);
    p.b4d4 = 0;
  }
  uint32_t pick = env.TrackerFcc0(trk) ? 0x5a0b44b1 : 0xf7d9c7f9;
  if (trk && env.TrackerF70(trk) && env.TrackerB80(trk)) pick = 0xaeed5231;
  uint32_t anim = p.anim4ac ? p.anim4ac : pick;
  if (landing && !(p.f3a8 >= 3.0f) && !(p.f3a8 >= p.timeToLand) && env.TmLandCheck()) anim = 0xa87284b2;
  if (p.landAnim == anim && !force) return;
  uint32_t h = env.Anim28ce180(anim, false);
  float end = 1e30f;
  if (const FallAnimInstance* e = env.Instance(h)) {
    if (state != -1) {
      uint32_t v = env.TrackerFda0(trk, (uint32_t)state);
      env.AnimSetState(e, (e->flags & 0x2000000) || e->f36c, kRemove, v);
    }
    float a = env.Anim3257000(e, 0xa2db0e32);
    float t;
    if (!(a >= 0.0f) && p.f3c4 > 0.0f) {
      t = p.f3c4;
    } else {
      p.f4bc = a;
      t = a >= 0.0f ? a : p.b4d3 ? 0.05f : e->f400;
    }
    p.f4bc = t;
    float c = env.Anim3257000(e, 0x4b4fc056);
    p.f4c0 = c;
    end = c < 0.0f ? end : c;
  } else {
    anim = 0;
    p.f4bc = 0.0f;
  }
  p.f4c0 = end;
  p.landAnim = anim;
  env.Anim28cc150(h);
}

void FallVf29(FallProc& p, float dt, FallProcEnv& env) {
  p.t4a4 = dt + p.t4a4;
  bool land = p.b4d1 || env.Landing();
  float minT = land ? 0.0f : 0.5f;
  float lead = land ? 0.5f : 1.25f;
  uint64_t trk = env.Lookup(p.trkHandle);
  uint32_t st = env.TrackerState(trk);
  uint8_t t76c = env.TrackerByte76c(trk);
  float ttl = p.timeToLand;
  if (env.TmLandCheck() || !In24(st)) {
    if (p.f3a8 > 0.0f) ttl = fmin_sse(p.f3a8, p.f370 <= 0.7f ? 1000.0f : p.timeToLand);
  }
  ttl = p.f370 < 0.3f ? 1000.0f : ttl;
  float lim = ttl;
  if (p.h4a0 != 0)
    if (uint64_t c = env.Lookup(p.h4a0)) lim = env.Faa920(c) + ttl;

  if (p.b4d9) {
    const FallAnimInstance* e = env.Instance(env.LayerHandle());
    uint32_t cur = e->hash;
    if (cur == 0xbaa0f168 || cur == 0x8c30e62c || cur == 0x763fdb4f) {
      if (env.AnimNearEnd(0.1f)) {
        p.trkState4a8 = (int32_t)st;
        p.b4d9 = 0;
      }
    } else {
      float x = p.msgDir.x, y = p.msgDir.y, z = p.msgDir.z;
      float q = (x * x + y * y) + z * z;
      uint32_t anim = 0xbaa0f168;
      if (q >= 0.01f) {
        const Mat4& m = env.Transform();
        float s = env.TransformScale();
        float k = s > 0.0f ? 1.0f / s : 0.0f;
        float sy = k * m.r[0].y, sz = k * m.r[0].z, sx = k * m.r[0].x;
        float d = (sx * x + sy * y) + sz * z;
        anim = d > 0.0f ? 0x8c30e62c : 0x763fdb4f;
      }
      uint32_t h = env.AnimRequest(anim, -1.0f);
      if (!env.Instance(h)) anim = p.anim450;
      p.anim450 = anim;
    }
  }

  auto tail = [&] {
    if (In24(st) && !p.b4d5) {
      FallEvent2690(env);
      p.b4d5 = 1;
    }
  };
  auto landed = [&](uint32_t anim, int32_t state) {
    p.t4a4 = 0.0f;
    p.trkState4a8 = state;
    uint32_t h = env.AnimRequest(anim, -1.0f);
    if (const FallAnimInstance* e = env.Instance(h)) {
      uint32_t out[3];
      if (uint32_t n = env.Anim3256bd0(e, kLandCurve, out)) p.f4c4 = __builtin_bit_cast(float, out[n - 1]);
      env.AnimIflag2(e, kRemove);
      p.anim450 = anim;
    }
    p.anim4ac = 0;
    FallAnimSelect(p, true, state, env);
    if (!p.b4d5 && In24((uint32_t)state)) {
      FallEvent2690(env);
      p.b4d5 = 1;
    }
    p.flags474 &= ~0x40;
    p.b4d0 = 0;
  };

  if (p.b4d0) {
    float t = env.AnimLocalTime();
    if (t > p.f4c0) {
      float d = env.AnimLocalDuration();
      float left = fmax_sse((d - t) + 0.1f, 0.5f);
      if (lim > left) {
        uint32_t anim = st == 2 ? kFallAnimB : kFallAnimA;
        uint32_t h = env.AnimRequest(anim, -1.0f);
        if (env.Instance(h)) {
          p.anim450 = anim;
          p.b4d0 = 0;
          p.flags474 &= ~0x40;
        }
      }
    }
    tail();
    FallLean(p, dt, env);
    return;
  }
  if (!(p.flags474 & 0x40) && env.AnimLocalTime() >= p.f4c8 && !(lim > p.f4bc - p.f4b8)) {
    env.TimeInState();
    p.b4d9 = 0;
    FallAnimSelect(p, false, -1, env);
    env.AnimSetVar(0x16753237, 1.0f);
    uint32_t h = env.AnimRequest(p.landAnim, -1.0f);
    if (const FallAnimInstance* e = env.Instance(h)) {
      p.anim450 = p.landAnim;
      env.Anim28ce660(p.f4b8);
      env.AnimIflag2(e, kRemove);
    }
    p.flags474 |= 0x40;
    p.b4d0 = 1;
    p.f4c8 = -1.0f;
    p.b4d2 = 0;
    tail();
    FallLean(p, dt, env);
    return;
  }
  if (p.trkState4a8 != -1) {
    if (env.AnimNearEnd(0.05f)) {
      uint32_t anim = FallVf40(p, 0, env);
      uint32_t h = env.AnimRequest(anim, -1.0f);
      if (env.Instance(h)) p.anim450 = anim;
      env.TrackerSetState(trk, p.trkState4a8, 0, false);
      p.trkState4a8 = -1;
      p.flags474 &= ~0x40;
    }
    tail();
    FallLean(p, dt, env);
    return;
  }
  if (p.b4d2) {
    if ((p.flags474 & 0x40) && !land) {
      tail();
    } else if (env.AnimNearEnd(0.05f)) {
      uint32_t anim = FallVf40(p, 0, env);
      uint32_t h = env.AnimRequest(anim, -1.0f);
      if (env.Instance(h)) {
        p.b4d2 = 0;
        p.f4c8 = -1.0f;
        p.anim450 = anim;
        p.flags474 &= ~0x40;
      }
      tail();
    } else if (!land) {
      tail();
    } else if (In24(st)) {
      tail();
    } else if (!(dt + lead >= p.timeToLand)) {
      p.b4d2 = 0;
    }
    FallLean(p, dt, env);
    return;
  }
  if (minT >= p.t4a4 || (!land && (0.75f >= p.fallTime || !(env.TimeInState() > 1.0f)))) {
    tail();
    FallLean(p, dt, env);
    return;
  }
  if (!(t76c & 0x40)) {
    constexpr uint32_t kLandB = 0x5601bf52;
    if (!p.b4d8 && p.b4d1 && (st == 4 || st == 5)) {
      uint32_t h = env.AnimRequest(kLandB, -1.0f);
      if (const FallAnimInstance* e = env.Instance(h)) {
        uint32_t out[3];
        if (uint32_t n = env.Anim3256bd0(e, kLandCurve, out)) p.f4c4 = __builtin_bit_cast(float, out[n - 1]);
        env.AnimIflag2(e, kRemove);
        env.AnimIflag2(e, kLoop);
        FallEvent2690(env);
        p.flags474 &= ~0x40;
        p.b4d5 = 1;
        p.trkState4a8 = (int32_t)st;
        p.b4d8 = 1;
        p.b4d0 = 0;
        p.anim450 = kLandB;
      }
    }
    if (st - 2 > 3 || st == 3) {
      int32_t state = (int32_t)st;
      bool go = true;
      if (!p.b4d7 && !(lead >= p.timeToLand)) {
        if (env.AbilityLocked(7)) {
          p.b4d7 = 1;
          go = p.b4d0 && !(0.3f > p.timeToLand);
        } else {
          state = 2;
          go = !p.b4d0 || !(0.3f > p.timeToLand);
        }
      } else {
        go = p.b4d0 && !(0.3f > p.timeToLand);
      }
      if (go) landed(p.anim4b0 ? p.anim4b0 : p.b4d1 ? kLandB : 0x3dca48fc, state);
    }
  }
  FallLean(p, dt, env);
}

void FallVf30(FallProc& p, float dt, FallProcEnv& env) {
  if (p.b4d9) {
    env.AnimSetRate(1.5f);
    return;
  }
  if (!p.b4d0 && !(p.flags474 & 0x40)) {
    if (!p.b4d1) {
      env.AnimSetRate(1.0f);
      return;
    }
    uint32_t s = (uint32_t)p.trkState4a8;
    if (s - 2 > 3 || s == 3) return;
    float r = 1.0f;
    float t = env.AnimLocalTime();
    if (!(t >= p.f4c4)) {
      float span = p.timeToLand - p.f4bc * 0.66f;
      float x = span >= 0.001f ? (p.f4c4 - t) / span : 5.0f;
      r = fmin_sse(fmax_sse(x, 1.0f), 5.0f);
    }
    env.AnimSetRate(r);
    return;
  }
  float t = env.AnimLocalTime();
  float left = fmax_sse(p.f4bc - (t - dt), 0.001f);
  float ttl = p.timeToLand;
  if (p.f3a8 > 0.0f) ttl = fmin_sse(p.f3a8, ttl);
  float x = ttl >= 0.0001f ? left / ttl : 1.0f;
  float r = fmin_sse(fmax_sse(x, 0.25f), 3.0f);
  if (p.b4d0 && (p.f4c0 < 1e30f || p.f4c0 > 1e30f)) {
    float d = env.AnimLocalDuration();
    if ((d - t) + 0.5f < ttl) r = 1.0f;
  }
  env.AnimSetRate(r);
}

void JumpVf31(FallProc& p, float dt, FallGlobals& g, FallProcEnv& env) {
  if (g.noLean || p.leanAnim == 0) return;
  const FallAnimInstance* e = env.Instance(env.LayerHandle());
  uint64_t trk = env.CacheTracker();
  uint32_t st = env.TrackerState(trk);
  uint8_t fl = env.TrackerFlag(trk);
  bool changed = p.trkState460 != -1 && ((int32_t)st != p.trkState460 || fl != p.trkFlag464);
  if (!e || e->hash != p.leanAnim || changed) {
    if (e) env.AnimRestart(e->slot);
    uint32_t h = env.AnimRequest(p.leanAnim, -1.0f);
    e = env.Instance(h);
    if (e) {
      env.AnimIflag2(e, kRemove);
      env.AnimIflag2(e, kLoop);
    }
    if (p.headAim && g.headAim) env.AnimRequest(p.headAim, -1.0f);
    p.trkState460 = (int32_t)st;
    p.trkFlag464 = fl;
    if (!e) return;
  }
  if (env.AnimLocalTime() >= p.leanStart) p.leanBlend = fmin_sse(dt * p.leanRate + p.leanBlend, 1.0f);
  // vf44 (+0x160) is 0x12de770 (false) for HeroStateFall.
  const Mat4& m = env.Transform();
  Vec3 f = {m.r[2].x, m.r[2].y, m.r[2].z};
  Vec3 v = env.Mover().f680;
  float ang = AngleBetweenXZ(f, v);
  float s = ((v.z * f.y - v.y * f.z) * m.r[1].x + (v.x * f.z - v.z * f.x) * m.r[1].y) + (v.y * f.x - v.x * f.y) * m.r[1].z;
  float deg = (0.0f < s ? kRad2Deg : Neg(kRad2Deg)) * ang;
  float a = fabs_bits(deg);
  bool inner = a < fabs_bits(p.lean);
  float c1 = inner ? -15.0f : -2.5f;
  float c2 = inner ? -50.0f : -100.0f;
  float k;
  if (!(a >= 30.0f))
    k = crt_powf(Ramp(a, 5.0f, 30.0f), 0.85f) * 0.4f;
  else
    k = crt_powf(Ramp(a, 30.0f, 75.0f), 1.2f) * 0.6f + 0.4f;
  k = fmin_sse(fmax_sse(k, 0.0001f), 0.9999f);
  float tgt = 0.0f <= deg ? k : Neg(k);
  float w = tgt * p.leanBlend;
  float sdt = StateDt(p, env);
  p.lean = SpringStep(p.lean, (w + 1.0f) * 0.5f, &p.leanVel, c1, c2, 8.0f, sdt);
  g.leanVel = p.leanVel;
  env.AnimSetVar(0xf8d44865, p.lean);
}

void JumpVf33(FallProc& p, const FallGlobals& g, FallProcEnv& env) {
  uint64_t c = env.SoundSource();
  if (!c) return;
  env.SoundParam(c, g.soundId[0], p.vy);
  env.SoundParam(c, g.soundId[1], p.fallTime);
  env.SoundParam(c, g.soundId[2], p.fallDist);
  env.SoundParam(c, g.soundId[3], JumpVf28(p));
}

void JumpVf34(FallProc& p, FallProcEnv& env) {
  if (!(p.flags474 & 8)) return;
  const Mat4& m = env.Transform();
  Vec3 v = {p.f418.x, 0.0f, p.f418.z};
  if (!(m.r[2].x * v.x + m.r[2].z * v.z > 0.0f)) return;
  float a = AngleBetweenUnnorm(v, {m.r[2].x, m.r[2].y, m.r[2].z});
  float side = (m.r[0].x * v.x + m.r[0].y * v.y) + m.r[0].z * v.z;
  float x = side < 0.0f ? Neg(a) : a;
  env.AnimSetVar(0x1f45b9f2, fmin_sse(fmax_sse(x * F(0x3f22f983), -1.0f), 1.0f));
}

void JumpVf35(FallProc& p, float timeInPhase, webline::StateLineCalls& c, JumpFarEnd& far) {
  const float t = timeInPhase;
  if (p.webTimer1 >= 0.0f && t >= p.webTimer1) {
    const uint64_t cfg = int32_t(p.webCfg >> 32) < 0 ? c.RopeAsset(p.webCfg) : 0;
    uint32_t line = 0;  // MSM2 passes an uninitialised stack slot
    if (c.Acquire(&line, 1, 1, cfg, 0, 0)) {
      Vec3 at;
      uint32_t entity = 0;
      far.FarEnd(&at, &entity);
      c.FarEntity(line, entity, at, false);
      c.DropTogether(0, line, 0.5f);
      p.webTimer1 = -1.0f;
    }
  }
  if (p.webTimer2 >= 0.0f && t >= p.webTimer2) {
    c.ReleaseDelayed();
    p.webTimer2 = -1.0f;
  }
}

Vec3 JumpFarEndPoint(const Mat4& actor) {
  const Vec4* r = actor.r;
  return {(r[1].x * 20.0f + r[3].x) + r[2].x * 5.0f, (r[1].y * 20.0f + r[3].y) + r[2].y * 5.0f,
          (r[1].z * 20.0f + r[3].z) + r[2].z * 5.0f};
}

void JumpBaseVf21(FallProc& p, float vy, bool force, FallGlobals& g, FallProcEnv& env) {
  if (p.landSent) return;
  FallMover& m = env.Mover();
  float a = fabs_bits(m.f440), b = m.f444;
  bool air = m.f460 && !(b > g.groundEps) && !(vy >= 0.0f);
  if (!air && !force) return;
  uint32_t type = 3;
  if (!force) {
    float d = a - b;
    if (!(d > 0.1f))
      type = 0;
    else if (!(d > 0.3f))
      type = 1;
    else if (!(d > 0.7f))
      type = 2;
    else
      type = !(vy >= -12.0f) ? 3 : 2;
  }
  if (uint64_t o = env.Cache320()) env.LandType(o, type, m.f424);
  p.landSent = 1;
}

void JumpVf47(FallProc& p, FallProcEnv& env) {
  Vec3 pos = {env.Transform().r[3].x, env.Transform().r[3].y, env.Transform().r[3].z};
  p.dir = env.PlatformDir(env.Platform(), pos, p.dir);
}

void FallUpdateA(FallProc& p, float dt, FallGlobals& g, FallProcEnv& env) {
  const FallAnimInstance* e = env.Instance(env.LayerHandle());
  FallMover& m = env.Mover();
  const Mat4& x = env.Transform();
  p.peakY = fmax_sse(x.r[3].y, p.peakY);
  bool rising = !(0.0f >= p.vy);
  p.fallTime = rising ? 0.0f : dt + p.fallTime;
  if ((p.flags474 & 1) && !rising && !(p.flags474 & 0x80)) {
    m.flags77c &= ~0x80u;
    p.flags474 &= ~1;
  }
  Vec3 pos = {x.r[3].x, x.r[3].y + 0.05f, x.r[3].z};
  Vec3 v = p.vel;
  float rem = 1e30f;
  if (e && 0.0001f >= p.f3b8) rem = e->f400 - e->f400 * e->f3f4;
  if (m.onGround) {
    Vec3 n = m.groundNormal;
    float d = (n.y * v.y + v.x * n.x) + n.z * v.z;
    v = {v.x - d * n.x, v.y - n.y * d, v.z - n.z * d};
  }
  env.PredictLanding(p, pos, v, Neg(p.f3b8), rem);
  p.fallDist = fmax_sse(env.Transform().r[3].y - p.landPoint.y, 0.0f);
  if (!rising) {
    if (!(p.flags474 & 4) && 0.5f > p.timeToLand && !(p.flags474 & 0x80)) {
      if (uint8_t* ev = env.Event({0x6bf1eef2, 1, 0, 0.0f, 0.0f}, env.ActorHandle())) {
        __builtin_memcpy(ev + 0x138, &p.fallDist, 4);
        uint64_t f;
        __builtin_memcpy(&f, ev + 8, 8);
        f |= 0x200;
        __builtin_memcpy(ev + 8, &f, 8);
        __builtin_memcpy(&f, ev + 0x18, 8);
        f |= 0x200;
        __builtin_memcpy(ev + 0x18, &f, 8);
        p.flags474 |= 4;
      }
    }
    m.flags77c |= 0x10000000u;
  }
  FallVf29(p, dt, env);
  JumpVf31(p, dt, g, env);
  FallVf30(p, dt, env);
  JumpVf33(p, g, env);
  if (p.cfg478 && !(p.flags475 & 0x10)) {
    const float* c = env.Cfg478();
    if (!(c[0] > p.fallTime) && !(c[1] > p.fallDist)) {
      env.Event({0x41cf6cbf, 1, 0, 0.0f, 0.0f}, env.ActorHandle());
      p.flags475 |= 0x10;
    }
  }
  JumpBaseVf21(p, p.vy, false, g, env);
  JumpVf34(p, env);
  JumpVf35(p, env.TimeInPhase(), env.Lines(), env);
  if (!(p.procFlags & 8)) {
    bool set = p.type == 2;
    if (!set) {
      float t = env.TimeInState() >= 0.1f ? JumpVf28(p) : 0.0f;
      set = (p.type == 1 && t > 1.5f) || ((p.type == 0xb || p.type == 0xc) && t > 1.0f);
    }
    if (set) p.procFlags |= 8;
  }
  float ph = env.TimeInPhase();
  p.flags474 = (p.flags474 & 0x7f) | (!(ph >= p.phaseLimit) ? 0x80 : 0);
}

void FallUpdateB(FallProc& p, FallProcEnv& env) {
  if (p.flags475 & 2) {
    env.PlatformRelease(env.Platform());
    p.flags475 &= ~2;
  }
  JumpVf47(p, env);
}

}  // namespace msm2::state
