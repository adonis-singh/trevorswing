// The melee driver's CheckTransitions 0x1249e80 and HeroStateMeleeLand / HeroStateMeleeLandIdle
// (docs/re/abilities/swing-kick.md "Landing").
#include "msm2/state_melee_land.h"

#include <cstring>

namespace msm2::state {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

constexpr float kEffectsLead = FloatFromBits(0x3e19999a);  // .rdata 0x52f9958, 0.15
constexpr float kJumpWindow = FloatFromBits(0x3e4ccccd);   // .rdata 0x53059a0, 0.2
constexpr float kJumpWindowLong = FloatFromBits(0x3eb33333);  // .rdata 0x531efac, 0.35

// The move's targets into the driver's array (at most 2) and the first into `target`; without a move nothing.
void CopyTargets(const MeleeMove* m, uint32_t (&targets)[2], int32_t* count, uint32_t* target) {
  if (!m) return;
  const int32_t n = m->count < 2 ? m->count : 2;
  *count = n;
  for (int32_t i = 0; i < n; i++) targets[i] = m->targets[i];
  *target = m->count > 0 ? m->targets[0] : 0u;
}

}  // namespace

MeleeLandData MakeMeleeLandData(uint32_t typeId) {
  MeleeLandData d{};
  d.land = MakeJumpLandData(typeId);
  d.move = 0;
  d.land.typeId = typeId;
  d.land.size = 0x60;
  return d;
}

MeleeLandIdleData MakeMeleeLandIdleData(uint32_t typeId) {
  MeleeLandIdleData d{};
  d.land = MakeJumpLandIdleData(typeId);
  d.move = 0;
  d.land.idle.typeId = typeId;
  d.land.idle.size = 0x60;
  d.time = -1.0f;
  d.idle = 0;
  return d;
}

bool MeleeCheckTransitions(MeleeDriver& d, MeleeProc& p, const MeleeCheckGlobals& g, MeleeCheckEnv& env) {
  MeleeImpact imp{};
  const bool hasImpact = env.Impact(&imp);
  const sf t = env.GraphTime();
  bool ended = true;
  if (env.GraphA0()) ended = env.GraphA8();
  const bool combat = env.ActorF60();
  TransitionWindow& w = p.window;
  const sf w0 = w.start[0], w1 = w.start[1], w3 = w.start[3], w2 = w.start[2], wEnd = w.end;
  const bool impact = hasImpact && imp.f1164 >= 1;
  const bool target = env.Target();
  const int32_t count = d.count;
  // vcomiss 0, +0x6dc; setbe: on the ground (or unordered).
  const sf f6dc = env.MoverF6dc();
  const bool ground = !(sf(0.0f) > f6dc);
  uint32_t mask = combat ? 0x1200u : 0xffffffffu;
  if (t >= w0) {
    const bool pressed = env.JumpPressed(impact ? kJumpWindow : kJumpWindowLong);
    d.flags = uint8_t((d.flags & 0xfd) | (uint8_t(pressed) << 1));
  }
  if (t >= w1) env.Notify178A();
  if (t >= wEnd) env.Notify178B();
  const uint8_t f = d.flags;
  if ((f & 2) && count == 1) {
    const bool chain = (p.f456 & 1) != 0;
    const bool f1 = (f & 1) != 0;
    uint8_t out = 0;
    const bool flag8 = target && env.TargetFlag8();
    bool took = false;
    if (chain && f1 && flag8) {
      took = env.Tm138(d.f17c);
    } else if (!flag8) {
      float time = -1.0f;
      if (hasImpact) time = imp.f1150 ? imp.f1078 : imp.f1178;
      took = env.Tm148(w, time, impact, &out);
    }
    if (took) return true;
    const float* lock = env.LockOn();
    const sf lim = lock ? fmax_sse(sf(*lock), w1) : w1;
    if ((out || chain) && !(t > lim)) mask &= ~8u;
  }
  const bool move = env.Move();
  const sf m = fmin_sse(fmin_sse(wEnd, w3), w2);
  if (t >= m && move) {
    uint32_t v;
    if (env.MoveOutro(&v)) {
      MeleeOutroData o{};
      TransitionDataInitBase(o.base);
      std::memcpy(o.base, &g.outroTypeId, 4);
      o.base[4] = 0x28;
      o.f24 = v;
      if (env.RequestOutro(o)) return true;
    }
  }
  if (!(d.f198 & 2) && env.Web() && env.HasButtons()) {
    const sf wt = env.WebTime();
    if (!(t > wt) && env.JumpPressed(kJumpWindow)) {
      d.f198 |= 2;
      env.TimeScaleClear();
    }
  }
  bool done = ended;
  if (!done) {
    const sf lf = p.landFrom;
    done = lf > sf(0.0f) && t >= lf;
  }
  if (ground && done) {
    if ((d.f198 & 2) && env.GroundJump()) {
      if (env.Web()) env.WebRelease();
      return true;
    }
    if (d.flags & 4) {
      const Vec3 v = env.MoverVelocity();
      const sf x = v.x, z = v.z;
      const sf big = fmax_sse(fabs_bits(x), fabs_bits(z));
      const sf inv = sf(1.0f) / big;
      const sf nx = inv * x, nz = inv * z;
      bool land = sf(env.StickMag()) > sf(g.stickMin);
      if (!land) {
        const sf s = SqrtSS(nx * nx + nz * nz) * big;
        const sf spd = sf(0.0f) < big ? s : sf(0.0f);
        land = spd >= sf(1.0f);
      }
      if (land) {
        MeleeLandData q = MakeMeleeLandData(g.landTypeId);
        q.land.vy = v.y;
        q.land.fallDist = d.f170;
        JumpLandF45(q.land) = uint8_t(env.TmStance() + 1);
        q.move = d.move;
        if (env.RequestLand(q)) return true;
      } else {
        MeleeLandIdleData q = MakeMeleeLandIdleData(g.landIdleTypeId);
        q.land.idle.stance = int8_t(env.TmStance() + 1);
        q.land.vy = v.y;
        q.land.fallDist = d.f170;
        q.move = d.move;
        if (env.RequestLandIdle(q)) return true;
      }
    }
  }
  if (env.Vf27(mask)) return true;
  if (ground) return env.Vf25() && env.AnimTransition(w, mask);
  if (!env.Vf26()) return false;
  if (!impact) mask &= ~8u;
  const bool c178 = env.Notify178C();
  const sf lf = p.landFrom;
  uint32_t ebx = c178 ? mask & ~0x40u : mask;
  if (!(t >= lf)) return env.Window(w, ebx & ~0x40u);
  if (!(t >= w3) || lf < sf(0.0f)) return env.Window(w, ebx);
  const sf a = p.f42c ? sf(p.f424) : sf(0.0f);
  const sf rate = env.GraphRate();
  sf dd = lf - t;
  if (rate > sf(0.0f)) dd = dd / rate;
  if (!(a - dd >= F(0x3dcccccd))) return env.Window(w, ebx & ~0x40u);
  if (a > F(0x3dcccccd)) {
    w.start[1] = float(fmin_sse(sf(w.start[3]), w1));
    env.LockOnTick(w);
  }
  return env.Window(w, ebx);
}

bool TweakSyncVf27(const MeleeDriver& d, int8_t phase, const TweakSyncVf27Globals& g, TweakSyncVf27Env& env) {
  if (!env.Move() || !(env.MoveFlags() >> 11 & 1)) return false;
  bool tryDodge = true;
  if (env.RootResolve() && !env.RootSynced() && d.target != 0) tryDodge = false;
  if (tryDodge && (phase > 1 || d.target == 0) && env.TmD0()) return true;
  if (phase < 1) return false;
  return env.Tm668(g.a, 1, g.p4, g.p5);
}

void MeleeLandProcOnEnter(MeleeLandProc& p, const MeleeLandData& d, JumpLandProcEnv& env) {
  p.move = d.move;
  JumpLandProcOnEnter(p.land, d.land, env);
}

void MeleeLandDriverReset(MeleeLandDriver& d, const MeleeLandGlobals& g, MeleeLandEnv& env) {
  env.LandReset();
  d.flags &= 0xfc;
  d.time = g.time;
  TransitionWindowInit(d.window, 0.0f);
}

void MeleeLandDriverOnEnter(MeleeLandDriver& d, const MeleeLandData& data, MeleeLandEnv& env) {
  d.move = data.move;
  CopyTargets(env.Move(d.move), d.targets, &d.count, &d.target);
  env.LandOnEnter(data);
  env.LockOnSet(d.target, d.time);
  d.flags |= 2;
  if (env.TargetActor(d.target)) env.EffectsTime(float(sf(d.time) + sf(kEffectsLead)));
}

bool MeleeLandCheckTransitions(MeleeLandDriver& d, MeleeLandEnv& env) {
  if (sf(env.GraphTime()) >= sf(d.window.start[0])) d.flags |= uint8_t(env.JumpPressed());
  if ((d.flags & 1) && d.count == 1 && env.TargetActor(d.target) && env.Tm148(d.window)) return true;
  return env.LandCheck();
}

void MeleeLandDriverOnExit(const MeleeLandDriver& d, MeleeLandEnv& env) {
  env.RunOnExit();
  if ((d.flags & 2) && env.HasLockOn()) env.LockOnClear();
}

bool MeleeLandIdleRequest(const MeleeLandDriver& d, bool a, uint32_t anim, const MeleeLandGlobals& g,
                          MeleeLandEnv& env) {
  if (sf(env.TimeInState()) >= sf(g.time)) return env.LandIdle(a, anim);
  if (!a && sf(env.StickMag()) >= sf(g.stickMin)) return false;
  MeleeLandIdleData q = MakeMeleeLandIdleData(g.landIdleTypeId);
  const uint8_t stance = env.HasGoto() ? env.GotoStance() : 1;
  q.land.idle.flags |= 0xa;
  q.land.idle.stance = int8_t(stance);
  q.move = d.move;
  q.land.idle.anim = anim;
  q.idle = 1;
  q.time = float(sf(g.time) - sf(env.TimeInState()));
  return env.RequestLandIdle(q);
}

void MeleeLandIdleProcReset(MeleeLandIdleProc& p, MeleeLandIdleProcEnv& env) {
  env.LandReset();
  p.land.idle[0x160] = 0;
  p.land.idle[0x161] = 0;
  p.land.idle[0x162] = 0;
}

void MeleeLandIdleProcOnEnter(MeleeLandIdleProc& p, const MeleeLandIdleData& d, MeleeLandIdleProcEnv& env) {
  p.move = d.move;
  p.idle = d.idle;
  p.tag = env.GraphTag(0xe2e03384);
  env.LandOnEnter(d);
}

uint32_t MeleeLandIdleProcAnim(const MeleeLandIdleProc& p, int32_t mode, MeleeLandIdleProcEnv& env) {
  return p.idle ? env.IdleAnim(mode) : env.LandAnim(mode);
}

void MeleeLandIdleProcVf32(const MeleeLandIdleProc& p, MeleeLandIdleProcEnv& env) {
  if (p.idle) env.SetGraphVar(0xe2e03384, p.tag);
}

void MeleeLandIdleDriverOnEnter(MeleeLandIdleDriver& d, const MeleeLandIdleData& data, const MeleeLandIdleGlobals& g,
                                MeleeLandIdleEnv& env) {
  d.move = data.move;
  CopyTargets(env.Move(d.move), d.targets, &d.count, &d.target);
  d.flags &= 0xfe;
  d.time = sf(0.0f) < sf(data.time) ? data.time : g.time;
  env.LandOnEnter(data);
  env.LockOnSet(d.target, d.time);
  if (env.TargetActor(d.target)) env.EffectsTime(float(sf(d.time) + sf(kEffectsLead)));
}

bool MeleeLandIdleCheckTransitions(MeleeLandIdleDriver& d, const MeleeLandIdleGlobals& g, MeleeLandIdleEnv& env) {
  if (sf(env.GraphTime()) >= sf(d.land.window.start[0])) d.flags |= uint8_t(env.JumpPressed());
  if ((d.flags & 1) && d.count == 1 && env.TargetActor(d.target) && env.Tm148(d.land.window)) return true;
  if (g.idleOut) {
    const int32_t mode = env.IdleMode();
    if (sf(env.TimeInState()) > sf(d.time) && mode != 3 && env.TmIdle()) return true;
  }
  return env.LandCheck();
}

void MeleeLandIdleDriverOnExit(MeleeLandIdleEnv& env) {
  env.LandOnExit();
  if (env.HasLockOn()) env.LockOnClear();
}

}  // namespace msm2::state
