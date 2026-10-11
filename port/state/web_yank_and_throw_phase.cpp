// HeroStateWebYankAndThrow's phase machine and the yank base's per-frame virtuals (msm2/state_web_yank_and_throw_phase.h) from the disassembly.
// Strict float arithmetic (sf) in the operand order of the code. The StateValue at +0x2fc is 0x3676910 / 0x3676890 (msm2/state_value.h).
#include <cstring>

#include "msm2/state_value.h"
#include "msm2/state_web_yank_and_throw_phase.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
// vcomiss a, b; jb: below, or unordered.
bool Below(sf a, sf b) { return !(a >= b); }
// vucomiss against 0 then je / jne: only an ordered, unequal value counts as nonzero.
bool NonZero(float f) { return f > 0.0f || f < 0.0f; }

constexpr uint32_t kWamClass = 0xb21e790, kMeleeClass = 0xae90a30, kPerkClass = 0xb6b9bf0, kClass_b23fe80 = 0xb23fe80, kClass_ad96c60 = 0xad96c60,
                   kShotClass = 0xad6ec60, kPickupClass = 0xaeadbc0, kClass_c1e40c0 = 0xc1e40c0;
constexpr size_t kPhase = 0x2fc, kTarget = 0x308, kFlags2 = 0x2ec;

void SetPhase(AndThrowProc& p, uint8_t v, AtPhaseEnv& env) {
  uint8_t* o = p.b + kPhase;
  StateValueSet(o, v, env.StateClock(o));
}
uint8_t* Mutable(const uint8_t* c) { return const_cast<uint8_t*>(c); }  // the engine's component, written through

AtPost Post(uint32_t key, uint32_t hero) {
  AtPost a{};
  a.key = key, a.hero = hero;
  return a;
}
// The message that carries the target in +0x138 (the code ORs +0x200 into both flag words).
void MarkTarget(uint8_t* m, uint32_t target) {
  st<uint32_t>(m, 0x138, target);
  st<uint64_t>(m, 8, ld<uint64_t>(m, 8) | 0x200);
  st<uint64_t>(m, 0x18, ld<uint64_t>(m, 0x18) | 0x200);
}
void OrBits(uint8_t* m, uint64_t bits) {
  st<uint64_t>(m, 8, ld<uint64_t>(m, 8) | bits);
  st<uint64_t>(m, 0x18, ld<uint64_t>(m, 0x18) | bits);
}
uint32_t EntityId(const uint8_t* e) { return uint32_t(ld<uint16_t>(e, 8) & 0x7ff) << 20 | (ld<uint32_t>(e, 0xc) & 0xfffff); }

// The perk's clip override for the yank of the phase machine (shared by phases 2 and 3).
void PerkOverride(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  const uint8_t* actor = ld<const uint8_t*>(p.b, kAtActor);
  const uint8_t* perk = env.FindComp(actor, kPerkClass);
  if (!perk) return;
  if (env.Pressed(0x2221b6d3, g.pressWindow, 0)) p.b[kAtFlags2] |= 2;
  if (!(p.b[kAtFlags2] & 2)) return;
  if (ld<uint32_t>(p.b, kAtKind) == 0x13 && env.PerkClip(perk, (p.b[kAtFlags2] >> 3) & 1) != 0) {
    st<uint32_t>(p.b, 0x354, env.PerkClip(perk, (p.b[kAtFlags2] >> 3) & 1));
  } else {
    st<float>(p.b, 0x37c, env.PerkRate(perk));
  }
}
}  // namespace

// ---- AndThrow's own ----------------------------------------------------------------------------------------------------------------------------------

void AtPhaseStep(AndThrowProc& p, float dt, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  if (p.b[kFlags2] & 2) env.Call1161800();
  switch (int8_t(p.b[kPhase])) {
    case 0: {
      if (!env.Entity(ld<uint32_t>(p.b, kTarget))) return AtEnd(p, g, env);
      const uint8_t* gr = env.Graph();
      if ((gr[0xa0] & 1) && !(gr[0xa8] & 1)) return;
      const sf f = ld<float>(p.b, 0x360);
      if (Below(f, sf(0.0f))) return AtEnd(p, g, env);
      if (p.b[kAtFlags] & 4) return AtStartIntro(p, g, env);
      if (!Below(f, sf(g.one))) AtBeginYank(p, g, env);
      return;
    }
    case 1: {
      const sf f = ld<float>(p.b, 0x360);
      if (Below(f, sf(0.0f))) return AtEnd(p, g, env);
      const uint8_t* gr = env.Graph();
      if ((gr[0xa0] & 1) && !(gr[0xa8] & 1)) return;
      if (!Below(f, sf(g.one))) AtBeginYank(p, g, env);
      return;
    }
    case 2: return AtYankStep(p, dt, g, env);
    case 3: return AtSpinStep(p, dt, g, env);
    case 4: return AtThrowStep(p, g, env);
    default: return;
  }
}

void AtResetPhase(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  WebYankBaseVf34(p, g, env);
  env.Call145a610(0xd, nullptr);
  SetPhase(p, 0, env);
}

void AtStartIntro(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  const uint8_t* mgr = env.AddIntroMgr();
  st<uint32_t>(p.b, 0x2f0, ld<uint32_t>(mgr, 0x1c));
  env.Lines12a7180();
  SetPhase(p, 1, env);
  const uint32_t h = env.GraphRequest(ld<uint32_t>(p.b, 0x384), g.minusOne);
  if (uint8_t* clip = env.ClipLookup(h)) {
    const sf d = sf(g.one) - sf(ld<float>(p.b, 0x360));
    const sf per = d * sf(ld<float>(p.b, 0x358));
    sf r = sf(ld<float>(clip, 0x400)) / per;
    r = fmin_sse(r, sf(g.introCap));
    if ((__builtin_bit_cast(uint32_t, float(r)) & 0x7f800000u) != 0x7f800000u) {
      r = fmax_sse(r, sf(g.rateMin));
      r = fmin_sse(r, sf(g.rateMax));
      st<uint32_t>(clip, 8, ld<uint32_t>(clip, 8) | 1);
      st<float>(clip, 0x404, float(r));
    }
  }
  if (env.SelfVf30(p)) env.EventBus();
}

void AtBeginYank(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  const uint8_t* ent = env.Entity(ld<uint32_t>(p.b, kTarget));
  const uint32_t kind = ld<uint32_t>(p.b, kAtKind);
  env.Call145a610((kind == 0x13 ? 1u : 0u) + 0xe, ent);
  p.b[kFlags2] &= 0xfd;
  env.GraphReset();
  env.GraphTag(0x4548da6, env.SelfVfB8(p, 0));
  env.GraphTag(0x6db5aa73, 0x434dc07);
  sf d2 = g.hundred;
  if (ent) {
    const Vec3 b = env.EntityPosition(ent);  // 0x378800 is called first
    const Vec3 a = env.SelfPosition();
    const sf dx = sf(a.x) - sf(b.x), dy = sf(a.y) - sf(b.y), dz = sf(a.z) - sf(b.z);
    d2 = (dy * dy + dx * dx) + dz * dz;
  }
  env.GraphTag(0x7e41973b, d2 > sf(g.nearSq) ? 0x3b482ae0u : 0xbe49abbeu);
  env.GraphRequest(ld<uint32_t>(p.b, 0x2d4), g.minusOne);
  env.SelfVfC8(p, 0);
  if (p.b[0x39d] & 8) {
    if (uint8_t* c = env.Cache228()) env.Call1053810(c, 1, ld<uint32_t>(p.b, kTarget), ld<uint32_t>(p.b, 0x1c), 1);
  }
  env.Lines12a7180();
  if (ent) {
    AtPost a = Post(0xd322ba5a, env.HeroId());
    a.f = 1;
    uint8_t* m = env.PostMsg(a);
    MarkTarget(m, ld<uint32_t>(p.b, kTarget));
    const bool hasComp = env.FindComp(ent, kClass_c1e40c0) != nullptr;
    AtPost b = Post(0xe460347d, ld<uint32_t>(p.b, kTarget));
    b.hasR9 = true, b.r9Value = ld<uint32_t>(p.b, kTarget), b.a = 1;
    m = env.PostMsg(b);
    m[0x13c] = hasComp;
    OrBits(m, 0x400);
    m[0x13d] = kind == 0x13;
    OrBits(m, 0x800);
    if (const uint8_t* mi = env.FindComp(ent, kMeleeClass)) {
      if (mi[0x189] != 0) {
        if (env.HasPose()) {
          env.Pose50(0xa, 2);
          env.Pose50(5, 2);
          env.Pose50(6, 2);
        }
        p.b[kAtFlags] |= 0x20;
      }
      if (m[0x13d] == 0) {
        m[0x13e] = 1;
        OrBits(m, 0x1000);
      }
    }
    env.Call2bd6bc0(ent);
  }
  if (env.SelfVf30(p)) env.EventBus();
  env.CacheObjF0Vf68();
  env.ReleaseHandle(0x2f8);
  SetPhase(p, 2, env);
}

void AtEnd(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  uint32_t v = 0;
  if (p.b[kPhase] != 4) {
    env.GraphTag(0x4548da6, 0x3444af63);
    st<uint64_t>(p.b, 0x2a4, 0);
    v = 0x5dd3587e;
  }
  st<uint32_t>(p.b, 0x2d8, v);
  SetPhase(p, 5, env);
  WebYankBaseVf36(p, g, env);
}

void AtYankStep(AndThrowProc& p, float dt, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  (void)dt;
  const uint8_t* ent = env.Entity(ld<uint32_t>(p.b, kTarget));
  if (!ent) return AtEnd(p, g, env);
  const uint8_t* gr = env.Graph();
  bool ready;
  if (const uint8_t* wam = env.FindComp(ent, kWamClass)) {
    (void)wam;
    const sf x7 = sf(ld<float>(p.b, 0x344)) - sf(ld<float>(p.b, 0x370));
    const sf x6 = sf(env.GraphLength(0)) / x7;
    const sf age = StateValueAge(p.b + kPhase, env.StateClock(p.b + kPhase));
    ready = age > x7;
    env.GraphSetRate(float(x6), 0);
  } else {
    env.GraphSetRate(g.one, 0);
    ready = true;
    if (gr[0xa0] & 1) ready = gr[0xa8] & 1;
  }
  if (!(p.b[0x39d] & 2) && !g.noPerkDebug) PerkOverride(p, g, env);
  if (!ready) return;
  if (p.b[0x39d] & 2) AtBeginThrow(p, g, env);
  else AtBeginSpin(p, g, env);
}

void AtBeginSpin(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  p.b[kFlags2] &= 0xfd;
  st<uint64_t>(p.b, 0x38c, 0);
  env.Lines12a7180();
  const uint32_t h = env.GraphRequest(ld<uint32_t>(p.b, 0x388), g.minusOne);
  if (const uint8_t* clip = env.ClipLookup(h)) {
    const float v = env.ConfigRange(clip, 0xcef60b1a);
    if (!Below(v, sf(0.0f))) st<float>(p.b, 0x34c, v);
  }
  if (env.SelfVf30(p)) env.EventBus();
  const uint8_t* cfg = env.HeroConfig();
  const uint8_t* ent = env.Entity(ld<uint32_t>(p.b, kTarget));
  if (ent) {
    const uint8_t* wam = env.FindComp(ent, kWamClass);
    if (wam && ld<uint32_t>(cfg, 0xd38) != 0) st<uint32_t>(Mutable(wam), 0x1f0, ld<uint32_t>(env.ConfigEntry(cfg, 0), 8));
    const uint8_t* c = env.FindComp(ent, kClass_b23fe80);
    if (c && c[0x4e] == 0) p.b[kAtFlags] &= 0x7f;
  }
  AtPost a = Post(0x9b917df9, env.HeroId());
  a.f = 1;
  MarkTarget(env.PostMsg(a), ld<uint32_t>(p.b, kTarget));
  const float f = ld<float>(cfg, (p.b[kAtFlags] & 8) ? 0xd18 : 0xd14);
  st<float>(p.b, 0x368, f);
  sf x6 = 0.0f;
  if (p.b[0x39d] & 0x10) {
    x6 = sf(f) * sf(g.twoPi);
    x6 = x6 / sf(env.GraphLength(0));
  }
  st<float>(p.b, 0x36c, float(x6));
  SetPhase(p, 3, env);
}

void AtSpinStep(AndThrowProc& p, float dt, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  const uint8_t* ent = env.Entity(ld<uint32_t>(p.b, kTarget));
  if (!ent) return AtEnd(p, g, env);
  const uint8_t* cfg = env.HeroConfig();
  const uint8_t* wam = env.FindComp(ent, kWamClass);
  uint8_t* gr = env.Graph();
  const sf t = env.GraphTime(0);
  st<float>(p.b, 0x390, float(t / sf(env.GraphLength(0))));
  if (wam) {
    if (!(sf(env.WamValue(wam)) >= sf(g.wamThreshold))) Mutable(wam)[0x200] |= 1;
  }
  const uint32_t limit = int8_t(p.b[kAtFlags]) < 0 ? ld<uint32_t>(cfg, 0xd24) : 1u;
  const sf f = ld<float>(cfg, 0xd28);
  const bool fNeg = Below(f, sf(0.0f));
  if (env.Pressed(0xb513d2d6, 0.0f, 1) || env.Pressed(env.ButtonHash(8), 0.0f, 1)) {
    p.b[0x39d] |= 1;
    st<uint32_t>(p.b, 0x394, 0);
    env.Consume(0xb513d2d6, 0);
    env.Consume(env.ButtonHash(8), 0);
  } else {
    st<float>(p.b, 0x394, float(sf(dt) + sf(ld<float>(p.b, 0x394))));
  }
  bool loopStart = false;
  env.GraphTime(0);
  env.GraphRate(0);
  if (!((gr[0xa0] & 1) && !(gr[0xa8] & 1))) {
    st<uint32_t>(p.b, 0x38c, ld<uint32_t>(p.b, 0x38c) + 1);
    loopStart = true;
    st<uint32_t>(p.b, 0x390, 0);
  }
  if (ld<uint32_t>(p.b, 0x38c) == 0) {
    if (!(sf(env.GraphTime(0)) > sf(ld<float>(p.b, 0x34c))) && !(p.b[0x39d] & 2)) PerkOverride(p, g, env);
  }
  const uint32_t n = ld<uint32_t>(p.b, 0x38c);
  const bool reached = limit != 0 && n >= limit;
  const bool released = n != 0 && f > sf(0.0f) && !(f >= sf(ld<float>(p.b, 0x394)));
  if (reached || released || (fNeg && loopStart && !(p.b[0x39d] & 1)) || (p.b[0x39d] & 2)) return AtBeginThrow(p, g, env);
  const float rate = MoveTowards(ld<float>(p.b, 0x364), ld<float>(p.b, 0x368), g.spinRate, dt);
  st<float>(p.b, 0x364, rate);
  env.GraphSetRate(rate, 0);
  if (!loopStart) return;
  env.GraphReset();
  env.GraphTag(0x6db5aa73, 0x6f92d090);
  const uint8_t* clip = env.ClipLookup(env.GraphHandle());
  sf rest = 0.0f;
  if (clip) {
    const sf len = ld<float>(clip, 0x400);
    rest = len - len * sf(ld<float>(clip, 0x3f0));
  }
  env.GraphRequest(ld<uint32_t>(p.b, 0x388), g.minusOne);
  env.GraphSetRate(ld<float>(p.b, 0x364), 0);
  p.b[0x39d] &= 0xfe;
  st<uint32_t>(p.b, 0x390, 0);
  if (rest > sf(0.0f)) {
    const sf a = sf(dt) * sf(ld<float>(p.b, 0x364));
    sf r = (a - rest) + a;
    r = r / sf(dt);
    if (r > sf(0.0f)) env.GraphSetRate(float(r), 0);
  }
  st<float>(p.b, 0x368, float(sf(ld<float>(cfg, 0xd1c)) + sf(ld<float>(p.b, 0x368))));
  if (wam) {
    const uint32_t cnt = ld<uint32_t>(cfg, 0xd38);
    if (cnt != 0) {
      uint32_t i = ld<uint32_t>(p.b, 0x38c);
      if (i >= cnt) i = cnt - 1;
      st<uint32_t>(Mutable(wam), 0x1f0, ld<uint32_t>(env.ConfigEntry(cfg, i), 8));
    }
  }
  if (env.SelfVf30(p)) env.EventBus();
}

void AtBeginThrow(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  const uint8_t* actor = ld<const uint8_t*>(p.b, kAtActor);
  (void)actor;
  sf x7 = g.minusOne, x9 = 0.0f;
  const bool flagged = p.b[0x39d] & 2;
  if (flagged) {
    if (const uint8_t* clip = env.GraphClip(ld<uint32_t>(p.b, 0x388))) {
      x9 = sf(ld<float>(clip, 0x400)) * sf(ld<float>(clip, 0x3f4));
      x7 = env.ConfigRange(clip, 0x96121a0b);
    }
  }
  env.GraphReset();
  env.GraphTag(0x4548da6, env.SelfVfB8(p, 0));
  const uint32_t handle = env.GraphRequest(ld<uint32_t>(p.b, 0x354), g.minusOne);
  if (env.SelfVf30(p)) env.EventBus();
  uint8_t* clipB = env.ClipLookup(handle);
  (void)clipB;
  sf v = env.ConfigValue(0xa166aa82);
  st<float>(p.b, 0x348, float(v < sf(0.0f) ? sf(g.defaultThrow) : v));
  v = env.ConfigValue(0x654cd1bc);
  st<float>(p.b, 0x374, float(v < sf(0.0f) ? sf(g.defaultF374) : v));
  env.Call11609d0(clipB, reinterpret_cast<float*>(p.b + 0x2a4), reinterpret_cast<float*>(p.b + 0x2a8));
  if (!flagged) {
    const sf b = ld<float>(p.b, 0x348);
    const sf a = ld<float>(p.b, 0x2a4);
    st<float>(p.b, 0x2a4, float(a >= sf(0.0f) ? fmin_sse(a, b) : b));
    const sf c = ld<float>(p.b, 0x2a8);
    st<float>(p.b, 0x2a8, float(Below(c, sf(0.0f)) ? b : fmin_sse(c, b)));
  } else if (const uint8_t* ent = env.Entity(ld<uint32_t>(p.b, kTarget))) {
    if (const uint8_t* wam = env.FindComp(ent, kWamClass)) {
      sf r = env.ConfigRange(env.ClipLookup(handle), 0x96121a0b);
      bool go = true;
      if (x7 > sf(0.0f)) {
        if (!(r > sf(0.0f))) {
          go = false;
        } else {
          sf q = x9 / x7;
          q = fmax_sse(q, sf(g.one));
          r = q * r;
        }
      }
      if (go && r > sf(0.0f)) env.WamCarry(wam, float(r / sf(ld<float>(p.b, 0x37c))), 0.0f);
    }
  }
  SetPhase(p, 4, env);
}

void AtThrowStep(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  uint8_t* gr = env.Graph();
  (void)gr;
  const sf t = env.GraphTime(0);
  if (p.b[kAtFlags] & 1) return;
  const uint8_t flags = p.b[0x39d];
  const sf x1 = ld<float>(p.b, 0x374);
  if (flags & 2) {
    sf x3;
    if (fabs_bits(x1) > sf(g.epsilon)) {
      x3 = fmin_sse(fmax_sse(t / x1, sf(0.0f)), sf(g.one));
    } else if (Below(t, sf(0.0f))) {
      x3 = 0.0f;
    } else {
      x3 = sf(0.0f) < t ? sf(g.one) : sf(g.half);
    }
    const sf x2 = ld<float>(p.b, 0x364);
    const sf n = (sf(g.one) - x2) * x3 + x2;
    st<float>(p.b, 0x364, float(n));
    env.GraphSetRate(float(n * sf(ld<float>(p.b, 0x37c))), 0);
  } else if (!Below(x1, sf(0.0f)) && (flags & 0x10)) {
    env.Call129a670();
    env.TimeInPhase(0);
    env.GraphSetRate(g.one, 0);
  }
  if (p.b[kAtFlags] & 1) return;
  if (Below(t, sf(ld<float>(p.b, 0x348)))) return;
  env.GraphSetRate(g.one, 0);
  p.b[kAtFlags] |= 1;
  if (p.b[kAtFlags] & 0x20) {
    if (env.HasPose()) {
      env.Pose58(0xa, 2);
      env.Pose58(5, 2);
      env.Pose58(6, 2);
    }
    p.b[kAtFlags] &= 0xdf;
  }
  if (const uint8_t* ent = env.Entity(ld<uint32_t>(p.b, kTarget))) {
    const uint8_t* pk = env.FindComp(ent, kClass_ad96c60);
    const uint8_t* mi = env.FindComp(ent, kMeleeClass);
    if (pk) {
      if (env.Entity(ld<uint32_t>(p.b, 0x30c))) env.Call609b20(pk, ld<uint32_t>(p.b, 0x30c));
      else env.Call609a40(pk, p.b + 0x314);
    }
    if (mi) {
      if (env.Entity(ld<uint32_t>(p.b, 0x30c))) {
        env.CallAffda0(mi, ld<uint32_t>(p.b, 0x30c), ld<uint32_t>(p.b, 0x310));
      } else {
        const sf vx = ld<float>(p.b, 0x314), vz = ld<float>(p.b, 0x31c);
        const float yaw = Atan2(float(vx), float(vz));
        const sf m = fmax_sse(fabs_bits(vx), fabs_bits(vz));
        const sf inv = sf(g.one) / m;
        const sf nx = vx * inv, nz = vz * inv;
        const sf len = SqrtSS(nz * nz + nx * nx);
        const sf horiz = sf(0.0f) < m ? len * m : sf(0.0f);
        const float pitch = Atan2(ld<float>(p.b, 0x318), float(horiz));
        const sf arg = fmin_sse(sf(g.pitchBias) - sf(pitch), sf(g.halfPi));
        env.CallAffd00(mi, FromYawNegPitch(yaw, float(arg), g.one));
      }
    }
  }
  if (const uint8_t* ent = env.Entity(ld<uint32_t>(p.b, kTarget))) {
    env.Call129a0f0();
    if (const uint8_t* wam = env.FindComp(ent, kWamClass)) st<uint32_t>(Mutable(wam), 0x1fc, 1);
    AtPost a = Post(0xa166aa82, env.HeroId());
    a.alt = true, a.hasR9 = true, a.r9Value = ld<uint32_t>(p.b, kTarget), a.a = 1;
    uint8_t* m = env.PostMsg(a);
    MarkTarget(m, ld<uint32_t>(p.b, kTarget));
    st<uint32_t>(m, 0x13c, ld<uint32_t>(p.b, 0x30c));
    m[0x140] = 0;
    OrBits(m, 0xc00);
  }
  if (p.b[0x39d] & 8) {
    if (uint8_t* c = env.Cache228()) env.Call1053990(c);
  }
}

// ---- the yank base's -----------------------------------------------------------------------------------------------------------------------------------

void WebYankBaseVfD8(AndThrowProc& p, AtPhaseEnv& env) {
  const uint8_t cl = p.b[0x2ed];
  if (!(cl & 0x40)) return;
  const uint8_t al = p.b[kFlags2];
  if ((al & 1) && !(cl & 0x80)) return;
  if (al & 4) return;
  if (!NonZero(env.TimeInState())) return;
  uint32_t done = 0, n = ld<uint32_t>(p.b, 0x290);
  for (uint32_t i = 0; n != 0 && i < n;) {
    const size_t off = size_t(i) * 0x50;
    if (p.b[0x14f + off] != 0) {
      done++;
    } else if (const uint8_t* e = env.Entity(env.LocEntityAt(0x100 + off))) {
      const uint32_t id = EntityId(e);
      if (env.ObjHas(id) && !(env.ObjFlags(id) & 0x22)) {
        if (const uint8_t* o = env.ObjFind(id)) {
          if (!env.SelfVfE0(p, o)) {
            env.SelfVf148(p, i, 3);
            p.b[0x14f + off] = 1;
            done++;
          }
        }
      }
    }
    n = ld<uint32_t>(p.b, 0x290);
    i++;
  }
  if (done == n) env.SelfVfE8(p);
}

void WebYankBaseVfF0(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  (void)g;
  if (p.b[kFlags2] & 3) return;
  if (Below(env.TimeInPhase(ld<uint32_t>(p.b, 0x2e0)), sf(ld<float>(p.b, 0x2b0)))) return;
  p.b[kFlags2] |= 1;
  uint8_t any = 0, all = 0;
  for (uint32_t i = 0; i < ld<uint32_t>(p.b, 0x290); i++) {
    const size_t off = size_t(i) * 0x50;
    if (p.b[0x14f + off] != 0) continue;
    const uint8_t* e = env.Entity(env.LocEntityAt(0x100 + off));
    if (!e) continue;
    if (env.FindComp(e, kShotClass)) env.ReleaseHandle(0x140 + off);
    const uint8_t hit = env.SelfVfF8(p, i);
    if (any || hit) any = 1;
    all = i == 0 ? hit : uint8_t(all && hit);
    if (!hit) continue;
    const uint8_t* pk = env.FindComp(e, kPickupClass);
    if (!pk || env.Call37030(pk)[0xa] == 0) env.Call298d3f0(EntityId(e));
    const uint32_t id = EntityId(e);
    AtPost a = Post(0x89a49cb8, id);
    a.hasR9 = true, a.r9Value = id, a.a = 1;
    uint8_t* m = env.PostMsg(a);
    MarkTarget(m, env.HeroId());
  }
  env.SelfVf100(p, any, all);
}

void WebYankBaseVf108(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  uint32_t made = 0;
  if (!(p.b[kFlags2] & 4)) {
    const sf t = env.TimeInPhase(ld<uint32_t>(p.b, 0x2e0));
    uint32_t n = ld<uint32_t>(p.b, 0x290);
    for (uint32_t i = 0; n != 0 && i < n;) {
      const size_t off = size_t(i) * 0x50;
      // the two line events: (time, "after the phase" flag, created flag, mode, handle)
      for (int k = 0; k < 2; k++) {
        const size_t timeAt = k ? 0x29c : 0x294, flagAt = k ? 0x2a0 : 0x298, createdAt = k ? 0x14d : 0x14c, handleAt = k ? 0x148 : 0x144;
        if (p.b[createdAt + off] != 0) continue;
        const sf when = ld<float>(p.b, timeAt);
        if (!(when > sf(g.minusOne)) && !(when < sf(g.minusOne))) continue;  // vucomiss when, -1.0; je skip
        const bool ended = p.b[kFlags2] & 2;
        bool create;
        if (p.b[flagAt] != 0) create = ended ? !Below(t, when) : true;
        else create = ended ? false : !Below(t, when);
        if (!create) continue;
        uint8_t* mgr = env.AddLineMgr(0x100 + off, k ? 0 : 1);
        p.b[createdAt + off] = 1;
        st<uint32_t>(p.b, handleAt + off, ld<uint32_t>(mgr, 0x1c));
        if (p.b[0x14e + off] == 0) {
          env.SelfVf140(p, i, k);
          p.b[0x14e + off] = 1;
        }
        env.SelfVf158(p, mgr);
      }
      // r14b / bpl: set when the handle does not resolve, or when the line's progress is above the epsilon (then r15b = 3)
      uint8_t flagsOut = 0;
      bool first = false, second = false;
      if (p.b[0x14c + off] != 0) {
        void* o = env.HandleObject(ld<uint32_t>(p.b, 0x144 + off));
        if (!o) {
          first = true;
        } else if (sf(env.LineProgress(o)) > sf(g.lineEps)) {
          flagsOut = 3, first = true;
        }
      }
      if (p.b[0x14d + off] != 0) {
        void* o = env.HandleObject(ld<uint32_t>(p.b, 0x148 + off));
        if (!o) {
          second = true;
        } else if (sf(env.LineProgress(o)) > sf(g.lineEps)) {
          flagsOut = 3, second = true;
        }
      }
      if (first && second) {
        env.SelfVf148(p, i, flagsOut);
        made++;
        p.b[0x14f + off] = 1;
      }
      n = ld<uint32_t>(p.b, 0x290);
      i++;
    }
    if (!(p.b[kFlags2] & 1) && made == n) env.SelfVf120(p);
  }
  if (p.b[kFlags2] & 2) return;
  const sf t = env.TimeInPhase(ld<uint32_t>(p.b, 0x2e0));
  sf x1 = ld<float>(p.b, 0x2a4);
  sf x0;
  const sf farTime = g.noEvent;
  if (t > x1) {
    for (uint32_t i = 0; i < ld<uint32_t>(p.b, 0x290); i++)
      if (p.b[0x14e + size_t(i) * 0x50]) env.SelfVf150(p, i, 0, 2);
    st<uint32_t>(p.b, 0x2a4, 0x7149f2ca);
    x1 = farTime;
  }
  x0 = ld<float>(p.b, 0x2a8);
  if (t > x0) {
    const uint32_t n = ld<uint32_t>(p.b, 0x290);
    for (uint32_t i = 0; i < n; i++)
      if (p.b[0x14e + size_t(i) * 0x50]) env.SelfVf150(p, i, 1, 2);
    if (n != 0) x1 = ld<float>(p.b, 0x2a4);
    st<uint32_t>(p.b, 0x2a8, 0x7149f2ca);
    x0 = farTime;
  }
  if (t > x1 && t > x0) {
    for (uint32_t i = 0; i < ld<uint32_t>(p.b, 0x290); i++) {
      const size_t off = size_t(i) * 0x50;
      if (p.b[0x14e + off]) {
        env.SelfVf148(p, i, 2);
        p.b[0x14e + off] = 0;
      }
    }
    if (!(p.b[kFlags2] & 0x20)) env.SelfVf138(p);
  }
}

void WebYankBaseVf34(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  env.GraphTag(0x4548da6, env.SelfVfB8(p, 1));
  env.GraphTag(0xc082b23, ld<uint32_t>(p.b, 0x2e8));
  const uint8_t* inst = nullptr;
  if (!env.GraphClip(ld<uint32_t>(p.b, 0x2d0))) {
    inst = env.ClipLookup(env.GraphRequest(ld<uint32_t>(p.b, 0x2d0), g.minusOne));
    if (inst) {
      st<uint32_t>(p.b, 0x2e0, inst[0x1e]);
      if (!(sf(0.0f) >= sf(ld<float>(p.b, 0x2ac)))) env.ClipEvents(inst, ld<uint32_t>(p.b, 0x2d0), ld<float>(p.b, 0x2ac));
    } else {
      st<uint32_t>(p.b, 0x2e0, 0);
    }
  }
  if (env.SelfVf30(p)) env.EventBus();
  env.SelfVfC0(p, inst);
}

void WebYankBaseVf36(AndThrowProc& p, const AtPhaseGlobals& g, AtPhaseEnv& env) {
  uint8_t al = p.b[kFlags2];
  if (al & 4) return;
  uint32_t clip = ld<uint32_t>(p.b, 0x2d8);
  p.b[kFlags2] = uint8_t((al & 0xfd) | 4);
  bool fromDefault = false;
  if (clip == 0) {
    clip = ld<uint32_t>(p.b, 0x2dc);
    fromDefault = true;
    st<uint32_t>(p.b, 0x2d8, clip);
  }
  if (clip != 0) {
    if (env.GraphReady() && !env.GraphClip(ld<uint32_t>(p.b, 0x2d8))) {
      const uint8_t* inst = env.ClipLookup(env.GraphRequest(ld<uint32_t>(p.b, 0x2d8), g.minusOne));
      p.b[kFlags2] |= 8;
      st<uint32_t>(p.b, 0x2e0, inst ? inst[0x1e] : 0u);
      if (env.SelfVf30(p)) env.EventBus();
    }
  }
  if (fromDefault && !(sf(0.0f) > sf(ld<float>(p.b, 0x2e4)))) {
    const sf t = env.GraphTime(ld<uint32_t>(p.b, 0x2e0));
    env.GraphSetTime(float(fmax_sse(sf(ld<float>(p.b, 0x2e4)), t)), ld<uint32_t>(p.b, 0x2e0));
  }
  env.Lines12a7180();
}

// The small base virtuals the line events use (each is a slot of the yank base; AndThrow's vtable holds these).
bool WebYankBaseVfE0(const uint8_t* o) { return o[0x95] != 0 || o[0xb5] != 0 || o[0xd5] != 0; }  // vf28 +0xe0 0x12a6040

void WebYankBaseVfE8(AndThrowProc& p, AtPhaseEnv& env) { env.SelfVf120(p); }  // vf29 +0xe8 0x12a6060 (a tail call of +0x120)

void WebYankBaseVf100(AndThrowProc& p, uint8_t a, AtPhaseEnv& env) {  // AndThrow vf32 +0x100 0x1299810: the end when the first flag is clear
  if (!a) env.SelfVf120(p);
}

void WebYankBaseVf138(AndThrowProc& p, AtPhaseEnv& env) {  // vf39 +0x138 0x12a6bc0: hands the pose object back
  if (!(p.b[kFlags2] & 0x10) || !env.HasPose()) return;  // without the pose object the flag stays
  env.Pose58(1, 3);
  p.b[kFlags2] &= 0xef;
}

void WebYankBaseVf148(AndThrowProc& p, uint32_t i, uint8_t v, AtPhaseEnv& env) {  // vf41 +0x148 0x12a6cd0: vf150 for both events
  env.SelfVf150(p, i, 0, v);
  env.SelfVf150(p, i, 1, v);
}

}  // namespace msm2::state
