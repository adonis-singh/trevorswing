// The Web Whip's instance virtuals (msm2/state_web_yank_virtuals.h) from the disassembly. Strict float arithmetic (sf) in the operand order of the code.
#include <cstring>

#include "msm2/state_web_yank_virtuals.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
// vucomiss against 0 then je / jne: only an ordered, unequal value counts as nonzero.
bool NonZero(float f) { return f > 0.0f || f < 0.0f; }
uint32_t EntityId(const uint8_t* e) { return uint32_t(ld<uint16_t>(e, 8) & 0x7ff) << 20 | (ld<uint32_t>(e, 0xc) & 0xfffff); }

constexpr uint32_t kHitReactClass = 0xadf08f0, kWeaponComp = 0xad92610, kMeleeClass = 0xae90a30, kClass_c1dfe30 = 0xc1dfe30, kClass_b21eb90 = 0xb21eb90;
constexpr size_t kLoc0 = 0x100;
size_t LocOffset(uint32_t i) { return kLoc0 + size_t(i) * 0x50; }
}  // namespace

// 0x129a2d0: the yank duration from the distance to the target, the config block at +0x320 (+0x330 when +0x39c bit 3) and the rate +0x378.
float AtYankDuration(AndThrowProc& p, const WyvGlobals& g, WyvEnv& env) {
  const uint8_t* tgt = env.Entity(ld<uint32_t>(p.b, 0x308));
  const size_t base = (p.b[kAtFlags] & 8) ? 0x330 : 0x320;
  const sf a = ld<float>(p.b, base), b = ld<float>(p.b, base + 4), c = ld<float>(p.b, base + 8), d = ld<float>(p.b, base + 0xc);
  sf dist = 0.0f;
  if (tgt) {
    const Vec3 t = env.EntityPosition(tgt);
    const Vec3 s = env.ActorPosition(p);
    const sf dy = sf(s.y) - sf(t.y), dx = sf(s.x) - sf(t.x), dz = sf(s.z) - sf(t.z);
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
    const sf inv = sf(g.one) / m;
    const sf u1 = inv * dy, u3 = inv * dz, u2 = inv * dx;
    sf q = u1 * u1 + u2 * u2;
    q = q + u3 * u3;
    const sf len = SqrtSS(q) * m;
    dist = sf(0.0f) < m ? len : sf(0.0f);
  }
  const sf x2 = b - a;
  sf r;
  if (fabs_bits(x2) > sf(g.epsilon)) {
    r = fmin_sse(fmax_sse((dist - a) / x2, sf(0.0f)), sf(g.one));
  } else if (dist >= a) {
    r = a < dist ? sf(g.one) : sf(g.half);
  } else {
    r = 0.0f;
  }
  sf t = (d - c) * r + c;
  const sf rate = ld<float>(p.b, 0x378);
  if (rate > sf(0.0f)) t = rate * t;
  const sf res = fmax_sse((sf(g.one) - sf(ld<float>(p.b, 0x340))) * t + sf(ld<float>(p.b, 0x370)), t);
  st<float>(p.b, 0x344, float(res));
  return float(res);
}

// 0x1299f50: the melee target is told to start the whip (the lambda of the hit test).
bool AtWeaponHit(AndThrowProc& p, const uint8_t* tgt, const uint8_t* second, const WyvGlobals& g, WyvEnv& env) {
  if (!tgt) return false;
  const uint8_t* mi = env.FindComp(tgt, kMeleeClass);
  if (!mi) return false;
  if (!env.MiReady(mi)) return false;
  env.MiSetF(mi, ld<float>(env.HeroConfig(p), 0xd10));
  const uint32_t cls = (p.b[kAtFlags2] & 2) ? ld<uint32_t>(p.b, 0x354) : ld<uint32_t>(p.b, 0x388);
  const uint32_t hero = env.HeroId(p);
  const float dur = AtYankDuration(p, g, env);
  env.MiStart(mi, hero, dur, cls);
  if (const uint8_t* c = env.FindComp(tgt, kClass_c1dfe30)) env.Call323de00(c);
  if (second) {
    const uint32_t data[2] = {env.HeroId(p), EntityId(tgt)};
    env.AddComponent(second, kClass_b21eb90, data, 2);
  }
  return true;
}

// vf31 +0xf8 0x1299360: the hit test of the line event i.
bool AtVfF8(AndThrowProc& p, uint32_t i, const WyvGlobals& g, WyvEnv& env) {
  if (p.b[0x2ec] & 4) return false;
  const size_t loc = LocOffset(i);
  const uint8_t* ent = env.Entity(env.LocEntityAt(loc));
  if (!ent) return false;
  const uint8_t* tgt = env.Entity(ld<uint32_t>(p.b, 0x308));
  if (AtWeaponHit(p, tgt, nullptr, g, env)) return true;
  if (!env.FindComp(ent, kHitReactClass)) return false;
  if (ld<uint32_t>(p.b, kAtKind) == 0x13) {
    const Vec3 entPos = env.EntityPosition(ent);
    const Vec3 ep = env.EntityPosition(ent);
    const Vec3 sp = env.ActorPosition(p);
    sf dz = sf(sp.z) - sf(ep.z), dx = sf(sp.x) - sf(ep.x);
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
    if (m > sf(0.0f)) {
      const sf inv = sf(g.one) / m;
      dz = dz * inv;
      dx = dx * inv;
      const sf len = SqrtSS(dx * dx + dz * dz);
      const sf inv2 = sf(g.one) / len;
      dz = dz * inv2;
      dx = dx * inv2;
    }
    const Vec3 dir{float(dx), 0.0f, float(dz)};
    const Vec3 neg{float(FlipSign(dx)), float(FlipSign(sf(0.0f))), float(FlipSign(dz))};
    const uint32_t id = EntityId(ent);
    const uint32_t hero = env.HeroId(p);
    env.Call_be0e90(id, ld<uint32_t>(p.b, kAtKind), hero, dir, entPos, neg);
    const uint8_t* first = nullptr;
    const uint8_t* other = nullptr;
    if (env.LocQuery(loc, 0) == 1) first = env.Entity(env.LocHandle(loc, 0));
    if (env.LocQuery(loc, 1) == 1) other = env.Entity(env.LocHandle(loc, 1));
    if (tgt == first) first = other;
    const uint8_t* second = first == tgt ? nullptr : first;
    uint8_t* ev = env.EventBegin();
    st<uint32_t>(ev, 0x2c, env.HeroId(p));
    st<uint32_t>(ev, 0x178, ld<uint32_t>(p.b, kAtKind));
    uint64_t f8 = ld<uint64_t>(ev, 8) | 0x4002, f18 = ld<uint64_t>(ev, 0x18) | 0x4002;
    if (tgt) {
      st<uint32_t>(ev, 0x17c, EntityId(tgt));
      f8 |= 1ull << 15, f18 |= 1ull << 15;
    }
    st<float>(ev, 0x168, 0.0f), st<float>(ev, 0x16c, 0.0f), st<float>(ev, 0x170, 0.0f);
    st<uint64_t>(ev, 0x148, ld<uint64_t>(ev, 0x148) | 7);
    st<uint64_t>(ev, 0x158, ld<uint64_t>(ev, 0x158) | 7);
    ev[0x138] = 1;
    ev[0x180] = 0;
    st<uint64_t>(ev, 8, f8 | 0x10200);
    st<uint64_t>(ev, 0x18, f18 | 0x10200);
    env.EventPost(ev, id);
    const bool again = AtWeaponHit(p, tgt, second, g, env);
    env.EventEnd(ev);
    return again;
  }
  if (const uint8_t* c = env.FindComp(ent, kWeaponComp)) {
    if (ld<uint32_t>(c, 0x48) != env.HeroId(p)) return false;
    env.Call29ba570(c);
  }
  const uint32_t id = EntityId(ent);
  const uint32_t hero = env.HeroId(p);
  env.Call_be0df0(id, ld<uint32_t>(p.b, kAtKind), hero);
  uint8_t* nc = env.AddComponent(ent, kWeaponComp, nullptr, 0);
  st<uint32_t>(nc, 0x48, env.HeroId(p));
  st<uint32_t>(nc, 0x50, ld<uint32_t>(p.b, 0x388));
  st<float>(nc, 0x54, AtYankDuration(p, g, env));
  st<uint32_t>(nc, 0x4c, 0);
  st<uint32_t>(p.b, 0x2f4, ld<uint32_t>(nc, 0x1c));
  return true;
}

// base vf25 0x12a5c90: the clip's event times (+0x2a4 / +0x2a8, a negative one takes the default or the first) and the yank speed (+0x2b0).
void WebYankBaseVfC8(AndThrowProc& p, const uint8_t* clip, const WyvGlobals& g, WyvEnv& env) {
  float a = ld<float>(p.b, 0x2a4), b = ld<float>(p.b, 0x2a8);
  env.Call11609d0(p, clip, &a, &b);
  st<float>(p.b, 0x2a4, a), st<float>(p.b, 0x2a8, b);
  const sf a2 = ld<float>(p.b, 0x2a4);
  const sf t = a2 < sf(0.0f) ? sf(g.defaultTime) : a2;
  const sf b2 = ld<float>(p.b, 0x2a8);
  st<float>(p.b, 0x2a8, float(b2 < sf(0.0f) ? t : b2));
  st<float>(p.b, 0x2a4, float(t));
  const float v = clip ? env.ConfigRange(p, clip, 0x89a49cb8) : env.ConfigValue(p, 0x89a49cb8);
  st<float>(p.b, 0x2b0, float(fmax_sse(sf(v), sf(0.0f))));
}

// AndThrow vf25 +0xc8 0x1298fa0.
void AtVfC8(AndThrowProc& p, const uint8_t* clip, const WyvGlobals& g, WyvEnv& env) {
  WebYankBaseVfC8(p, clip, g, env);
  float a = g.minusOne, b = g.minusOne;
  env.Call11609d0(p, clip, &a, &b);
  st<float>(p.b, 0x2a4, sf(a) >= sf(0.0f) ? ld<float>(p.b, 0x2a4) : g.noEvent);
  st<float>(p.b, 0x2a8, sf(b) >= sf(0.0f) ? ld<float>(p.b, 0x2a8) : g.noEvent);
  const uint32_t cls = (p.b[kAtFlags2] & 2) ? ld<uint32_t>(p.b, 0x354) : ld<uint32_t>(p.b, 0x388);
  const uint32_t h = env.GraphClipHandle(p, cls);
  if (const uint8_t* c = env.ClipLookup(h)) {
    st<float>(p.b, 0x370, env.ConfigRange(p, c, 0x96121a0b));
    env.GraphCall28cc150(p, h);
  }
  const sf x = ld<float>(p.b, 0x370);
  const sf y = x < sf(0.0f) ? sf(g.defaultRate) : x;
  st<float>(p.b, 0x370, float(y));
  const sf rate = ld<float>(p.b, 0x378);
  if (rate > sf(0.0f)) st<float>(p.b, 0x370, float(rate * y));
}

// base vf23 +0xb8 0x12a5a50: the graph state hash for a line approaching from the hero's side (v: the second set of states).
uint32_t WebYankBaseVfB8(AndThrowProc& p, uint8_t v, const WyvGlobals& g, WyvEnv& env) {
  switch (g.graphMode) {
    case 0: return 0x3444af63;
    case 1: return 0xa97bead5;
    case 2: return 0xeef2044b;
    case 3: return 0x13eb3383;
    default: break;
  }
  const uint8_t* t = env.ActorTransform(p);
  const Vec3 origin{ld<float>(t, 0x20), ld<float>(t, 0x24), ld<float>(t, 0x28)};
  Vec3 a = origin;
  const Vec3 b = origin;
  const bool fromInstance = !(p.b[0x2ec] & 2) && (NonZero(ld<float>(p.b, 0x2b8)) || NonZero(ld<float>(p.b, 0x2bc)) || NonZero(ld<float>(p.b, 0x2c0)));
  if (fromInstance) {
    a = {ld<float>(p.b, 0x2b8), ld<float>(p.b, 0x2bc), ld<float>(p.b, 0x2c0)};
  } else if (env.Entity(env.LocEntityAt(kLoc0))) {
    a = env.LocPosition(p, kLoc0, a);
  }
  const sf deg = sf(env.Angle(b, a)) * sf(g.toDegrees);
  if (deg > sf(g.deg135)) return v ? 0x9d82066c : 0xa97bead5;
  if (!(deg >= sf(g.degMinus135))) return v ? 0x609b31a4 : 0xa97bead5;
  if (!(deg >= sf(g.degMinus45))) return 0xeef2044b;
  return deg > sf(g.deg45) ? 0x13eb3383 : 0x3444af63;
}

// base vf24 +0xc0 0x12a5c10: the line events' times from the clip; when both are unset the first is 0.2 (0 for the ground yank's clip class).
void WebYankBaseVfC0(AndThrowProc& p, const uint8_t* clip, const WyvGlobals& g, WyvEnv& env) {
  float a = ld<float>(p.b, 0x294), b = ld<float>(p.b, 0x29c);
  env.ClipTimes(p, clip, &a, &b);
  st<float>(p.b, 0x294, a), st<float>(p.b, 0x29c, b);
  const sf x = fmax_sse(sf(ld<float>(p.b, 0x294)), sf(ld<float>(p.b, 0x29c)));
  if (!(x >= sf(0.0f))) st<float>(p.b, 0x294, ld<uint32_t>(p.b, 0x2d0) == 0x47a89bf8 ? 0.0f : g.lineTime);
}

// base vf40 +0x140 0x12a6c00.
void WebYankBaseVf140(AndThrowProc& p, uint32_t i, uint8_t v, WyvEnv& env) {
  const size_t loc = LocOffset(i);
  if (env.LocQuery(loc, v) == 2) return;
  const uint8_t* ent = env.Entity(env.LocEntityAt(loc));
  if (!ent) return;
  const uint8_t q = env.LocQuery(loc, v);
  const uint32_t id = EntityId(ent);
  const uint32_t hero = env.HeroId(p);
  env.Call_be0df0(id, q == 1 ? 0x10 : 0xf, hero);
}

// base vf42 +0x150 0x12a6d20: ends the line event handle a of the location i (b: 3 and 4 flag the message).
void WebYankBaseVf150(AndThrowProc& p, uint32_t i, uint8_t a, uint8_t b, WyvEnv& env) {
  const size_t slot = 0x144 + size_t(i) * 0x50 + size_t(a) * 4;
  if (ld<uint32_t>(p.b, slot) != 0) {
    const uint32_t hero = env.HeroId(p);
    AtPost post{};
    post.key = 0x3ebe6b0c, post.hero = hero, post.hasR9 = true, post.r9Value = hero, post.a = 1;
    uint8_t* m = env.PostMsg(post);
    m[0x138] = b == 3;
    m[0x139] = b == 4;
    st<uint64_t>(m, 8, ld<uint64_t>(m, 8) | 0x600);
    st<uint64_t>(m, 0x18, ld<uint64_t>(m, 0x18) | 0x600);
  }
  if (void* o = env.HandleObject(ld<uint32_t>(p.b, slot))) {
    env.Call1034720(o);
    st<uint32_t>(p.b, slot, 0);
  }
}

// AndThrow vf41 +0x148 0x1299190.
void AtVf148(AndThrowProc& p, uint32_t i, uint8_t v, WyvEnv& env) {
  env.BaseVf148(p, i, v);
  if (void* o = env.HandleObject(ld<uint32_t>(p.b, 0x2f0))) env.Call1032fc0(o);
}

// AndThrow vf43 +0x158 0x12990f0.
void AtVf158(AndThrowProc& p, const uint8_t* line, WyvEnv& env) {
  if (!line) return;
  const uint8_t* cache = ld<const uint8_t*>(p.b, kAtCache);
  const uint8_t* cfg = env.SwingConfig(ld<const uint8_t*>(cache, 0x80));
  if (!cfg) return;
  const uint8_t* mgr = ld<const uint8_t*>(cache, 0x2e8);
  const uint32_t id = ld<uint32_t>(line, 0xb4);
  env.Call_ab3060(mgr, id, ld<float>(cfg, 0xba0));
  env.Call_ab3010(mgr, id, ld<float>(cfg, 0xba4));
  env.Call_ab30b0(mgr, id, 1);
}

}  // namespace msm2::state
