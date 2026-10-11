// HeroStateWebYankGeneric's instance virtuals and the yank base's functions it shares (msm2/state_web_yank_generic_virtuals.h) from the disassembly. Strict float
// arithmetic (sf) in the operand order of the code; vmaxss / vminss keep the order (dst = src1 op src2).
#include <cstring>

#include "msm2/state_web_yank_generic_virtuals.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
uint32_t EntityId(const uint8_t* e) { return uint32_t(ld<uint16_t>(e, 8) & 0x7ff) << 20 | (ld<uint32_t>(e, 0xc) & 0xfffff); }
void OrQ(uint8_t* b, size_t off, uint64_t v) { st<uint64_t>(b, off, ld<uint64_t>(b, off) | v); }
// 0x3129560: the vector turned about +Y by the angle.
Vec3 TurnY(const Vec3& v, float ang) {
  float s, c;
  SinCos(&s, &c, ang);
  const sf z = sf(v.z) * sf(c) - sf(v.x) * sf(s);
  const sf x = sf(v.x) * sf(c) + sf(v.z) * sf(s);
  return {float(x), v.y, float(z)};
}
// The horizontal unit vector of (dx, dz) as the code computes it (max-abs scale, then the length): nothing when the largest component is not above zero.
// v43 is the operand order of 0x12b1520 (z squared first, and inv2 * x); 0x12b17c0 has x squared first and x * inv2.
void UnitXZ(sf& dx, sf& dz, sf m, sf one, bool v43) {
  if (!(m > sf(0.0f))) return;
  const sf inv = one / m;
  dz = inv * dz;
  dx = inv * dx;
  const sf q = v43 ? dz * dz + dx * dx : dx * dx + dz * dz;
  const sf inv2 = one / SqrtSS(q);
  if (v43) {
    dx = inv2 * dx;
    dz = inv2 * dz;
  } else {
    dz = dz * inv2;
    dx = dx * inv2;
  }
}
constexpr size_t kLoc0 = 0x100;
size_t LocOff(uint32_t i) { return kLoc0 + size_t(i) * 0x50; }
constexpr uint32_t kMarkerHolder = 0xb1f1920, kComp_ae95e00 = 0xae95e00;
}  // namespace

// 0xfc5430: the header cleared and the eight records {0, 0, -1e30 (0xf149f2ca), +1e30 (0x7149f2ca), 1.0, 0, 0}.
void WgListInit(WgList& l) {
  uint8_t* b = l.b;
  st<uint64_t>(b, 0, 0);
  for (size_t k = 0; k < 8; k++) {
    uint8_t* r = b + 8 + k * 0x20;
    st<uint32_t>(r, 0, 0);
    r[4] = 0;
    st<uint32_t>(r, 8, 0xf149f2ca);
    st<uint32_t>(r, 0xc, 0x7149f2ca);
    st<uint64_t>(r, 0x10, 0x3f800000);
    st<uint64_t>(r, 0x18, 0);
  }
}

// vf20 0x12b0fb0: the line event of the location of the entity `msg` names arrived.
void WgVf20(uint8_t* p, const uint8_t* msg, WgvEnv& env) {
  if (!msg) return;
  const uint32_t id = EntityId(msg);
  uint32_t i = 0;
  if (ld<uint32_t>(p, 0x290) == 0) return;
  for (;;) {
    if (env.LocEntityAt(p, LocOff(i)) == id) break;
    i++;
    if (!(i < ld<uint32_t>(p, 0x290))) return;
  }
  p[0x321 + i] = 1;
  if (p[0x31c + i] != 0x87) return;
  uint8_t* ev = env.AttackBegin2(id, 0x88, env.HeroId(p));
  st<uint32_t>(ev, 0x160, ld<uint32_t>(ev, 0x160) | 0x40000000);
  OrQ(ev, 8, 0x80000);
  OrQ(ev, 0x18, 0x80000);
  const uint8_t* cache = ld<const uint8_t*>(p, 0xf0);
  uint8_t* mgr = ld<uint8_t*>(cache, 0x308) ? const_cast<uint8_t*>(ld<const uint8_t*>(cache, 0x308)) : nullptr;
  if (!mgr) mgr = env.AddComponent(ld<const uint8_t*>(p, 0x10), kMarkerHolder);
  env.Call_f18880(mgr, id);
}

// vf21 0x12b10c0: the look limits, the clip classes and (kind 0x5d) the graph's grip value.
void WgVf21(uint8_t* p, WgvEnv& env) {
  env.BaseLook(p);
  const uint32_t a = ld<uint32_t>(p, 0x300);
  st<uint32_t>(p, 0x2d0, a ? a : 0x47a89bf8);
  const uint32_t b = ld<uint32_t>(p, 0x304);
  st<uint32_t>(p, 0x2d4, b ? b : 0xcf7556d3);
  const uint8_t* cache = ld<const uint8_t*>(p, 0xf0);
  const uint8_t* cfg = env.HeroConfig(cache);
  st<uint32_t>(p, 0x2ac, ld<uint32_t>(cfg, 0xbf0));
  if (p[0x31c] != 0x5d) return;
  st<uint32_t>(p, 0x2d4, 0x974dc1b7);
  env.GraphTag(ld<const uint8_t*>(cache, 0x50), 0x8431ef8c, uint32_t(p[0x32c] & 1) | 0x232);
}

// base vf22 0x12a5a10: the entry continuation by the ground-mode flag, then the two entry functions.
void WebYankBaseVf22(uint8_t* p, WgvEnv& env) {
  if (p[0x2ec] & 2) {
    env.SelfVf110(p);
  } else {
    env.SelfVf118(p);
  }
  env.EntryMessage(p);
  env.EntryLines(p);
}

// vf22 0x12b1160
void WgVf22(uint8_t* p, const WgvGlobals& g, WgvEnv& env) {
  WebYankBaseVf22(p, env);
  const uint8_t kind = p[0x31c];
  if (kind == 0x5d) {
    if (g.noPerkDebug) p[0x2ed] |= 0xc0;
  } else if (kind == 0x5c) {
    p[0x2ed] |= 0x40;
  }
}

// vf23 +0xb8 0x12b1780: the graph state hash of the grip modes of kind 0x5d, else the base's.
uint32_t WgVfB8(uint8_t* p, uint8_t v, WgvEnv& env) {
  if (p[0x31c] == 0x5d) {
    const uint32_t mode = ld<uint32_t>(p, 0x328);
    if (mode == 2) return 0xeef2044b;
    if (mode == 1) return 0x13eb3383;
    if (mode == 3) return 0x3444af63;
  }
  return env.BaseVfB8(p, v);
}

// vf28 +0xe0 0x12b1700 (the base's 0x12a6040 reads o+0x95 / 0xb5 / 0xd5)
bool WgVfE0(const uint8_t* p, const uint8_t* o, const WgvGlobals& g) {
  if (p[0x31c] == 0x5d && g.noPerkDebug && o[0x135] == 0) return false;
  return o[0x95] != 0 || o[0xb5] != 0 || o[0xd5] != 0;
}

// vf29 +0xe8 0x12b1730
void WgVfE8(uint8_t* p, const WgvGlobals& g, WgvEnv& env) {
  if (!(p[0x2ec] & 1)) env.SelfVf120(p);  // the base's 0x12a6060 is a tail call of vf +0x120
  if (g.noPerkDebug) {
    const uint8_t f = p[0x2ed];
    if (f & 0x80) p[0x2ed] = f & 0x7f;
  }
}

// vf31 +0xf8 0x12b17c0: the hit test of the line event i: the reaction event to the target (the camera hit pause, the attack record, kinds 0xd / 0x11 the knock-back message).
bool WgVfF8(uint8_t* p, uint32_t i, const WgvGlobals& g, WgvEnv& env) {
  const uint8_t* ent = env.Entity(env.LocEntityAt(p, LocOff(i)));
  if (!ent) return false;
  const uint8_t* cache = ld<const uint8_t*>(p, 0xf0);
  const uint8_t* c228 = ld<const uint8_t*>(cache, 0x228);
  const Vec3 ep = env.EntityPosition(ent);
  const Vec3 sp = env.ActorPosition(p);
  sf dz = sf(sp.z) - sf(ep.z), dx = sf(sp.x) - sf(ep.x);
  const sf m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), sf(0.0f)));
  UnitXZ(dx, dz, m, sf(g.one), false);
  Vec3 dir{float(dx), 0.0f, float(dz)};
  const uint8_t kind = p[0x31c + i];
  if (kind == 0x5d) {
    const uint8_t* cfg = env.HeroConfig(cache);
    const uint32_t mode = ld<uint32_t>(p, 0x328);
    if (mode == 1 || mode == 2) dir = TurnY(dir, float(sf(ld<float>(cfg, 0xcbc)) * sf(mode == 1 ? g.negDegToRad : g.degToRad)));
    if (env.SelfVf30(p)) {
      const uint8_t* bus = ld<const uint8_t*>(cache, 0x110);
      uint8_t msg[0x60];
      env.HitPauseInit(msg);
      st<uint32_t>(msg, 4, env.LocEntityAt(p, kLoc0));
      st<float>(msg, 0x4c, g.one);
      st<float>(msg, 0x48, 0.0f);
      uint8_t cl = msg[0x58] | 3;
      msg[0x59] |= 9;
      sf a7 = g.one, a2 = 0.0f;
      if (const uint8_t* tr = env.ActorMatrix(p)) {
        const sf w = ld<float>(tr, 0x78);
        if (w > sf(0.0f)) {
          const sf inv = sf(g.one) / w;
          a7 = inv * sf(ld<float>(tr, 0x28));
          a2 = inv * sf(ld<float>(tr, 0x20));
        } else {
          a7 = sf(0.0f) * sf(ld<float>(tr, 0x28));
          a2 = sf(0.0f) * sf(ld<float>(tr, 0x20));
        }
      }
      const bool left = a7 * sf(dir.x) - a2 * sf(dir.z) > sf(0.0f);
      cl |= left ? 0x18 : 0x24;
      msg[0x58] = cl;
      void* h = env.HandleObject(bus + 0x64);
      env.HitPausePost(h, msg);
      void* sink = env.Sink(bus);
      env.PostTransition(sink, 0xcf8cf71b, env.HeroId(p), "Hero::HeroStateWebYankGeneric::TriggerTargetReaction");
      env.GroupSet(sink, left ? 2u : 1u);
    }
  }
  if (ld<uint32_t>(p, 0x2f0) != 1 && i == 0) env.Call1053990(c228);
  const Vec3 neg{float(FlipSign(sf(dir.x))), float(FlipSign(sf(dir.y))), float(FlipSign(sf(dir.z)))};
  const uint32_t id = EntityId(ent);
  uint8_t* atk = env.AttackBegin(id, kind, env.HeroId(p), dir, ep, neg);
  env.AttackSetMove(atk, ld<uint32_t>(p, 0x1c));
  env.AttackCustom(atk, 1, 0, 1, 0, 2);
  if (uint8_t(kind - 0xd) & 0xfb) return true;
  AtPost a{};
  a.key = 0x4584b172, a.hero = env.HeroId(p), a.hasR9 = true, a.r9Value = EntityId(ent), a.a = 1;
  uint8_t* ev = env.PostEventF080(a);
  st<float>(ev, 0x168, dir.x);
  OrQ(ev, 0x148, 1);
  OrQ(ev, 0x158, 1);
  st<float>(ev, 0x16c, float(sf(dir.y) + sf(g.quarter)));
  OrQ(ev, 0x148, 2);
  OrQ(ev, 0x158, 2);
  st<float>(ev, 0x170, dir.z);
  OrQ(ev, 0x148, 4);
  OrQ(ev, 0x158, 4);
  st<uint32_t>(ev, 0x178, kind);
  OrQ(ev, 8, 0x4000);
  OrQ(ev, 0x18, 0x4000);
  env.Call145a610(ld<const uint8_t*>(p, 0x10), 0xb, ent);
  return true;
}

// vf32 +0x100 0x12b1c90
void WgVf100(uint8_t* p, uint8_t a) {
  if (!a) p[0x2ec] |= 4;
}

// vf34 +0x110 0x12b11a0
void WgVf110(uint8_t* p, WgvEnv& env) {
  env.BaseVf34(p);
  env.StateSet(p + 0x2f4, 0);
}

// base vf35 0x12a6910: the grip clip's request and the entry values.
void WebYankBaseVf35(uint8_t* p, const WgvGlobals& g, WgvEnv& env) {
  const uint8_t* cache = ld<const uint8_t*>(p, 0xf0);
  const uint8_t* graph = ld<const uint8_t*>(cache, 0x50);
  p[0x2ec] &= 0xfd;
  const uint32_t h = env.SelfVfB8(p, (p[0x2ed] >> 3) & 1);
  env.GraphTag(graph, 0x4548da6, h);
  env.GraphTag(graph, 0xc082b23, ld<uint32_t>(p, 0x2e8));
  const uint32_t handle = env.GraphRequest(graph, ld<uint32_t>(p, 0x2d4), g.minusOne);
  const uint8_t* clip = env.ClipLookup(handle);
  st<uint32_t>(p, 0x2e0, clip ? clip[0x1e] : 0u);
  st<float>(p, 0x2b4, env.ClipRange(ld<const uint8_t*>(p, 0x10), clip, 0x3bff28c9));
  env.SelfVfC8(p, clip);
  env.SelfVf128(p, clip);
  if (env.SelfVf30(p)) env.EventBus(ld<const uint8_t*>(cache, 0x110));
  env.BaseLines(p);
}

// vf35 +0x118 0x12b1ce0: the start of the pull; every location gets the message of its kind.
void WgVf118(uint8_t* p, const WgvGlobals& g, WgvEnv& env) {
  env.BaseVf35(p);
  const uint8_t* cache = ld<const uint8_t*>(p, 0xf0);
  if (ld<uint32_t>(p, 0x290) != 0) {
    uint32_t i = 0;
    do {
      AtPost a{};
      a.key = 0x20cc2891, a.hero = env.HeroId(p), a.f = 1;
      uint8_t* ev = env.PostEventEea0(a);
      st<uint32_t>(ev, 0x138, env.LocEntityAt(p, LocOff(i)));
      OrQ(ev, 8, 0x200);
      OrQ(ev, 0x18, 0x200);
      st<uint32_t>(ev, 0x13c, ld<uint32_t>(p, 0x2f0));
      OrQ(ev, 8, 0x400);
      OrQ(ev, 0x18, 0x400);
      st<uint32_t>(ev, 0x140, p[0x31c + i]);
      OrQ(ev, 8, 0x800);
      OrQ(ev, 0x18, 0x800);
      const uint8_t k = p[0x31c + i];
      const uint32_t code = k == 0x5d ? 7 : (k == 0x5c ? 9 : 6);
      const uint8_t* actor = ld<const uint8_t*>(p, 0x10);
      env.Call145a610(actor, code, env.Entity(env.LocEntityAt(p, LocOff(i))));
      i++;
    } while (i < ld<uint32_t>(p, 0x290));
  }
  if (p[0x31c] == 0x87) {
    const uint8_t* graph = ld<const uint8_t*>(cache, 0x50);
    const uint8_t* clip = env.ClipLookup(env.GraphHandle(graph));
    const uint8_t* actor = ld<const uint8_t*>(p, 0x10);
    float range = env.ClipRange(actor, clip, 0x2bb08463);
    if (!(range >= 0.0f)) range = ld<float>(p, 0x2b4);
    env.ScopeBegin();
    const uint8_t* tr = env.ActorMatrix(p);
    if (tr && tr[0x5f] != 0) tr = nullptr;
    const uint64_t token = env.ScopeToken();
    env.ClipEventCall(clip, g.axes, tr, range, 0xa8a6e397, token);
    for (uint32_t j = 0; ld<uint32_t>(p, 0x290) != 0 && j < ld<uint32_t>(p, 0x290); j++) {
      if (p[0x31c + j] != 0x87) continue;
      const uint8_t* marker = static_cast<const uint8_t*>(env.HandleObject(p + 0x308 + size_t(j) * 4));
      if (!marker) continue;
      const uint8_t* b = env.ActorBasis(p);
      const sf a = ld<float>(g.axes, 0x30), bb = ld<float>(g.axes, 0x34), c = ld<float>(g.axes, 0x38);
      const sf x = (bb * sf(ld<float>(b, 0x10)) + a * sf(ld<float>(b, 0))) + c * sf(ld<float>(b, 0x20));
      const sf y = (bb * sf(ld<float>(b, 0x14)) + a * sf(ld<float>(b, 4))) + c * sf(ld<float>(b, 0x24));
      const sf z = (bb * sf(ld<float>(b, 0x18)) + a * sf(ld<float>(b, 8))) + c * sf(ld<float>(b, 0x28));
      env.MarkerSetVec(marker, {float(x), float(y), float(z)});
    }
    env.ScopeEnd();
  }
  env.StateSet(p + 0x2f4, 1);
}

// vf37 +0x128 0x12b11f0: the clip's event list the grip and pull speeds go to (3b5da0): up to eight entries {0, from, to, speed} after the header.
void WgVf128(uint8_t* p, const uint8_t* clip, const WgvGlobals& g, WgvEnv& env) {
  if (!clip) return;
  const uint8_t* cache = ld<const uint8_t*>(p, 0xf0);
  const uint8_t* cfg = env.HeroConfig(cache);
  const uint8_t* actor = ld<const uint8_t*>(p, 0x10);
  WgList list;
  auto count = [&]() { return ld<int32_t>(list.b, 4); };
  auto add = [&](float from, float to, float speed) {
    const int32_t n = count();
    uint8_t* rec = list.b + 8 + size_t(n) * 0x20;
    st<uint32_t>(rec, 0, 0);
    st<float>(rec, 8, from);
    st<float>(rec, 0xc, to);
    st<float>(rec, 0x10, speed);
    st<int32_t>(list.b, 4, n + 1);
  };
  if (p[0x31c] == 0x5d) {
    WgListInit(list);
    st<uint32_t>(list.b, 0, ld<uint32_t>(clip, 0));
    const bool bit = p[0x32c] & 1;
    const sf a = ld<float>(cfg, bit ? 0xc74 : 0xc5c), b = ld<float>(cfg, bit ? 0xc6c : 0xc54);
    if (a > sf(0.0f) && count() < 8) add(0.0f, ld<float>(p, 0x2b0), float(a));
    if (b > sf(0.0f)) {
      const sf f2a8 = ld<float>(p, 0x2a8);
      const sf t0 = a >= sf(0.0f) ? (f2a8 - sf(ld<float>(p, 0x2b0))) + a : f2a8;
      const sf rest = b - t0;
      sf end = f2a8;
      if (!(end >= sf(0.0f))) end = ld<float>(clip, 0x400);
      const sf from = fmin_sse(sf(ld<float>(p, 0x2b0)) + sf(g.pointThree), end);
      if (count() < 8) add(float(from), float(end), float(fmax_sse((end - from) + rest, sf(0.0f))));
      if (count() > 0) env.ListSend(actor, list);
    }
    if (bit) {
      const sf f2b0 = ld<float>(p, 0x2b0);
      const sf v1 = (f2b0 + sf(ld<float>(p, 0x2a8))) * sf(g.half);
      const sf v2 = f2b0 + sf(ld<float>(p, 0x2a4));
      st<float>(p, 0x2a8, float(v1));
      st<float>(p, 0x2a4, float(v2 * sf(g.half)));
    }
    return;
  }
  const sf f6 = ld<float>(cfg, 0xbfc), f7 = ld<float>(cfg, 0xbf4);
  WgListInit(list);
  st<uint32_t>(list.b, 0, ld<uint32_t>(clip, 0));
  if (f7 > sf(0.0f)) {
    float x = ld<float>(p, 0x2b4);
    if (!(sf(x) >= sf(0.0f))) x = ld<float>(clip, 0x400);
    if (count() < 8) add(0.0f, x, float(f7));
  }
  if (f6 > sf(0.0f)) {
    const sf f2b0 = ld<float>(p, 0x2b0);
    if (f2b0 > sf(0.0f) && count() < 8) add(0.0f, float(f2b0), float(f6));
  }
  if (count() > 0) env.ListSend(actor, list);
}

// vf42 +0x150 0x12b1cc0: the second flag word 2 becomes 4 for the pull of the lower ground mode (+0x32c bit 0).
void WgVf150(uint8_t* p, uint32_t i, uint8_t a, uint8_t b, WgvEnv& env) {
  if (b == 2) b = (p[0x32c] & 1) ? 4 : 2;
  env.BaseVf150(p, i, a, b);
}

// vf43 +0x158 0x12b1520: the swing config's line times for the line (as AndThrow's 0x12990f0), then the line's direction turned a quarter turn for the ground modes 1 / 2.
void WgVf158(uint8_t* p, const uint8_t* line, const WgvGlobals& g, WgvEnv& env) {
  if (!line) return;
  if (p[0x31c] != 0x5d) return;
  const uint8_t* cache = ld<const uint8_t*>(p, 0xf0);
  if (const uint8_t* swing = env.SwingConfig(ld<const uint8_t*>(cache, 0x80))) {
    const uint8_t* mgr = ld<const uint8_t*>(cache, 0x2e8);
    const uint32_t id = ld<uint32_t>(line, 0xb4);
    env.Call_ab3060(mgr, id, ld<float>(swing, 0xb70));
    env.Call_ab3010(mgr, id, ld<float>(swing, 0xb74));
    env.Call_ab30b0(mgr, id, 1);
  }
  const uint32_t mode = ld<uint32_t>(p, 0x328);
  if (uint32_t(mode - 1) > 1) return;
  const uint8_t* ent = env.Entity(env.LocEntityAt(p, kLoc0));
  if (!ent) return;
  const float ang = mode == 2 ? g.negHalfPi : g.halfPi;
  const Vec3 ap = env.ActorPosition(p);
  const Vec3 ep = env.EntityPosition(ent);
  sf dz = sf(ep.z) - sf(ap.z), dx = sf(ep.x) - sf(ap.x);
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
  UnitXZ(dx, dz, m, sf(g.one), true);
  env.LineSetDir(line, TurnY({float(dx), 0.0f, float(dz)}, ang));
}

// vf44 +0x160 0x12b1cb0
bool WgVf160(const uint8_t* p) { return p[0x2ee] & 1; }

// base vf26 +0xd0 0x12a5d60: the look-at object follows the targets; the pull ends near the end of the clip.
void WebYankBaseVfD0(uint8_t* p, float dt, const WgvGlobals& g, WgvEnv& env) {
  if (!(p[0x2ec] & 2)) return;
  const uint8_t* cache = ld<const uint8_t*>(p, 0xf0);
  env.LookUpdate(ld<const uint8_t*>(cache, 0x1f8), p + kLoc0, dt);
  if (ld<uint32_t>(p, 0x2e8) == 0x1d2e1462) {
    bool s = false;
    if (ld<uint32_t>(p, 0x290) == 0) return;
    for (uint32_t i = 0; i < ld<uint32_t>(p, 0x290); i++) {
      const uint8_t* e = env.Entity(env.LocEntityAt(p, LocOff(i)));
      if (!e) continue;
      const uint8_t* comp = env.FindComp(e, kComp_ae95e00);
      if (!comp) continue;
      s = comp[0xd8] == 2;  // 0xb36680
    }
    if (!s) return;
  }
  if (env.AnimNearEnd(p, g.lineWait, ld<uint32_t>(p, 0x2e0))) env.SelfVf118(p);
}

// 0x12a6f60(self, i): both line events of the location i exist and are in state 1.
bool WebYankLinesReached(const uint8_t* p, uint32_t i, WgvEnv& env) {
  if (i >= ld<uint32_t>(p, 0x290)) return false;
  const size_t base = size_t(i) * 0x50;
  int n = 0;
  if (const uint8_t* o = static_cast<const uint8_t*>(env.HandleObject(p + base + 0x144)))
    if (ld<uint32_t>(o, 0xb8) == 1) n = 1;
  if (const uint8_t* o = static_cast<const uint8_t*>(env.HandleObject(p + base + 0x148)))
    if (ld<uint32_t>(o, 0xb8) == 1) n++;
  return n == 2;
}

}  // namespace msm2::state
