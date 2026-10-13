// HeroStateWebYankGeneric and its Local (msm2/state_web_yank_generic.h) from the disassembly. Strict float arithmetic (sf) in the operand order of the code.
#include <cstring>

#include "msm2/state_web_yank_generic.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
uint32_t EntityId(const uint8_t* e) { return uint32_t(ld<uint16_t>(e, 8) & 0x7ff) << 20 | (ld<uint32_t>(e, 0xc) & 0xfffff); }
constexpr uint32_t kShotClass = 0xad6ec60, kWamTargetClass = 0xb2173d0, kMarkerClass = 0xae3dbd0, kGenericClass = 0xb2418a0, kWhipLocalClass = 0xb2405a0;
constexpr size_t kLoc0 = 0x100;
constexpr size_t kCacheOff = 0xf0;  // processor: the cache pointer; the Local's is +0x128
const uint8_t* PoseObject(const uint8_t* cache) { return ld<const uint8_t*>(cache, 0x60); }
}  // namespace

// 0x12886f0: the ground mode of a stance hash.
uint32_t WygGroundMode(uint32_t stance) {
  if (stance == 0x2500434) return 3;
  if (stance == 0x28320e0e) return 1;
  if (stance == 0xa037459e) return 2;
  return stance == 0xcebd9429 ? 2 : 0;
}

void WygInit(uint8_t* p, WygEnv& env) {
  env.BaseInit(p);
  p[0x2ec] |= 0x20;
  p[0x32c] &= 0xfe;
  st<uint32_t>(p, 0x328, 0);
  const uint32_t hero = env.HeroId(p);
  const uint8_t f = p[0x2f6];
  st<uint32_t>(p, 0x2fc, hero);
  p[0x2f6] = uint8_t((f & 0xf9) | 8);
  st<uint32_t>(p, 0x321, 0);
  p[0x325] = 0;
  env.SetProcFlags(p, 1);
}

void WygOnEnter(uint8_t* p, const uint8_t* data, const WygGlobals& g, WygEnv& env) {
  const uint8_t* cache = ld<const uint8_t*>(p, kCacheOff);
  const uint32_t mode = WygGroundMode(ld<uint32_t>(data, 0x64));
  st<uint32_t>(p, 0x2f0, mode);
  st<uint32_t>(p, 0x300, ld<uint32_t>(data, 0x80));
  st<uint32_t>(p, 0x304, ld<uint32_t>(data, 0x84));
  const uint8_t kind = data[0x88];
  p[0x31c] = kind;
  st<uint32_t>(p, 0x328, data[0x8d]);
  st<uint32_t>(p, 0x31d, ld<uint32_t>(data, 0x89));
  if (kind == 0x5d) {
    const uint8_t* look = ld<const uint8_t*>(cache, 0x1f8);
    env.Call1160c30(look);
    const uint8_t* cfg = env.HeroConfig(cache);
    int32_t limit = 0;
    if (const uint8_t* ent = env.Entity(env.LocEntityAt(data, 0x24))) {
      const uint8_t* shot = env.FindComp(ent, kShotClass);
      const uint8_t* wam = env.FindComp(ent, kWamTargetClass);
      if (shot && env.ShotVf328(shot) == 3) {
        limit = ld<int32_t>(cfg, 0xcc4);
      } else if (wam) {
        const uint8_t bits = uint8_t((ld<uint32_t>(wam, 0x10c) >> 0x1a) | (ld<uint32_t>(wam, 0x108) >> 0x1a));
        limit = ((bits & 1) || ld<int32_t>(wam, 0x14c) >= 3) ? ld<int32_t>(cfg, 0xcc4) : ld<int32_t>(cfg, 0xcc0);
      } else {
        limit = ld<int32_t>(cfg, 0xcc0);
      }
    }
    if (!(limit < 0) && env.Call1160290(look) >= limit) p[0x32c] |= 1;
  }
  env.BaseEnter(p, data);
  uint8_t* mover = ld<uint8_t*>(cache, 0xf8);
  const uint8_t* cfg2 = env.HeroConfig(cache);
  for (uint32_t i = 0; ld<uint32_t>(p, 0x290) != 0 && i < ld<uint32_t>(p, 0x290); i++) {
    const size_t off = kLoc0 + size_t(i) * 0x50;
    const uint8_t* ent = env.Entity(env.LocEntityAt(p, off));
    if (!ent) continue;
    if (const uint8_t* old = env.FindComp(ent, kMarkerClass)) env.Call29ba570(old);
    uint8_t desc[kWygMarkerDescSize] = {};
    st<uint32_t>(desc, 0x00, env.HeroId(p));
    st<uint32_t>(desc, 0x04, env.HeroId(p));
    std::memcpy(desc + 0x20, g.zeroVec, 16);
    st<float>(desc, 0x34, g.one);
    st<uint64_t>(desc, 0x38, ld<uint64_t>(cfg2, p[0x31c + i] == 0x87 ? 0xf2c : 0xf14));
    st<uint32_t>(desc, 0x44, 0x10100);
    uint8_t* marker = env.AddMarker(ent, desc);
    marker[0x158] = uint8_t((marker[0x158] & 0xbf) | (ld<uint32_t>(p, 0x2f0) == 1 ? 0x40 : 0));
    st<uint32_t>(p, 0x308 + size_t(i) * 4, ld<uint32_t>(marker, 0x1c));
  }
  if (ld<uint32_t>(p, 0x2f0) != 1) {
    st<uint32_t>(mover, 0x77c, ld<uint32_t>(mover, 0x77c) | 0xa0);
    if (const uint8_t* ent = env.Entity(env.LocEntityAt(p, kLoc0))) {
      env.Call1053810(ld<const uint8_t*>(cache, 0x228), p[0x31c] == 0x5c ? 0 : 2, EntityId(ent), ld<uint32_t>(p, 0x1c), 1);
    }
  }
  env.BaseSetup(p, env.Entity(env.LocEntityAt(p, kLoc0)), p[0x31c]);
  env.SelfVfA8(p);
  env.SelfVfB0(p);
}

void WygOnExit(uint8_t* p, uint64_t next, uint64_t r8, WygEnv& env) {
  const uint8_t* cache = ld<const uint8_t*>(p, kCacheOff);
  if (void* o = env.HandleObject(p + 0x144)) env.Call1033770(o);
  if (void* o = env.HandleObject(p + 0x148)) env.Call1033770(o);
  env.BaseExit(p, next, r8);
  for (uint32_t i = 0; ld<uint32_t>(p, 0x290) != 0 && i < ld<uint32_t>(p, 0x290); i++) {
    if (uint8_t* o = static_cast<uint8_t*>(env.HandleObject(p + 0x308 + size_t(i) * 4))) o[0x158] &= 0xfb;
  }
  if (const uint8_t* c = ld<const uint8_t*>(cache, 0x228)) env.Call10537b0(c);
  if (uint8_t* mover = ld<uint8_t*>(cache, 0xf8)) st<uint32_t>(mover, 0x77c, ld<uint32_t>(mover, 0x77c) & 0xffffff5f);
  if (p[0x31c] == 0x5d) {
    if (void* a = env.Call9d89b0(ld<const uint8_t*>(p, 0x10))) env.Call9d87f0(a);
    if (void* b = env.Call10395c0(ld<const uint8_t*>(cache, 0x110))) env.Call9c83b0(b);
  }
}

void WyglInit(GenericLocal& l, WygEnv& env) {
  env.LocalBaseInit(l);
  l.b[0x3f1] &= 0xf0;
}

void WyglOnEnter(GenericLocal& l, const uint8_t* data, const WygGlobals& g, WygEnv& env) {
  const uint32_t mode = WygGroundMode(ld<uint32_t>(data, 0x64));
  st<uint32_t>(l.b, 0x3e8, mode);
  l.b[0x3ec] = data[0x88];
  st<uint32_t>(l.b, 0x3ed, ld<uint32_t>(data, 0x89));
  if (mode == 0) l.b[0x384] = 1;
  env.LocalBaseEnter(l, data);
  if (l.b[0x3ec] == 0x5d) {
    const uint8_t* cache = ld<const uint8_t*>(l.b, 0x128);
    uint32_t v = 0x22;
    if (g.noPerkDebug != 0) {
      if (!(l.b[0x3f1] & 4)) {
        l.b[0x3f1] |= 4;
        env.Pose50(PoseObject(cache), 0x26, 2);
      }
      v = 0x20;
    }
    env.Lock26e90(ld<const uint8_t*>(cache, 0x1a8), v);
  }
}

void WyglOnExit(GenericLocal& l, uint64_t next, uint64_t r8, WygEnv& env) {
  const uint8_t* cache = ld<const uint8_t*>(l.b, 0x128);
  if (l.b[0x3f1] & 2) {
    if (env.IsA(next, kWhipLocalClass)) {
      if (const uint8_t* proc = env.Processor(l)) {
        if (env.IsA(env.ObjClass(proc), kGenericClass)) env.Call12a78b0(proc, 1);
      }
    }
  }
  if (l.b[0x3f1] & 4) {
    l.b[0x3f1] &= 0xfb;
    env.Pose58(PoseObject(cache), 0x26, 2);
  }
  env.LocalBaseExit(l, next, r8);
}

bool WyglCheckTransitions(GenericLocal& l, const WygGlobals& g, WygEnv& env) {
  const uint8_t* cache = ld<const uint8_t*>(l.b, 0x128);
  env.Call12a92d0(l);
  const sf t = env.TimeInPhase(l, 0);
  const bool reached = t >= sf(ld<float>(l.b, 0x348));
  if (t >= sf(ld<float>(l.b, 0x360))) {
    if (l.b[0x3f1] & 4) {
      l.b[0x3f1] &= 0xfb;
      env.Pose58(PoseObject(cache), 0x26, 2);
    }
    if (l.b[0x3ec] == 0x5d) env.Call12a8ec0(l, g.minusOne);
  }
  if (!env.SelfVfD8(l)) return false;
  const uint8_t* proc = env.Processor(l);
  if (proc && !env.IsA(env.ObjClass(proc), kGenericClass)) proc = nullptr;
  uint32_t mask = 0xffffffffu;
  if (!proc) return false;  // the code reads the processor without a test (it always exists)
  if (proc[0x31c] == 0x5c && env.Fc35d0(ld<const uint8_t*>(cache, 0x200), 3)) {
    mask = 0xfffffb7d;
    bool go = t >= sf(ld<float>(l.b, 0x36c)) - sf(g.markerLead);
    if (!go) go = t > sf(ld<float>(l.b, 0x348)) - sf(g.markerLead);
    const uint8_t* target = go ? env.Entity(env.LocEntityAt(l.b, 0x140)) : nullptr;
    const uint8_t* marker = go ? static_cast<const uint8_t*>(env.HandleObject(proc + 0x308)) : nullptr;
    if (go && target && marker && (marker[0x158] & 1)) {
      const uint8_t* wam = ld<const uint8_t*>(cache, 0x208);
      uint8_t q[0x40] = {};
      if (env.WamQuery(wam, q, target)) {
        const uint8_t* res = env.QueryResult(q);
        if (res && ((ld<uint32_t>(res, 0xd0) >> 0x18) & 1)) {
          sf timing = g.defaultTiming;
          uint8_t tm[0x40] = {};
          if (env.WamTiming(wam, tm, ld<uint32_t>(q, 0))) {
            const sf f3 = ld<float>(tm, 0x2c);
            if (f3 > sf(0.0f)) {
              const sf f2 = ld<float>(tm, 0x30);
              const sf f1 = sf(0.0f) < f2 ? f2 : sf(g.defaultSpan);
              timing = f3 + f1;
            }
          }
          const Vec3 tp = env.EntityPosition(target);
          const Vec3 sp = env.ActorPosition(l.b);
          const sf dz = sf(sp.z) - sf(tp.z), dy = sf(sp.y) - sf(tp.y), dx = sf(sp.x) - sf(tp.x);
          const sf m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
          const sf inv = sf(g.one) / m;
          const sf nz = inv * dz, ny = inv * dy, nx = inv * dx;
          sf s = nx * nx + ny * ny;
          s = s + nz * nz;
          const sf len = m * SqrtSS(s);
          const sf dist = sf(0.0f) < m ? len : sf(0.0f);
          const sf marked = ld<float>(marker, 0x11c);
          if ((!(dist >= sf(g.farDistance)) || !(marked > timing)) && env.Vf168(l, q)) return true;
        }
      }
      if (t > sf(ld<float>(l.b, 0x348)) + sf(g.lineWait)) mask = 0xffffffffu;
    }
  }
  uint8_t dbg = 0;
  sf start = 0.0f;
  if (g.noPerkDebug != 0 && ld<uint32_t>(l.b, 0x340) == 1) {
    const uint8_t* cfg = env.HeroConfig(cache);
    bool enter = false;
    if (proc[0x31c] == 0x5d) {
      start = sf(ld<float>(cfg, 0xcb8)) + sf(ld<float>(l.b, 0x348));
      dbg = g.pullDebug;
      enter = true;
    } else if (proc[0x31c] == 0x5c && !(proc[0x2ec] & 1)) {
      enter = true;
    }
    if (enter) {
      const bool lines = proc[0x32c] & 1;
      const bool both = env.Call12a6f60(proc);
      const uint8_t* cfg2 = env.HeroConfig(cache);
      if (reached) {
        const sf w = ld<float>(cfg2, lines ? 0xcc8 : 0xccc);
        if (both && w >= sf(0.0f)) {
          env.ConsumeW(0xadd15320, float(w), 0xadd15320, 0);
          env.ConsumeW(0x1e18e58f, float(w), 0x1e18e58f, 0);
        }
      }
      const uint8_t* ent = env.Entity(env.LocEntityAt(l.b, 0x140));
      if (ent && !lines && both && env.Call3471140(ent)) {
        const uint32_t tag = env.GraphTagValue();
        env.ActorPosition(l.b);
        env.EntityPosition(ent);
        const uint32_t dir = tag == 0x13eb3383 ? 1 : (tag == 0xeef2044b ? 2 : 0);
        uint8_t buf[0x10] = {};
        env.Call145fcc0(buf);
        env.Call1460790(buf, float(fmin_sse(sf(env.TimeInState(l)), sf(g.half))), dir, ent);
        const uint8_t flag = buf[0xc];
        if (dbg) st<uint32_t>(buf, 4, flag == 0 ? 0 : ld<uint32_t>(buf, 4));
        if (!(t > start)) {
          mask &= ~ld<uint32_t>(buf, 8);
          if (flag != 0 && g.pullDebug != 0) {
            if (env.Call10481a0() == ent) env.ConsumeW(0x775e96e1, 0.0f, 0, 0);
          }
        }
        const uint32_t kindReq = ld<uint32_t>(buf, 4);
        if (kindReq != 0 && t >= start) {
          const uint32_t flags = ld<uint32_t>(buf, 0) == 4 ? 0x42 : 2;
          if (env.Request268(l, ent, kindReq, flags, l.b + 0x140, ld<uint32_t>(buf, 0))) {
            env.Call1460d00(ld<uint32_t>(buf, 0));
            l.b[0x3f1] |= 2;
            return true;
          }
        }
        if (proc[0x31c] == 0x5c && t >= start && !(l.b[0x3f1] & 8)) {
          l.b[0x3f1] |= 8;
          const uint32_t k2 = env.Call1460560(ent);
          if (k2 != 0) {
            if (env.Request268(l, ent, k2, k2 == 0x13 ? 0x42 : 2, l.b + 0x140, ld<uint32_t>(buf, 0))) {
              l.b[0x3f1] |= 2;
              return true;
            }
          }
        }
      }
    }
  }
  if (ld<uint32_t>(l.b, 0x3e8) == 1) return env.Transition1(l, mask);
  if (env.Transition2(l, mask)) return true;
  if (!(sf(env.TimeInPhase(l, 0)) >= sf(ld<float>(l.b, 0x350)))) return false;
  if (sf(0.0f) >= sf(ld<float>(ld<const uint8_t*>(cache, 0xf8), 0x6dc))) return false;
  return env.Vf68(l);
}

void WyglBatchA(GenericLocal** list, int count, float dt, const WygGlobals& g, WygEnv& env) {
  for (int i = 0; i < count; i++) {
    GenericLocal& l = *list[i];
    const uint8_t f = l.b[0x25];
    if ((f & 2) || !(f & 1)) continue;
    const float sdt = float(sf(dt) * sf(ld<float>(l.b, 0x18)));
    env.Call113a470(l, float(fmin_sse(sf(env.TimeInState(l)), sf(g.timeCap))));
    env.PlatformStep(l, sdt);
  }
}

}  // namespace msm2::state
