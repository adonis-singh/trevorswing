// HeroStateJumpLocal vf41 0x12eb300: air motion (docs/re/swing-state-machine.md, "Air motion vf41 0x12eb300").
#include "msm2/state_air_motion.h"
#include "msm2/state_air_dodge.h"
#include "msm2/state_air_fire.h"
#include "msm2/state_air_hit_react.h"
#include "msm2/state_jump_dodge.h"
#include "msm2/state_melee_air.h"

namespace msm2::state {
namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
Vec3 V(sf x, sf y, sf z) { return {float(x), float(y), float(z)}; }
Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }
// ucomiss + jne: equal or unordered.
bool ZeroOrNan(float x) { return !(x < 0.0f) && !(x > 0.0f); }

struct Ctx {
  AirMotionDriver& d;
  bool fall;
  const Mat4& xf;
  AirMotionGlobals& g;
  AirMotionEnv& env;
  OverLedgeTail* ol;    // HeroStateJumpOverLedgeLocal / WallRunTopCrestLocal: vf56/vf57 overrides
  AirCrestCalls* crest;
  DodgeTail* dodge;     // HeroStateTraversalDodgeLocal: vf46/vf49/vf56/vf60 overrides
  TraversalDodgeCalls* dc;
  AirDodgeTail* ad = nullptr;  // HeroStateAirDodgeLocal: vf22/vf52/vf56/vf57/vf60 overrides
  AirDodgeMotionCalls* adc = nullptr;
  JumpDodgeTail* jd = nullptr;  // HeroStateJumpDodgeLocal: vf22/vf46/vf52/vf56/vf57/vf59/vf60/vf61 overrides
  JumpDodgeMotionCalls* jdc = nullptr;
  MeleeAirTail* ma = nullptr;  // HeroStateMeleeAirLocal: vf40/vf46/vf48/vf56/vf57/vf58 overrides
  MeleeAirMotionCalls* mac = nullptr;
  AirHitReactTail* ahr = nullptr;  // HeroStateAirHitReactLocal: vf56/vf57/vf58 overrides
  AirHitReactVf57Calls* ahrc = nullptr;
  AirFireLocal* af = nullptr;  // HeroStateAirFireLocal: the vf60 override 0x1221a60
  AirFireVf60Env* afc = nullptr;
  const AirFireGlobals* afg = nullptr;
};

template <class R, class Fn>
R Traced(Ctx& c, uint32_t rva, Fn fn) {
  c.env.Enter(rva);
  R r = fn();
  c.env.Leave(rva, &r, sizeof r);
  return r;
}

struct FacingFlag {
  Vec3 facing;
  bool flag;
};

// MoverStandard vf16 0x350f0e0 GetVelocity(out, sub).
Vec3 MoverVelocity(const AirMotionMover& m, bool sub) {
  sf k = sf(0.0f) < sf(m.dt) ? sf(1.0f) / m.dt : sf(0.0f);
  sf x = sf(m.pos.x) - m.prevPos.x, y = sf(m.pos.y) - m.prevPos.y, z = sf(m.pos.z) - m.prevPos.z;
  if (sub) {
    x = x - m.platDisp.x;
    y = y - m.platDisp.y;
    z = z - m.platDisp.z;
  }
  return V(x * k, y * k, z * k);
}

bool AnyAbove(const Vec3& v, sf e) {
  return fabs_bits(sf(v.x)) > e || fabs_bits(sf(v.y)) > e || fabs_bits(sf(v.z)) > e;
}

// vf46 0x12ed210: air control. The dodge's vf46 0x1388960 returns false.
bool Vf46Base(Ctx& c) {
  return Traced<bool>(c, 0x12ed210, [&] {
    const AirCfg& k = c.env.Cfg();
    return sf(c.g.airTime) >= sf(k.controlTime) && sf(0.0f) >= sf(c.d.f284);
  });
}
bool Vf46(Ctx& c) {
  if (c.dodge) return Traced<bool>(c, 0x1388960, [] { return false; });
  if (c.ma) {
    return Traced<bool>(c, 0x1245220, [&] {
      return sf(c.mac->TimeInPhase()) >= sf(c.ma->controlTime) && Vf46Base(c);
    });
  }
  if (c.jd) return Traced<bool>(c, 0x12e31a0, [&] { return JumpDodgeVf46(*c.jd, [&] { return Vf46Base(c); }); });
  return Vf46Base(c);
}

// vf58 0x12ee9f0: keep the facing of +0x144.
bool Vf58(Ctx& c) {
  if (c.ma) return Traced<bool>(c, 0x1245f20, [] { return false; });
  if (c.ahr) return Traced<bool>(c, 0x12c1e40, [&] { return AirHitReactVf58(c.d); });
  return Traced<bool>(c, 0x12ee9f0, [&] { return !Vf46(c) || AnyAbove(c.d.f198, 1e-4f); });
}

// 0x12efda0.
bool Fn12efda0(Ctx& c) {
  return Traced<bool>(c, 0x12efda0, [&] {
    if (c.d.f375) return false;
    if (!c.env.TmAssist()) return false;
    if (sf(-1.0f) >= sf(c.d.f2a4)) return true;
    const AirEntity* e = c.env.Entity();
    sf v = e ? sf(e->f400) * e->f3f4 : sf(-1e30f);
    return v - 0.2f >= sf(c.d.f2a4);
  });
}

// vf49 0x12ed340 and HeroStateFallLocal vf49 0x12d36b0: platform displacement.
Vec3 Vf49Base(Ctx& c) {
  return Traced<Vec3>(c, 0x12ed340, [&] {
    Vec3 v = c.env.MoverDisp();
    Quat q = c.env.PlatformRot();
    return Rotate(v, q);
  });
}
Vec3 Vf49(Ctx& c) {
  if (c.dodge) {
    return Traced<Vec3>(c, 0x13885d0, [&] {
      Vec3 r = Vf49Base(c);
      const Vec3& v = c.dodge->vel;
      return V(sf(r.x) - v.x, sf(r.y) - v.y, sf(r.z) - v.z);
    });
  }
  if (!c.fall) return Vf49Base(c);
  return Traced<Vec3>(c, 0x12d36b0, [&] {
    Vec3 t = Vf49Base(c);
    return c.d.fall3aa ? Norm(t) : t;
  });
}

// vf40 0x12eb0e0: extra velocity decay.
void Vf40(Ctx& c, float dt) {
  if (c.ma) {
    c.env.Enter(0x12451a0);
    const bool own = MeleeAirVf40(c.d, *c.ma, dt);
    c.env.Leave(0x12451a0, nullptr, 0);
    if (own) return;
  }
  c.env.Enter(0x12eb0e0);
  AirMotionDriver& d = c.d;
  Vec3 v = d.vel;
  if (sf(Len(v)) > sf(0.001f) && c.env.Mover().contact) {
    const Vec3& n = c.env.Mover().normal;
    sf dd = (sf(v.y) * n.y + sf(v.x) * n.x) + sf(v.z) * n.z;
    d.vel = V(sf(v.x) - sf(n.x) * dd, sf(v.y) - sf(n.y) * dd, sf(v.z) - sf(n.z) * dd);
  }
  d.velPrev = d.vel;
  d.vel = ExpLerpV(d.vel, {0.0f, 0.0f, 0.0f}, d.velDecay, dt);
  c.env.Leave(0x12eb0e0, nullptr, 0);
}

// vf24 0x12e9c30: held-jump lift.
void Vf24Body(Ctx& c, float dt) {
  AirMotionDriver& d = c.d;
  d.lift = 0.0f;
  d.liftGravity = 0.0f;
  d.liftTime = 0.0f;
  if (d.liftDone || d.f361) return;
  if (sf(-1e-4f) > sf(d.vy)) {
    d.liftDone = 1;
    return;
  }
  if (d.type > 0x3d || !((0x2001e00717000009ull >> d.type) & 1)) return;
  d.jumpHeld = c.env.JumpButton();
  if (!d.jumpHeld && !d.f370) {
    d.liftDone = 1;
    return;
  }
  const AirCfg& k = c.env.Cfg();
  sf x = d.liftClock, lim = k.liftDuration;
  d.lift = k.lift;
  d.liftGravity = k.liftGravity;
  sf t = x + dt;
  d.liftTime = float(fmax_sse(sf(dt) - fmax_sse(x - lim, sf(0.0f)), sf(0.0f)));
  d.liftClock = float(t);
  d.liftDone = t >= lim;
}
void Vf24(Ctx& c, float dt) {
  c.env.Enter(0x12e9c30);
  Vf24Body(c, dt);
  c.env.Leave(0x12e9c30, nullptr, 0);
}

// vf22 0x12e9b10: speed limits (a, b, c, d).
Speeds Vf22(Ctx& c, float dt) {
  if (c.ad) return Traced<Speeds>(c, 0x12bf5c0, [&] { return Speeds{c.d.f308, c.d.f308, c.d.f308, 1.0f}; });
  if (c.jd) return Traced<Speeds>(c, 0x12e2960, [&] { return JumpDodgeVf22(*c.jd, c.d.f308); });
  return Traced<Speeds>(c, 0x12e9b10, [&] {
    AirMotionDriver& d = c.d;
    const AirCfg2& k = c.env.Cfg2();
    sf v = fmax_sse(sf(k.f18), sf(d.accel));
    d.accel = float(v);
    if (v >= sf(k.lo)) {
      v = fmin_sse(v, sf(k.hi));
      d.accel = float(v);
    } else if (sf(c.g.airTime) > sf(k.t20)) {
      if (sf(k.rate) > sf(0.0f)) {
        sf x3 = k.rate;
        if (sf(k.accel) > sf(0.0f)) x3 = fmin_sse(sf(k.accel) * dt + d.accelRate, x3);
        v = fmin_sse(x3 * dt + v, sf(k.lo));
        d.accelRate = float(x3);
        d.accel = float(v);
      } else {
        v = k.lo;
        d.accel = k.lo;
      }
    }
    Speeds r;
    r.c = float(v);
    sf w = fmin_sse(sf(k.f08), sf(d.accel));
    r.b = float(w);
    r.a = float(fmin_sse(w * 0.25f, sf(0.25f)));
    r.d = k.f14;
    return r;
  });
}

// vf52 0x12ed4c0: target speed for the stick magnitude.
float Vf52(Ctx& c, const Vec3& dir, float mag, float a, float b, float cc, float dd) {
  if (c.ad) return Traced<float>(c, 0x12bf5f0, [&] { return c.d.f308; });
  if (c.jd) {
    return Traced<float>(c, 0x12e2a40, [&] {
      return JumpDodgeVf52(*c.jd, dir, mag, a, b, cc, [&] { return Vf49(c); }, *c.jdc);
    });
  }
  return Traced<float>(c, 0x12ed4c0, [&] {
    if (!(sf(mag) > sf(c.g.stickMin))) return 0.0f;
    if (!(sf(mag) >= sf(dd))) return float(Sat(sf(mag) / dd) * (sf(b) - a) + a);
    sf t = sf(dd) >= sf(1.0f) ? sf(1.0f) : (sf(mag) - dd) / (sf(1.0f) - dd);
    return float(Sat(t) * (sf(cc) - b) + b);
  });
}

// vf53 0x12ed550: horizontal speed toward spd. *out = the result.
float Vf53(Ctx& c, const Vec3& dir, float mag, float spd, const Vec3& disp, float dt, float* out) {
  return Traced<float>(c, 0x12ed550, [&] {
    AirMotionDriver& d = c.d;
    if (!d.f363 || !(sf(1e-4f) >= sf(d.boostTime)) || d.f361 || !(sf(1e-4f) >= sf(d.f284))) {
      *out = d.speed;
      return d.speed;
    }
    const AirCfg3& k = c.env.Cfg3(c.env.Cfg());
    sf L = Len(disp);
    d.drag = k.drag;
    sf x6 = sf(crt_powf(Ramp(float(L), k.len0, k.len1), k.power)) * (sf(k.rate1) - k.rate0) + k.rate0;
    if (L > sf(k.len1)) x6 = (((x6 + x6) / (sf(k.len1) * k.len1)) * L) * (L * 0.5f);
    sf x7 = (sf(1.0f) - sf(c.env.TrackerSpeedScale()) * 0.8f) * x6;
    sf t2 = Ramp(c.g.airTime, k.blendT0, k.blendT1);
    sf a6 = fmax_sse((sf(k.c34) - x7) * t2 + x7, x7);
    sf a9 = fmax_sse((sf(k.c2c) - x7) * t2 + x7, x7);
    sf a10 = fmax_sse((sf(k.c30) - x7) * t2 + x7, a9);
    if (c.env.TmAssist() && (d.f375 || d.f376)) {
      a6 = x7;
      a9 = x7;
      a10 = fmin_sse(a10, x7);
    }
    sf res = a6;
    if (sf(mag) > sf(0.05f)) {
      Vec3 na = Norm(d.airVel);
      Vec3 nd = Norm(disp);
      sf d1 = (sf(dir.x) * nd.x + sf(dir.y) * nd.y) + sf(dir.z) * nd.z;
      sf d2 = (sf(dir.x) * na.x + sf(dir.y) * na.y) + sf(dir.z) * na.z;
      sf mn = fmin_sse(d1, d2);
      sf thr = fmax_sse(sf(k.dot0), sf(0.0f));
      if (mn > thr) {
        res = sf(Ramp(float(mn), float(thr), k.dot1)) * (x7 - a9) + a9;
      } else {
        res = sf(Ramp(float(mn), float(fmin_sse(sf(k.dotMin), sf(k.dot0))), k.dot0)) * (a9 - a10) + a10;
      }
    }
    sf t3 = Ramp(float(int64_t(c.env.SpeedStacks())), 1.0f, 3.0f);
    sf x11 = t3 >= sf(1e-4f) ? (t3 + 1.0f) * 3.0f : sf(0.0f);
    res = (sf(Ramp(c.g.airTime, k.scaleT0, k.scaleT1)) * (sf(1.0f) - k.scale0) + k.scale0) * (x11 + res);
    if (c.fall && d.fall3a9) res = 15.0f;  // HeroStateFallLocal vf54
    d.speed = float(fmin_sse(sf(d.speed), L));
    sf v = fmax_sse(sf(MoveTowards(d.speed, spd, float(res), dt)), sf(spd));
    d.speed = float(v);
    *out = float(v);
    return float(v);
  });
}

// vf61 0x12eee70: turn base toward v.
Vec3 Vf61(Ctx& c, const Vec3& base, const Vec3& v, float dt, float mag, float cp) {
  if (c.jd) {
    return Traced<Vec3>(c, 0x12e31c0,
                        [&] { return JumpDodgeVf61(*c.jd, base, v, dt, mag, cp, c.env.TimeInState()); });
  }
  return Traced<Vec3>(c, 0x12eee70, [&] {
    AirMotionDriver& d = c.d;
    sf x8 = 0.0f;
    if (sf(mag) > sf(0.1f) && fmin_sse(Len_MaxYZX(v), Len_MaxYZX(base)) > sf(0.1f)) {
      XZ b = NormXZ_MaxZ0X(base.x, base.z), w = NormXZ_MaxZ0X(v.x, v.z);
      x8 = b.z * w.z + w.x * b.x < sf(-0.5f) ? sf(mag) : sf(0.0f);
    }
    const AirCfg& k = c.env.Cfg();
    sf t = Ramp(c.g.airTime, k.turnT0, k.turnT1);
    sf x6 = ((sf(1.0f) - t) * x8 + t) * (sf(k.turn1) - k.turn0) + k.turn0;
    sf k1 = fmax_sse(Sat(sf(d.stickTime) * F(0x4041f07c)), sf(0.2f));
    sf x1 = (Sat(sf(mag) * F(0x3faaaaab)) * 0.75f + 0.25f) * k1;
    if (c.fall && d.fall3a8) x1 = x1 * 0.5f;  // HeroStateFallLocal vf55
    Vec3 r = MoveTowardsV(base, v, float(x6 * x1 + x8), dt);
    return SetLen(r, float(fmin_sse(sf(Len(r)), sf(cp))));
  });
}

// vf62 0x12ef300: turn toward dir at a limited angular rate.
Vec3 Vf62(Ctx& c, const Vec3& dir, const Vec3& disp, float mag, float spd, float cp, float dt) {
  return Traced<Vec3>(c, 0x12ef300, [&] {
    AirMotionDriver& d = c.d;
    const AirCfg& k = c.env.Cfg();
    sf x9 = (sf(k.turn1) - k.turn0) * Ramp(c.g.airTime, k.turnT0, k.turnT1) + k.turn0;
    sf x8 = fmax_sse(Sat(sf(d.stickTime) * F(0x4041f07c)), sf(0.2f));
    sf x6 = Sat(sf(mag) * F(0x3faaaaab));
    sf hl = LenXZ_MaxXZ(disp.x, disp.z);
    sf rate = ((x6 * 0.75f + 0.25f) * x8) * x9;
    sf sp = fmin_sse(sf(MoveTowards(float(hl), spd, float(rate), dt)), sf(cp));
    Vec3 fwd = Row(c.xf, 2);
    if (hl > sf(0.1f)) {
      XZ n = NormXZ_MaxZ0X(disp.x, disp.z);
      fwd = V(n.x, 0.0f, n.z);
    }
    Vec3 dd = dir;
    if (!((sf(dd.x) * fwd.x + sf(dd.y) * fwd.y) + sf(dd.z) * fwd.z >= sf(-0.7f))) dd = fwd;
    sf kk = Sat((sf(c.env.TmTurnScale()) - 0.5f) * F(0x3f2aaaab));
    sf ang = sf(AngleBetween(fwd, dd)) * F(0x42652ee0);
    sf lim = ((Sat((ang - 30.0f) * F(0x3c360b61)) * 15.0f + 10.0f) * dt) * kk;
    Vec3 res = dd;
    if (ang >= lim) {
      Vec3 axis = Norm(V(sf(dd.z) * fwd.y - sf(fwd.z) * dd.y, sf(fwd.z) * dd.x - sf(dd.z) * fwd.x,
                         sf(dd.y) * fwd.x - sf(fwd.y) * dd.x));
      res = Rotate(fwd, AxisAngle(axis, float(lim * F(0x3c8efa35))));
    }
    return res * float(sp);
  });
}

// vf60 0x12eea60: gravity, lift, drag and the ceiling on fin.y.
Vec3 Vf60Base(Ctx& c, Vec3 fin, float dt) {
  return Traced<Vec3>(c, 0x12eea60, [&] {
    AirMotionDriver& d = c.d;
    const AirMotionMover& m = c.env.Mover();
    sf posY = c.xf.r[3].y;
    sf ceil = -1e30f;
    if (!c.env.TmNoCeiling() && m.ceiling) ceil = sf(m.ceilY) - c.g.ceilMargin;
    sf vy = d.vy;
    if (m.contact && vy > sf(0.0f) && d.f363) {
      sf k = sf(0.0f) < sf(m.dt) ? sf(1.0f) / m.dt : sf(0.0f);
      sf mx = (sf(m.pos.x) - m.prevPos.x) - m.platDisp.x;
      sf my = (sf(m.pos.y) - m.prevPos.y) - m.platDisp.y;
      sf mz = (sf(m.pos.z) - m.prevPos.z) - m.platDisp.z;
      sf ux = m.up.x, uy = m.up.y, uz = m.up.z;
      sf q = (ux * ux + uy * uy) + uz * uz;
      sf num = ((my * k) * uy + (mx * k) * ux) + (mz * k) * uz;
      sf py = fabs_bits((sf(1e-15f) < fabs_bits(q) ? num / q : sf(0.0f)) * uy);
      sf avy = fabs_bits(vy);
      if (!(py >= fmax_sse(avy - 0.5f, sf(0.0f)))) {
        sf x6 = avy >= sf(0.001f) ? sf(1.0f) - Sat((py / avy - 0.25f) * F(0x3fc4ec4f)) : sf(1.0f);
        sf e = crt_expf(float((sf(-3.0f) - x6 * 9.0f) * dt));
        d.liftClock = float(x6 * dt + d.liftClock);
        d.lift = float(e * d.lift);
        d.vy = float(vy * e);
      }
    }
    sf lt = d.liftTime;
    sf x4 = lt * d.liftGravity;
    sf x15 = lt * d.lift;
    sf x11 = ((sf(1.0f) - Sat(lt / dt)) + 1.0f) * 0.5f;
    sf g0 = d.gravity;
    sf x3 = g0 + x4;
    if (d.f374) x3 = x3 + sf(dt) * 35.0f;
    sf x7 = ((x3 - g0) * x11 + g0) * dt;
    d.gravityTarget = float(x4 + d.gravityTarget);
    d.gravity = float(x3);
    sf term = c.env.Terminal();
    d.terminal = float(term);
    sf nterm = -term;
    sf v6 = d.vy;
    sf x5 = (v6 - x7) + x15;
    sf dr = (x5 * x5) * (sf(d.drag) * -0.5f);
    if (!(sf(0.0f) <= x5)) dr = -dr;
    sf newVy = fmax_sse(dr * dt + x5, nterm);
    sf dy = fmax_sse((v6 - x7 * 0.5f) + x11 * x15, nterm) * dt;
    if (!((posY + fin.y) + dy >= ceil)) dy = ceil - posY;
    fin.y = float(sf(fin.y) + dy);
    d.vy = float(newVy);
    return fin;
  });
}

// HeroStateFallLocal vf60 0x12d34a0: vertical override. The traversal and air dodges' vf60 (0x13888e0, 0x12bf730)
// clamp the base result to the floor.
Vec3 Vf60(Ctx& c, Vec3 fin, float dt) {
  if (c.af) {
    // vf60 0x1221a60: its step row around the Jump gravity 0x12eea60, which it calls as the vf60 slot's base.
    struct Env final : AirFireVf60Env {
      Ctx& c;
      explicit Env(Ctx& x) : c(x) {}
      bool Cache0xb0(uint32_t a) override { return c.afc->Cache0xb0(a); }
      float ActorTimeScale() override { return c.afc->ActorTimeScale(); }
      float JumpGravity() override { return c.afc->JumpGravity(); }
      void BaseGravity(Vec3* f, float step) override { *f = Vf60Base(c, *f, step); }
    } env(c);
    return Traced<Vec3>(c, 0x1221a60, [&] {
      AirFireVf60(*c.af, &fin, dt, *c.afg, env);
      return fin;
    });
  }
  if (c.dodge || c.ad) {
    return Traced<Vec3>(c, c.dodge ? 0x13888e0 : 0x12bf730, [&] {
      Vec3 r = Vf60Base(c, fin, dt);
      sf y0 = r.y;
      r = c.dodge ? c.dc->FloorClamp(r) : c.adc->FloorClamp(r);
      if (sf(0.0f) > sf(c.d.vy) && !(y0 >= sf(0.0f)) && ZeroOrNan(r.y)) c.d.vy = float(F(0xb8d1b717));
      return r;
    });
  }
  if (c.jd) {
    return Traced<Vec3>(c, 0x12e2da0, [&] {
      return JumpDodgeVf60(c.d, *c.jd, dt, [&] { return Vf60Base(c, fin, dt); }, *c.jdc);
    });
  }
  if (!c.fall) return Vf60Base(c, fin, dt);
  return Traced<Vec3>(c, 0x12d34a0, [&] {
    AirMotionDriver& d = c.d;
    Vec3 r = Vf60Base(c, fin, dt);
    if (d.f374 || !d.fall3bc || !c.env.HasVertical(d.fall3bc)) return r;
    float h = 0.0f;
    if (!c.env.Vertical(d.gravity, d.vy, dt, &h)) return r;
    r.y = h;
    if (sf(dt) > sf(0.0f)) d.vy = float(sf(h) / dt);
    return r;
  });
}

// vf56 0x12ed990: this frame's displacement.
Vec3 Vf56Base(Ctx& c, const Vec3& dir, float mag, const Vec3& disp, float spd, float cp, float dt) {
  return Traced<Vec3>(c, 0x12ed990, [&] {
    AirMotionDriver& d = c.d;
    c.env.Touch107ddd0();
    Vec3 tv = SetLen(dir, spd);
    Vec3 base = {disp.x, 0.0f, disp.z};
    if (d.f361) {
      if (d.f371) {
        RootMotion rm = c.env.Root();
        const Mat4& R = c.xf;
        sf x = rm.disp.x, y = rm.disp.y, z = rm.disp.z;
        return V((y * R.r[1].x + x * R.r[0].x) + (z * R.r[2].x + sf(dt) * d.vel.x),
                 (y * R.r[1].y + x * R.r[0].y) + (z * R.r[2].y + sf(dt) * d.vel.y),
                 (y * R.r[1].z + x * R.r[0].z) + (z * R.r[2].z + sf(dt) * d.vel.z));
      }
      if (d.type != 0x38) return V((sf(disp.x) + d.vel.x) * dt, sf(dt) * d.vel.y, (sf(disp.z) + d.vel.z) * dt);
    }
    if (!d.f363) {
      Vec3 v;
      if (c.env.TypeKeepsDir(d.type)) {
        v = SetLen(dir, cp);
      } else if (AnyAbove(d.f198, 1e-4f)) {
        v = SetLen(d.f198, d.f308);
      } else {
        v = SetLen(d.facing, d.f308);
      }
      d.airVel = v;
      tv = v;
      if (sf(d.boostTime) >= sf(1e-4f)) {
        Vec3 n = Norm(d.airVel);
        sf q = (sf(n.x) * n.x + sf(n.y) * n.y) + sf(n.z) * n.z;
        sf num = sf(n.z) * disp.z + sf(disp.x) * n.x;
        sf k = sf(1e-15f) < fabs_bits(q) ? num / q : sf(0.0f);
        Vec3 p = V(sf(n.x) * k, sf(n.y) * k, sf(n.z) * k);
        if (!((sf(p.y) * n.y + sf(p.x) * n.x) + sf(p.z) * n.z >= sf(0.0f))) p = {0.0f, 0.0f, 0.0f};
        d.boostRate = float(fmax_sse(sf(d.boost) - LenXZ_MaxXZ(p.x, p.z), sf(0.0f)) / d.boostTime);
        base = p;
      } else {
        base = v;
        if (c.jd) tv = Traced<Vec3>(c, 0x12e2c70, [&] { return JumpDodgeVf59(d, v); });
      }
    }
    const AirMotionMover& m = c.env.Mover();
    if (sf(d.boostTime) > sf(1e-4f) && m.contact && d.f363) {
      sf k = sf(m.f450) > sf(0.0f) ? sf(1.0f) / m.f450 : sf(0.0f);
      sf wx = sf(m.f2bc.x) * k, wy = sf(m.f2bc.y) * k, wz = k * m.f2bc.z;
      sf ux = m.up.x, uy = m.up.y, uz = m.up.z;
      sf dd = (ux * wx + uy * wy) + uz * wz;
      Vec3 w = Norm(V(wx - ux * dd, wy - uy * dd, wz - uz * dd));
      sf dn = (sf(w.y) * m.normal.y + sf(w.x) * m.normal.x) + sf(w.z) * m.normal.z;
      sf e = crt_expf(float((sf(-5.0f) - sf(Ramp(float(dn), -0.65f, -0.8f)) * 15.0f) * dt));
      d.boostTime = float(e * d.boostTime);
      d.boost = float(e * d.boost);
      d.boostRate = float(e * d.boostRate);
    }
    if (Vf46(c)) {  // vf47
      if (d.f375 || (Fn12efda0(c) && d.f376)) {
        base = Vf62(c, dir, disp, mag, spd, cp, dt);
      } else {
        base = Vf61(c, base, tv, dt, mag, cp);
      }
    } else if (sf(1e-4f) > sf(d.boostTime)) {
      base = SetLen(d.airVel, float(fmin_sse(sf(Len(d.airVel)), sf(cp))));
    }
    if (sf(d.boostTime) > sf(1e-4f)) {
      sf bt = d.boostTime;
      sf rem = fmax_sse(sf(d.boost) - Len_MaxYZX(base), sf(0.0f));
      sf x5 = fmin_sse(bt, sf(dt));
      if (rem > sf(1e-4f)) base = base + SetLen(d.airVel, float(fmin_sse(x5 * d.boostRate, rem)));
      d.boostTime = float(bt - x5);
    }
    Vec3 fin = base + d.vel;
    if (c.env.HasEnvironment()) {
      Vec3 pos = Row(c.xf, 3);
      Vec3 t = c.env.EnvVel(pos, fin);
      fin = V((sf(dt) * t.x + fin.x) * dt, (sf(dt) * t.y + fin.y) * dt, (sf(dt) * t.z + fin.z) * dt);
      fin = c.env.EnvDisp(pos, fin);
    } else {
      fin = fin * dt;
    }
    return Vf60(c, fin, dt);
  });
}

// HeroStateFallLocal vf70 0x12d3550: push from the jump processor.
Vec3 Vf70(Ctx& c, Vec3 res, float dt) {
  return Traced<Vec3>(c, 0x12d3550, [&] {
    AirMotionDriver& d = c.d;
    const AirMotionProc& p = c.env.Proc();
    d.fall3aa = 0;
    if (!p.push) return res;
    sf x7 = c.env.TraversalCfg1fe0();
    const AirEntity* e = c.env.Entity();
    if (!e) return res;
    sf e400 = e->f400;
    sf x3 = (x7 / e400) * (sf(2.0f) / e400);
    sf x5 = sf(e->f3f4) * e400;
    sf x4 = sf(e->f3f4) > sf(0.4f) ? (e400 - x5) * x3 : x5 * x3;
    res.x = float((x4 * p.pushDir.x) * dt + res.x);
    res.y = float((x4 * p.pushDir.y) * dt + res.y);
    res.z = float((sf(p.pushDir.z) * x4) * dt + res.z);
    d.fall3aa = !(sf(0.9f) >= sf(e->f3f4));
    return res;
  });
}

// HeroStateTraversalDodgeLocal vf56 0x1388670: the base plus the dodge velocity, whose speed moves toward its
// target (a second target and rate once the first is reached).
Vec3 Vf56Dodge(Ctx& c, const Vec3& dir, float mag, const Vec3& disp, float spd, float cp, float dt) {
  return Traced<Vec3>(c, 0x1388670, [&] {
    DodgeTail& t = *c.dodge;
    Vec3 r = Vf56Base(c, dir, mag, disp, spd, cp, dt);
    sf inv = sf(1.0f) / dt;
    sf vx = inv * r.x, vz = inv * r.z, vy = inv * r.y;
    c.dc->CameraVelHint(V(vx, vy, vz));
    sf dot = (vx * t.dir.x + vy * t.dir.y) + vz * t.dir.z;
    if (dot > sf(25.0f)) {
      t.target = float(fmin_sse(sf(t.target), sf(1.0f)));
      t.speed = float(fmin_sse(sf(t.speed), sf(1.0f)));
      t.target2 = 0.0f;
    }
    float s = MoveTowards(t.speed, t.target, t.rate, dt);
    t.speed = s;
    if (t.twoStage && !(sf(s) < sf(t.target)) && !(sf(s) > sf(t.target))) {
      t.target = t.target2;
      t.rate = t.rate2;
    }
    t.vel = V(sf(s) * t.dir.x, sf(s) * t.dir.y, sf(s) * t.dir.z);
    sf h = 0.5f;
    c.dc->Push(V(h * t.vel.x + vx, h * t.vel.y + vy, h * t.vel.z + vz));
    return V(sf(dt) * t.vel.x + r.x, sf(dt) * t.vel.y + r.y, sf(dt) * t.vel.z + r.z);
  });
}

// HeroStateFallLocal vf56 0x12d3330.
// HeroStateMeleeAirLocal vf56 0x1245250: the base along the heading or the manager's motion, plus the speed records' travel.
Vec3 Vf56MeleeAir(Ctx& c, float mag, const Vec3& disp, float spd, float cp, float dt) {
  struct Calls final : MeleeAirVf56Calls {
    Ctx& c;
    const Vec3& disp;
    float spd, cp, dt;
    Calls(Ctx& c, const Vec3& disp, float spd, float cp, float dt) : c(c), disp(disp), spd(spd), cp(cp), dt(dt) {}
    bool Paused() override { return c.mac->Paused(); }
    Vec3 Base(const Vec3& dir, float mag) override { return Vf56Base(c, dir, mag, disp, spd, cp, dt); }
    bool ProcessorStop() override { return c.mac->ProcessorStop(); }
    bool VerticalOffset(float* dy) override { return c.mac->VerticalOffset(dy); }
    bool Cushion(float t, Vec3* d) override { return c.mac->Cushion(t, d); }
  } calls(c, disp, spd, cp, dt);
  return Traced<Vec3>(c, 0x1245250, [&] { return MeleeAirVf56(c.d, *c.ma, mag, dt, calls, *c.mac); });
}

Vec3 Vf56(Ctx& c, const Vec3& dir, float mag, const Vec3& disp, float spd, float cp, float dt) {
  if (c.dodge) return Vf56Dodge(c, dir, mag, disp, spd, cp, dt);
  if (c.ma) return Vf56MeleeAir(c, mag, disp, spd, cp, dt);
  // HeroStateAirHitReactLocal vf56 0x12c1440: the base along the reaction's direction +0x3ac at magnitude 1.
  if (c.ahr) return Traced<Vec3>(c, 0x12c1440, [&] { return Vf56Base(c, c.ahr->dir, 1.0f, disp, spd, cp, dt); });
  if (c.ad) {
    return Traced<Vec3>(c, 0x12bf7b0, [&] {
      return Vf60(c, AirDodgeDisplacement(c.d, *c.ad, dir, dt, c.adc->TimeInPhase()), dt);
    });
  }
  if (c.jd) return Traced<Vec3>(c, 0x12e2c20, [&] { return Vf56Base(c, dir, mag, disp, spd, cp, dt); });
  if (!c.fall) return Vf56Base(c, dir, mag, disp, spd, cp, dt);
  return Traced<Vec3>(c, 0x12d3330, [&] {
    Vec3 r = Vf56Base(c, dir, mag, disp, spd, cp, dt);
    if (c.env.MoverMode() == 1) {
      const Vec3& n = c.env.Mover().f1cc;
      sf dd = (sf(n.x) * r.x + sf(r.y) * n.y) + sf(n.z) * r.z;
      r = V(sf(r.x) - dd * n.x, sf(r.y) - dd * n.y, sf(r.z) - dd * n.z);
    }
    return Vf70(c, r, dt);
  });
}

// vf57 0x12ee4e0: facing for the velocity v.
Vec3 Vf57(Ctx& c, const Vec3& dir, float mag, const Vec3& v) {
  return Traced<Vec3>(c, 0x12ee4e0, [&] {
    AirMotionDriver& d = c.d;
    const AirMotionMover& m = c.env.Mover();
    Vec3 a = sf(mag) > sf(0.01f) ? dir : Rotate(m.f680, d.animRotPrev);
    if (c.env.TrackerFacingOn()) return c.env.TrackerFacing();
    if (d.type - 0xb <= 1 && d.f358 != 0x3e) return a;
    if (d.f375 || (Fn12efda0(c) && d.f376)) {
      const Vec3& n = m.f2f8;
      sf dd = (sf(v.x) * n.x + sf(v.y) * n.y) + sf(v.z) * n.z;
      Vec3 w = V(sf(v.x) - dd * n.x, sf(v.y) - dd * n.y, sf(v.z) - dd * n.z);
      return sf(Len(w)) >= sf(0.1f) ? Norm(w) : Row(c.xf, 2);
    }
    const AirCfg& k = c.env.Cfg();
    sf t7 = Ramp(c.g.airTime, k.faceT0, k.faceT1);
    XZ h = NormXZ_MaxZ0X(sf(v.x) - d.vel.x, sf(v.z) - d.vel.z);
    if (!(sf(mag) >= sf(0.01f)) && !(LenXZ_MaxZX(v.x, v.z) >= sf(0.25f))) return m.f680;
    Vec3 res;
    if (t7 > sf(0.9999f)) {
      res = a;
    } else if (t7 > sf(1e-4f)) {
      const Vec3& m6 = m.f680;
      sf r = Sat((t7 - d.facingBlend) / (sf(1.0f) - d.facingBlend));
      sf sgn = sf(0.0f) <= sf(m6.z) * a.x - sf(m6.x) * a.z ? sf(1.0f) : sf(-1.0f);
      sf ang = AngleBetween(m6, a);
      bool pos = sgn > sf(0.0f);
      if (d.turnSign && ang >= F(0x403f0243)) {
        if (d.turnSign != pos) {
          sgn = sgn * -1.0f;
          ang = F(0x40c90fdb) - ang;
        }
      } else {
        d.turnSign = pos;
      }
      res = Rotate(m6, AxisAngle({0.0f, float(sgn), 0.0f}, float(ang * r)));
    } else {
      res = d.f379 ? d.f174 : V(h.x, 0.0f, h.z);
    }
    d.facingBlend = float(t7);
    c.g.facingBlend = float(t7);
    return res;
  });
}

// HeroStateJumpOverLedgeLocal vf56 0x12f3ab0 (OverLedgeVf56) inside vf41.
Vec3 Vf56OverLedge(Ctx& c, const Vec3& dir, float mag, const Vec3& disp, float spd, float cp, float dt) {
  struct Calls final : OverLedgeVf56Calls {
    Ctx& c;
    float mag;
    const Vec3& disp;
    float dt;
    Calls(Ctx& c, float mag, const Vec3& disp, float dt) : c(c), mag(mag), disp(disp), dt(dt) {}
    const AirMotionMover& Mover() override { return c.env.Mover(); }
    const AirMotionProc& Proc() override { return c.env.Proc(); }
    const AirCfg& Cfg() override { return c.env.Cfg(); }
    Vec3 ActorPosition() override { return c.crest->ActorPosition(); }
    void CameraHintClear() override { c.crest->CameraHintClear(); }
    Vec3 Base(const Vec3& d, float s, float p) override { return Vf56Base(c, d, mag, disp, s, p, dt); }
  } calls(c, mag, disp, dt);
  return Traced<Vec3>(c, 0x12f3ab0, [&] {
    return OverLedgeVf56(c.d, *c.ol, dir, disp, spd, cp, dt, c.xf.r[3].y, c.g.airTime, calls);
  });
}

// HeroStateJumpOverLedgeLocal vf57 0x12f4030: the mover's facing while rising.
Vec3 Vf57OverLedge(Ctx& c, const Vec3& dir, float mag, const Vec3& v) {
  return Traced<Vec3>(c, 0x12f4030, [&] {
    if (sf(0.0f) > sf(c.d.vy)) return Vf57(c, dir, mag, v);
    return c.env.Mover().f680;
  });
}

// vf48 0x12ed250: facing from the anim root rotation.
FacingFlag Vf48(Ctx& c, const Vec3& facing) {
  // HeroStateMeleeAirLocal vf48 0x1245d30: the turn flag with a manager (a move with targets); nothing without one.
  if (c.ma)
    return Traced<FacingFlag>(c, 0x1245d30, [&] {
      uint8_t turn = 0;
      MeleeAirVf48(*c.mac, &turn);
      return FacingFlag{facing, turn != 0};
    });
  return Traced<FacingFlag>(c, 0x12ed250, [&] {
    AirMotionDriver& d = c.d;
    FacingFlag r{facing, false};
    Vec3 axis;
    float ang;
    QuatToAxisAngle(d.animRotPrev, &axis, &ang);
    if (sf(ang) > F(0x3c8efa35)) r = {Rotate(Row(c.xf, 2), d.animRotDelta), true};
    d.animRotPrev = d.animRot;
    return r;
  });
}

void RootBranch(Ctx& c) {
  AirMotionEnv& env = c.env;
  const Mat4& xf = c.xf;
  RootMotion rm = env.Root();
  Vec3 fac = Rotate(Row(xf, 2), rm.rot);
  sf x = rm.disp.x, y = rm.disp.y, z = rm.disp.z;
  Vec3 res = V((x * xf.r[0].x + y * xf.r[1].x) + sf(xf.r[2].x) * z,
               (x * xf.r[0].y + y * xf.r[1].y) + sf(xf.r[2].y) * z,
               (x * xf.r[0].z + y * xf.r[1].z) + sf(xf.r[2].z) * z);
  env.FacingUpdate(res, &fac, false);
  uint8_t one = 1;
  env.MsgSet(0xcb86ef8f, &res, 12);
  env.MsgSet(0xb37847ee, &fac, 12);
  env.MsgSet(0x7a248ff0, &one, 1);
  env.MsgSend();
}

void Motion(Ctx& c, float dt) {
  AirMotionDriver& d = c.d;
  const Mat4& xf = c.xf;
  AirMotionGlobals& g = c.g;
  AirMotionEnv& env = c.env;
  if (!(sf(0.0f) > sf(d.f274))) return RootBranch(c);
  d.startY = float(fmax_sse(sf(d.startY), sf(xf.r[3].y)));
  Vec3 disp = Vf49(c);
  if (env.Mover().contact && d.f363) {
    uint8_t n = d.corrCount;
    if (n < 2) {
      Vec3 v = d.hvel - disp;
      d.corr = n == 0 ? v * 0.7f : v;
      d.corrCount = n + 1;
    } else {
      d.corr = MoveTowardsV(d.corr, {0.0f, 0.0f, 0.0f}, 16.0f, dt);
    }
  } else {
    d.corr = {0.0f, 0.0f, 0.0f};
    d.corrCount = 0;
  }
  disp = disp + d.corr;
  Vf40(c, dt);
  disp = disp - d.velPrev;

  uint64_t p = env.Platform();
  uint64_t q = env.PlatformRef();
  if (!p || q != p) {
    uint64_t a = env.PlatformBody(p);
    env.PlatformUpdate();
    uint64_t b = env.PlatformBody(env.Platform());
    if (a && a != b) {
      const AirMotionMover& m = env.Mover();
      Vec3 v1 = MoverVelocity(m, false), v2 = MoverVelocity(m, true);
      d.vel = V((sf(v1.x) - v2.x) + d.vel.x, (sf(v1.y) - v2.y) + d.vel.y, (sf(v1.z) - v2.z) + d.vel.z);
    }
    if ((!a || a != b) && b) d.vel = d.vel - env.PlatformVel(b);
  }
  env.CameraAirVel(d.vel);
  Vf24(c, dt);
  d.prevVy = d.vy;
  Speeds sp = Vf22(c, dt);
  Vec3 dir = d.stickDir;
  float mag = d.stickMag;

  float stick = env.StickInput();
  if (env.StickBlocked()) stick = 0.0f;
  if (sf(stick) >= sf(0.01f)) {
    d.stickTime = sf(d.stickTime) >= sf(0.0f) ? float(sf(d.stickTime) + dt) : 5.0f;
  } else {
    d.stickTime = 0.0f;
  }

  if (!d.f363) {
    float dur = env.AnimDuration();
    d.animRotPrev = env.AnimRot(0.0f, dur);
  }
  float dur = env.AnimDuration();
  float t = env.AnimTime();
  d.animRot = env.AnimRot(t, dur);
  {
    sf qx = d.animRot.x, qy = d.animRot.y, qz = d.animRot.z, qw = d.animRot.w;
    sf nx = -qx, ny = -qy, nz = -qz;
    sf inv = sf(1.0f) / ((nz * nz + qw * qw) + (ny * ny + nx * nx));
    sf x13 = inv * nx, x11 = inv * qw, x14 = inv * ny, x15 = inv * nz;
    const Quat& pr = d.animRotPrev;
    sf x9 = pr.x, x10 = pr.y, x12 = pr.z, x8 = pr.w;
    d.animRotDelta.x = float(((x9 * x11 + x8 * x13) - x12 * x14) + x10 * x15);
    d.animRotDelta.y = float(((x10 * x11 + x12 * x13) + x8 * x14) - x9 * x15);
    d.animRotDelta.z = float(((x12 * x11 - x10 * x13) + x9 * x14) + x8 * x15);
    d.animRotDelta.w = float(((x8 * x11 - x9 * x13) - x10 * x14) - x12 * x15);
  }

  bool gate = d.f363 || (d.type - 0xb <= 1 && d.f358 != 0x3e);
  if (Vf46(c) && gate) {
    dir = env.StickWorldDir(g.stickDeadzone);
    if (ZeroOrNan(dir.x) && ZeroOrNan(dir.y) && ZeroOrNan(dir.z)) {
      mag = 0.0f;
    } else {
      if (d.stickTurn) dir = env.StickTurn(dir, env.CameraMatrix());
      mag = stick;
    }
    env.StickOverride(&dir);
  }

  sf dispLen = Len_MaxYZX(disp);
  if (!(sf(mag) >= sf(0.01f))) {
    if (LenXZ_MaxZX(disp.x, disp.z) > sf(0.01f)) {
      sf mm = fmax_sse(fmax_sse(sf(0.0f), fabs_bits(sf(disp.z))), fabs_bits(sf(disp.x)));
      if (mm > sf(0.0f)) {
        sf s = sf(1.0f) / mm;
        sf sy = s * 0.0f, sz = s * disp.z, sx = s * disp.x;
        sf k = sf(1.0f) / sqrt_ss((sy * sy + sx * sx) + sz * sz);
        dir = V(k * sx, k * sy, k * sz);
      } else {
        dir = {disp.x, 0.0f, disp.z};
      }
    } else {
      dir = Row(xf, 2);
    }
    dir = Rotate(dir, d.animRotPrev);
  }

  env.Track(Row(xf, 3), &dir, &mag);
  float spd = Vf52(c, dir, mag, sp.a, sp.b, sp.c, sp.d);
  float out = 0.0f;
  float r53 = Vf53(c, dir, mag, spd, disp, dt, &out);
  sf cp = fmax_sse(fmax_sse(fmax_sse(sf(out), sf(sp.c)), sf(sp.b)), sf(sp.c));
  Vec3 res = c.ol ? Vf56OverLedge(c, dir, mag, disp, r53, float(cp), dt) : Vf56(c, dir, mag, disp, r53, float(cp), dt);
  if (d.f367 && env.HasTarget367(d.h30c)) env.Target367(&res);

  Vec3 facing;
  uint8_t turned = 0;
  if (!Vf58(c)) {
    sf inv = sf(1.0f) / dt;
    Vec3 v = V(inv * res.x, inv * res.y, inv * res.z);
    if (c.ad) {
      facing = Traced<Vec3>(c, 0x12bf600, [&] { return AirDodgeFacing(d, *c.ad, xf, &turned, *c.adc); });
    } else if (c.jd) {
      facing = Traced<Vec3>(c, 0x12e2ee0, [&] { return JumpDodgeFacing(d, c.env.Mover(), v); });
    } else {
      facing = c.ahr ? Traced<Vec3>(c, 0x12c14a0, [&] { return AirHitReactVf57(*c.ahr, *c.ahrc); })
           : c.ma ? Traced<Vec3>(c, 0x1245be0, [&] { return MeleeAirVf57(*c.ma, c.mac->Paused(), Row(xf, 2), *c.mac); })
           : c.ol ? Vf57OverLedge(c, dir, mag, v) : Vf57(c, dir, mag, v);
    }
  } else {
    facing = d.facing;
  }
  sf fx = facing.x, fz = facing.z;
  if (fx * fx + fz * fz > sf(0.001f)) {
    XZ n = NormXZ_MaxZ0X(fx, fz);
    facing = V(n.x, 0.0f, n.z);
  } else {
    facing = Rotate(Row(xf, 2), d.animRotPrev);
  }
  FacingFlag ff = Vf48(c, facing);
  facing = ff.facing;

  if (sf(0.0f) > sf(d.vy)) {
    d.descendTime = float(sf(float(g.frameDt)) + d.descendTime);
    if (sf(env.TimeInState()) > sf(d.gravityDelay)) {
      d.gravity = d.gravityTarget;
      if (env.TrackerGravityOn() || d.trackerGravity) {
        float gg = env.TrackerGravity();
        d.gravityTarget = gg;
        d.gravity = gg;
        d.trackerGravity = 1;
      }
    }
  }
  float sent = dispLen > sf(sp.b) ? mag : stick;
  d.f390 = sent;
  Vec3 fcopy = facing;
  env.FacingUpdate(res, &fcopy, true);
  if (env.FacingOverride()) facing = fcopy;
  uint8_t fl = turned | ff.flag;
  env.MsgSet(0xcb86ef8f, &res, 12);
  env.MsgSet(0xb37847ee, &facing, 12);
  env.MsgSet(0x71e819a6, &sent, 4);
  env.MsgSet(0x5bf7469f, &d.gravity, 4);
  env.MsgSet(0x7a248ff0, &fl, 1);

  sf inv = sf(1.0f) / dt;
  sf vx = inv * res.x, vz = inv * res.z;
  d.hvel = V(vx, 0.0f, vz);
  if (!(sf(0.01f) >= sf(d.f390))) {
    sf dx = dir.x, dy = dir.y, dz = dir.z;
    sf qd = (dy * dy + dx * dx) + dz * dz;
    sf s = sf(1e-15f) < fabs_bits(qd) ? (vz * dz + vx * dx) / qd : sf(0.0f);
    sf pz = s * dz, px = s * dx;
    sf hl = LenXZ_MaxXZ(vx, vz);
    sf k = hl >= sf(0.01f) ? Sat(LenXZ_MaxZX(px, pz) / hl) : sf(0.0f);
    d.corr = V(k * d.corr.x, k * d.corr.y, k * d.corr.z);
  }
  env.MsgSend();
  if (d.type != 0x38) d.f363 = d.f361 == 0;
}

}  // namespace

// Rising: carry the hero over the ledge; falling: the base.
Vec3 OverLedgeVf56(AirMotionDriver& d, OverLedgeTail& o, const Vec3& dir, const Vec3& disp, float spd, float cp,
                   float dt, float posY, float& airTime, OverLedgeVf56Calls& calls) {
  const AirMotionMover& m = calls.Mover();
  sf r78 = m.f78;
  if (sf(0.0f) > sf(d.vy)) {
    if (o.camHint) {
      calls.CameraHintClear();
      o.camHint = 0;
    }
    return calls.Base(dir, spd, cp);
  }
  sf top = fmax_sse(sf(o.f424.y), sf(o.ledge.y)) + o.height;
  if (top >= sf(posY)) {
    sf vy = d.vy;
    sf vy2 = vy - sf(dt) * d.gravity;
    sf h = ((vy + vy2) * 0.5f) * dt;
    Vec3 pos = calls.ActorPosition();
    sf nx = o.normal.x, ny = o.normal.y, nz = o.normal.z;
    sf dist = ((sf(pos.y) - o.ledge.y) * ny + (sf(pos.x) - o.ledge.x) * nx) + (sf(pos.z) - o.ledge.z) * nz;
    sf lim = fmax_sse(sf(m.f78) + 0.05f, sf(0.4f)) + o.margin;
    sf px = 0.0f, py = 0.0f, pz = 0.0f;
    if (!(dist >= lim)) {
      sf gap = sf(o.ledge.y) - ((r78 + m.f74) + pos.y);
      sf k = gap >= sf(1e-4f) ? fmin_sse(fmax_sse(h / gap, sf(0.0f)), sf(1.0f)) : sf(1.0f);
      sf a = fmin_sse(fmax_sse(lim - dist, sf(0.0f)) * k, sf(dt) * 12.0f);
      px = nx * a;
      py = ny * a;
      pz = nz * a;
    }
    d.vy = float(vy2);
    return V(px, h + py, pz);
  }
  uint8_t was = o.above;
  o.above = 1;
  if (o.launch) {
    const AirMotionProc& p = calls.Proc();
    const AirCfg& k = calls.Cfg();
    sf len = Len(disp);
    sf q = fmax_sse(((sf(p.f4a8) + k.f20) * 8.0f) / d.gravity, sf(0.0f));
    sf x6 = (r78 + 2.25f) / sqrt_ss(q);
    sf bt = d.boostTime;
    sf s;
    if (bt > sf(1e-4f)) {
      x6 = fmin_sse(bt, sf(dt));
      sf len2 = Len(disp);
      s = fmin_sse(fmax_sse(sf(d.boost) - len2, sf(0.0f)), x6 * d.boostRate) + len2;
      d.boostTime = float(bt - x6);
    } else {
      s = fmax_sse(sf(MoveTowards(float(len), float(fmax_sse(x6, sf(spd))), 20.0f, dt)), x6);
    }
    sf vy = d.vy;
    sf vy2 = vy - sf(dt) * d.gravity;
    sf sd = s * dt;
    sf h = ((vy + vy2) * 0.5f) * dt;
    d.vy = float(vy2);
    d.accel = float(s);
    d.speed = float(s);
    return V(sd * o.inward.x, h + sd * o.inward.y, sd * o.inward.z);
  }
  Vec3 dd = dir;
  float s6 = spd, s7 = cp;
  if (!was && sf(d.f308) > sf(1e-4f)) {
    dd = o.inward;
    d.f363 = 0;
    d.accel = d.f308;
    d.speed = d.f308;
    s6 = s7 = d.f308;
    airTime = 0.0f;  // 0x12f01e0
  }
  return calls.Base(dd, s6, s7);
}

void AirMotion(AirMotionDriver& d, bool fall, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env) {
  Ctx c{d, fall, xf, g, env, nullptr, nullptr, nullptr, nullptr};
  Motion(c, dt);
}

void AirMotionOverLedge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                        AirCrestCalls& crest) {
  Ctx c{d, false, xf, g, env, reinterpret_cast<OverLedgeTail*>(reinterpret_cast<uint8_t*>(&d) + 0x3a0), &crest,
        nullptr, nullptr};
  Motion(c, dt);
}

void DodgeFaceStick(Vec3& facing, const Vec3& stickDir, uint8_t& moved) {
  if (!moved) {
    facing = stickDir;
    moved = 1;
  }
}

void AirMotionDodge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                    TraversalDodgeCalls& dodge) {
  DodgeTail& t = *reinterpret_cast<DodgeTail*>(reinterpret_cast<uint8_t*>(&d) + 0x3a0);
  DodgeFaceStick(d.facing, d.stickDir, t.moved);
  Ctx c{d, false, xf, g, env, nullptr, nullptr, &t, &dodge};
  Motion(c, dt);
}

void AirMotionAirDodge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                       AirDodgeMotionCalls& calls) {
  AirDodgeTail& t = *reinterpret_cast<AirDodgeTail*>(reinterpret_cast<uint8_t*>(&d) + 0x3a0);
  AirDodgeAlign(d, t, xf, calls);
  Ctx c{d, false, xf, g, env, nullptr, nullptr, nullptr, nullptr, &t, &calls};
  Motion(c, dt);
}

void AirMotionJumpDodge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                        JumpDodgeMotionCalls& calls) {
  JumpDodgeTail& t = *reinterpret_cast<JumpDodgeTail*>(reinterpret_cast<uint8_t*>(&d) + 0x3a0);
  if (JumpDodgeRootMotion(d, t, xf, calls)) return;
  Ctx c{d, false, xf, g, env, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &t, &calls};
  Motion(c, dt);
}

void AirMotionMeleeAir(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                       MeleeAirMotionCalls& calls) {
  Ctx c{d, false, xf, g, env, nullptr, nullptr, nullptr, nullptr};
  c.ma = reinterpret_cast<MeleeAirTail*>(reinterpret_cast<uint8_t*>(&d) + 0x3a0);
  c.mac = &calls;
  Motion(c, dt);
}

void AirMotionHitReact(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                       AirHitReactVf57Calls& calls) {
  Ctx c{d, false, xf, g, env, nullptr, nullptr, nullptr, nullptr};
  c.ahr = reinterpret_cast<AirHitReactTail*>(reinterpret_cast<uint8_t*>(&d) + 0x3a0);
  c.ahrc = &calls;
  Motion(c, dt);
}

void AirMotionAirFire(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env, AirFireVf60Env& calls,
                      const AirFireGlobals& globals) {
  Ctx c{d, false, xf, g, env, nullptr, nullptr, nullptr, nullptr};
  c.af = reinterpret_cast<AirFireLocal*>(&d);
  c.afc = &calls;
  c.afg = &globals;
  Motion(c, dt);
}

}  // namespace msm2::state
