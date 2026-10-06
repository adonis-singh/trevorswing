// MSM2's attack queue and records (threat.h, docs/re/spider-sense.md). Each function follows the native body named
// in its comment, call for call.
#include "msm2/threat.h"
#include <bit>
#include <cstring>
#include "msm2/math.h"

namespace msm2::state {
namespace {
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const DodgeManager& m, size_t off) { return get<T>(m.b, off); }
template <class T> void put(DodgeManager& m, size_t off, T v) { put<T>(m.b, off, v); }
constexpr size_t kRecords = 0x58, kRecordSize = 0xa0, kCount = 0xa58, kQueue = 0xa5c, kQueueSize = 0x84,
                 kQueueCount = 0x1adc;
constexpr uint32_t kAudioFocusTracker = 0xae8b270, kDodgeableAttackModifier = 0xae888d0,
                   kAnimController = 0xba9e3a0, kHitReact = 0xad6ec60, kDodgeableShot = 0xb6c9cc0,
                   kStaticStateMachine = 0xc247f40, kAttackerData = 0xad790a0;
uint32_t& u32(DodgeManager& m, size_t off) { return *reinterpret_cast<uint32_t*>(m.b + off); }

ThreatMessage Msg(uint32_t hash, uint32_t target, uint32_t payload, uint8_t b8 = 0, bool twelve = false) {
  return {hash, target, payload, 1, 0, 0, 0, b8, 0.0f, 0.0f, 0, 0, twelve};
}
void OrBits(uint8_t* msg, uint64_t bits) {
  put<uint64_t>(msg, 8, get<uint64_t>(msg, 8) | bits);
  put<uint64_t>(msg, 0x18, get<uint64_t>(msg, 0x18) | bits);
}
}  // namespace

void AttackDescDefault(AttackDesc& d) {
  uint8_t* p = d.b;
  p[0x78] &= 0xfc;
  put<uint64_t>(p, 4, 0);
  put<uint32_t>(p, 0xc, 0);
  put<uint32_t>(p, 0x28, 0);
  put<uint64_t>(p, 0x14, 0);
  put<uint32_t>(p, 0x1c, 0);
  p[0x58] = 0;
  put<uint64_t>(p, 0x4c, 0);
  put<uint64_t>(p, 0x44, 0);
  put<uint64_t>(p, 0x20, 1);
  for (size_t off : {0x5cu, 0x60u, 0x64u, 0x68u, 0x6cu}) put<uint32_t>(p, off, 0xbf800000);
  put<uint32_t>(p, 0x74, 0x3f800000);
  put<uint32_t>(p, 0x54, 0xbf800000);
  put<uint32_t>(p, 0x2c, 0x7149f2ca);
  put<uint32_t>(p, 0x30, 0x3f3504e6);
  put<uint32_t>(p, 0x34, 0xbf800000);
  put<uint32_t>(p, 0x10, 0xbf800000);
  put<uint32_t>(p, 0x3c, 0xbf800000);
  put<uint32_t>(p, 0x40, 0xbf800000);
  put<uint32_t>(p, 0x38, 1);
  put<uint32_t>(p, 0, 0x78c8b);
}

float AttackDescDodgeTime(const AttackDesc& d, ThreatTimeEnv& env) {
  const uint8_t* p = d.b;
  const uint64_t target = env.FindActor(get<uint32_t>(p, 0xc));
  const uint64_t attacker = env.FindActor(get<uint32_t>(p, 4));
  bool onScreen = env.OnScreen(attacker, target);
  const bool ranged = (get<uint32_t>(p, 0) >> 3) & 1;
  if (ranged && onScreen) {
    const uint64_t t = env.FindActor(get<uint32_t>(p, 0xc));
    if (env.NearScreenEdge(t, 0.5f, 0.5f)) onScreen = false;
  }
  int32_t id = 0;
  if (const uint64_t object = env.FindHandleObject(get<uint32_t>(p, 8))) id = env.HandleObject58(object);
  float base;
  uint32_t category;
  if (onScreen) {
    base = get<float>(p, 0x64);
    category = uint32_t(ranged) * 2 + 0x11;
  } else {
    base = get<float>(p, 0x68);
    if (!(base >= 0.0f)) base = get<float>(p, 0x64);
    category = uint32_t(ranged) * 2 + 0x12;
  }
  const uint32_t index = env.DifficultyIndex();
  const uint32_t n = id != 0 ? 1 : 0;
  uint64_t asset = 0;
  if (get<int32_t>(p, 0x50) < 0) {
    const uint64_t ref = get<uint64_t>(p, 0x4c);
    if (ref != 0) asset = env.AssetObject(ref);
  }
  const uint64_t who = env.FindActor(get<uint32_t>(p, 4));
  const auto l = env.Difficulty(base, category, who, n, &id, index, asset);
  float t = base;
  if (!(t >= 0.0f)) {
    bool done = false;
    if (l.has) {
      t = l.time;
      done = t >= 0.0f;
    }
    if (!done) {
      if (const float* w = env.DefaultWindows()) {
        if (onScreen) t = ranged ? w[0x10 / 4] : w[8 / 4];
        else t = ranged ? w[0x14 / 4] : w[0xc / 4];
      }
    }
  }
  if (get<uint32_t>(p, 0) & 0x200) return t;
  return float(sf(t) * sf(l.scale));
}

float AttackPerfectTime(uint64_t attacker, bool ranged, float base, bool scaled, uint64_t ref, float* scale,
                        ThreatTimeEnv& env) {
  const uint32_t index = env.DifficultyIndex();
  uint64_t asset = 0;
  if ((ref >> 63) & 1) {
    if (ref != 0) asset = env.AssetObject(ref);
  }
  const auto l = env.Difficulty(base, 0x15 + uint32_t(ranged), attacker, 0, nullptr, index, asset);
  float t = base;
  if (!(t >= 0.0f)) {
    bool done = false;
    if (attacker != 0 && l.has) {
      t = l.time;
      done = t >= 0.0f;
    }
    if (!done) {
      if (const float* w = env.DefaultWindows()) t = ranged ? w[0x1c / 4] : w[0x18 / 4];
    }
  }
  float s = 1.0f;
  if (scaled) s = attacker == 0 ? 1.0f : l.scale;
  if (scale) *scale = s;
  return float(sf(s) * sf(t));
}

void AttackDescFinalize(AttackDesc& d, ThreatFinalizeEnv& env) {
  uint8_t* p = d.b;
  put<float>(p, 0x60, AttackDescDodgeTime(d, env));
  const uint32_t flags = get<uint32_t>(p, 0);
  const uint64_t attacker = env.FindActor(get<uint32_t>(p, 4));
  float s;
  const float t = AttackPerfectTime(attacker, flags >> 31, get<float>(p, 0x6c), !((flags >> 9) & 1),
                                    get<uint64_t>(p, 0x4c), &s, env);
  put<float>(p, 0x74, s);
  put<float>(p, 0x70, t);
  if (!(p[0x78] & 1) && 0.0f > get<float>(p, 0x5c)) put<uint32_t>(p, 0x5c, get<uint32_t>(p, 0x60));
  if ((p[0] & 8) && get<uint32_t>(p, 0x24) == 0) {
    if (const uint64_t a = env.FindActor(get<uint32_t>(p, 4)))
      if (const uint64_t c = env.FindComponent(a, kAttackerData)) put<uint32_t>(p, 0x24, env.Component120(c));
  }
  p[0x78] |= 2;
}

float AttackDescPerfect(const AttackDesc& d, bool recompute, float* scale, ThreatTimeEnv& env) {
  const uint8_t* p = d.b;
  if (!recompute && (p[0x78] & 2)) {
    if (scale) std::memcpy(scale, p + 0x74, 4);
    return get<float>(p, 0x70);
  }
  const uint32_t flags = get<uint32_t>(p, 0);
  const uint64_t attacker = env.FindActor(get<uint32_t>(p, 4));
  return AttackPerfectTime(attacker, flags >> 31, get<float>(p, 0x6c), !((flags >> 9) & 1), get<uint64_t>(p, 0x4c),
                           scale, env);
}

float AttackDescDodge(const AttackDesc& d, bool recompute, ThreatTimeEnv& env) {
  if (!recompute && (d.b[0x78] & 2)) return get<float>(d.b, 0x60);
  return AttackDescDodgeTime(d, env);
}

void ThreatQueueAdd(DodgeManager& m, uint32_t attacker, const AttackDesc& d) {
  const int32_t slot = int32_t(u32(m, kQueueCount)++);
  if (slot > 0x1f) {
    put<uint32_t>(m, kQueueCount, 0x20);
    return;
  }
  if (slot < 0) return;
  const size_t q = kQueue + size_t(slot) * kQueueSize;
  put<uint32_t>(m, q, 0);
  put<uint32_t>(m, q + 4, attacker);
  std::memcpy(m.b + q + 8, d.b, sizeof d.b);
}

void ThreatQueueOp(DodgeManager& m, uint32_t attacker, uint32_t op) {
  const int32_t slot = int32_t(u32(m, kQueueCount)++);
  if (slot > 0x1f) {
    put<uint32_t>(m, kQueueCount, 0x20);
    return;
  }
  if (slot < 0) return;
  const size_t q = kQueue + size_t(slot) * kQueueSize;
  put<uint32_t>(m, q, op);
  put<uint32_t>(m, q + 4, attacker);
}

void ThreatDrain(DodgeManager& m, ThreatEnv& env, ThreatFinalizeEnv& time) {
  if (get<int32_t>(m, kQueueCount) <= 0) {
    put<uint32_t>(m, kQueueCount, 0);
    return;
  }
  for (int32_t i = 0; i < get<int32_t>(m, kQueueCount); ++i) {
    const size_t q = kQueue + size_t(i) * kQueueSize;
    const uint32_t op = get<uint32_t>(m, q);
    if (op == 0) {
      const uint64_t actor = env.FindActor(get<uint32_t>(m, q + 4));
      ThreatAdd(m, actor, *reinterpret_cast<AttackDesc*>(m.b + q + 8), env, time);
      continue;
    }
    if (op > 3) continue;
    const uint64_t actor = env.FindActor(get<uint32_t>(m, q + 4));
    if (!actor) continue;
    const uint32_t handle = env.ActorHandle(actor);
    if (op == 1) {
      for (uint32_t r = 0; r < get<uint32_t>(m, kCount); ++r) {
        const size_t rec = kRecords + size_t(r) * kRecordSize;
        if (get<uint32_t>(m, rec + 8) != handle) continue;
        u32(m, rec + 0x8c) &= 0xffffffe7;
        put<double>(m, rec + 0x48, env.Now());
        break;
      }
    } else if (op == 2) {
      for (uint32_t r = 0; r < get<uint32_t>(m, kCount); ++r) {
        const size_t rec = kRecords + size_t(r) * kRecordSize;
        if (get<uint32_t>(m, rec + 8) != handle) continue;
        u32(m, rec + 0x8c) |= 0x2000;
        u32(m, rec + 0x88) |= 0x800000;
      }
    } else {
      for (uint32_t r = 0; r < get<uint32_t>(m, kCount); ++r) {
        const size_t rec = kRecords + size_t(r) * kRecordSize;
        if (get<uint32_t>(m, rec + 8) != handle || env.ImpactBlocked()) continue;
        u32(m, rec + 0x88) |= 0x1000000;
        const double impact = get<double>(m, rec + 0x50), now = env.Now();
        if (!(impact >= 0.0) || !(now >= impact)) put<double>(m, rec + 0x50, now);
      }
    }
  }
  put<uint32_t>(m, kQueueCount, 0);
}

void ThreatWithdraw(DodgeManager& m, size_t rec, ThreatEnv& env) {
  if (!((get<uint32_t>(m, rec + 0x8c) >> 12) & 1)) return;
  const uint32_t handle = get<uint32_t>(m, rec + 8);
  env.Post(Msg(0x155badb3, handle, handle, 1));
  u32(m, rec + 0x8c) &= 0xffffefff;
}

void ThreatActivate(DodgeManager& m, size_t rec, ThreatEnv& env) {
  const uint32_t hero = env.HeroId();
  env.Post(Msg(0x4b5f5740, hero, hero));
  u32(m, rec + 0x8c) = (get<uint32_t>(m, rec + 0x8c) & 0xffffffef) | 8;
  if (get<uint32_t>(m, rec + 0x88) >> 31) {
    const uint32_t h = env.HeroId();
    uint8_t* msg = env.Post(Msg(0xbc69055f, h, h));
    put<uint32_t>(msg, 0x148, get<uint32_t>(m, rec + 8));
    OrBits(msg, 0x400);
  }
}

void ThreatClear(DodgeManager& m, size_t rec, ThreatEnv& env) {
  uint32_t f = get<uint32_t>(m, rec + 0x8c);
  if (((f >> 27) & 1) && !((f >> 28) & 1)) {
    const uint32_t hero = env.HeroId();
    uint8_t* msg = env.Post(Msg(0x34e0f948, hero, get<uint32_t>(m, rec + 0xc), 0, true));
    msg[0x138] = uint8_t(get<uint32_t>(m, rec + 0x88) >> 31);
    OrBits(msg, 0x200);
    u32(m, rec + 0x8c) |= 0x10000000;
    f = get<uint32_t>(m, rec + 0x8c);
  }
  if ((f >> 18) & 1) {
    const uint32_t hero = env.HeroId();
    env.Post(Msg(0xe92954d2, hero, get<uint32_t>(m, rec + 0xc), 0, true));
  }
  f = get<uint32_t>(m, rec + 0x8c);
  if ((f >> 25) & 1) {
    u32(m, rec + 0x8c) = f & ~(1u << 25);
    if (env.HasSpiderSense()) env.SpiderSenseRelease(get<uint32_t>(m, rec + 8));
  }
  f = get<uint32_t>(m, rec + 0x8c);
  if ((f >> 8) & 1) {
    u32(m, rec + 0x8c) = f & ~(1u << 8);
    env.FindActor(get<uint32_t>(m, rec + 8));
  }
  f = get<uint32_t>(m, rec + 0x8c);
  if ((f >> 19) & 1) {
    u32(m, rec + 0x8c) = f & ~(1u << 19);
    env.ReleaseHandle(get<uint32_t>(m, rec + 0x18));
  }
  f = get<uint32_t>(m, rec + 0x8c);
  if ((f >> 10) & 1) {
    u32(m, rec + 0x8c) = f & ~(1u << 10);
    env.FindActor(get<uint32_t>(m, rec + 8));
  }
  ThreatWithdraw(m, rec, env);
  if (get<uint32_t>(m, rec + 0x8c) & 0x4018000) {
    const uint32_t n = get<uint32_t>(m, 0x1ce0);
    bool placed = false;
    if (n != 0) {
      const uint32_t serial = get<uint32_t>(m, rec);
      for (uint32_t i = 0; i < n; ++i) {
        const uint32_t s = get<uint32_t>(m, (size_t(i) + 0x1ae) * 0x10);
        if (s == serial || (s == 0 && get<uint32_t>(m, size_t(i) * 0x10 + 0x1ae4) == get<uint32_t>(m, rec + 0xc))) {
          u32(m, size_t(i) * 0x10 + 0x1ae8) |= 0x4018000;
          placed = true;
          break;
        }
      }
      if (!placed && n >= 0x20) {
        env.DropDamageFilter(get<uint32_t>(m, rec + 0xc));
        placed = true;
      }
    }
    if (!placed) {
      put<uint32_t>(m, (size_t(n) + 0x1ae) * 0x10, get<uint32_t>(m, rec));
      put<uint32_t>(m, size_t(get<uint32_t>(m, 0x1ce0)) * 0x10 + 0x1ae4, get<uint32_t>(m, rec + 0xc));
      put<uint32_t>(m, size_t(get<uint32_t>(m, 0x1ce0)) * 0x10 + 0x1aec, 0x3e4ccccd);
      put<uint32_t>(m, size_t(get<uint32_t>(m, 0x1ce0)) * 0x10 + 0x1ae8, 0x4018000);
      u32(m, 0x1ce0) += 1;
    }
  }
  if ((get<uint32_t>(m, rec + 0x88) >> 31) && get<uint32_t>(m, rec + 4) == 0) put<uint32_t>(m, 0x1d00, 0);
  env.ClearTargetBits(env.FindActor(get<uint32_t>(m, rec + 8)), 0xc0);
  put<uint32_t>(m, rec + 8, 0);
}

void ThreatAdd(DodgeManager& m, uint64_t actor, AttackDesc& d, ThreatEnv& env, ThreatFinalizeEnv& time) {
  if (!actor) return;
  AttackDescFinalize(d, time);
  const uint8_t* p = d.b;
  const uint32_t handle = env.ActorHandle(actor);
  bool fresh = true;
  uint32_t i = 0;
  bool found = false;
  for (; i < get<uint32_t>(m, kCount); ++i) {
    if (get<uint32_t>(m, kRecords + size_t(i) * kRecordSize + 8) == handle) {
      found = true;
      break;
    }
  }
  if (found) {
    const size_t rec = kRecords + size_t(i) * kRecordSize;
    fresh = get<int32_t>(p, 0x20) <= get<int32_t>(m, rec + 4);
    if (fresh) {
      if (p[0x58] != 0) return;
      ThreatClear(m, rec, env);
    }
  } else {
    i = get<uint32_t>(m, kCount);
    if (i >= 0x10) return;
    put<uint32_t>(m, kCount, i + 1);
  }
  const size_t rec = kRecords + size_t(i) * kRecordSize;
  if (fresh) {
    put<uint32_t>(m, rec, env.NextSerial());
    put<uint32_t>(m, rec + 8, handle);
    const uint32_t hit = get<uint32_t>(p, 0x48);
    put<uint32_t>(m, rec + 0xc, hit != 0 ? hit : handle);
    put<uint32_t>(m, rec + 0x8c, 0);
    put<uint32_t>(m, rec + 0x88, get<uint32_t>(p, 0));
    put<uint64_t>(m, rec + 0x28, 0);
    put<uint64_t>(m, rec + 0x30, 0);
    put<uint32_t>(m, rec + 0x84, 0);
    put<uint32_t>(m, rec + 0x94, get<uint32_t>(p, 0x28));
    put<uint32_t>(m, rec + 0x98, get<uint32_t>(p, 0x24));
    put<uint32_t>(m, rec + 0x64, get<uint32_t>(p, 0x2c));
    put<uint32_t>(m, rec + 0x68, get<uint32_t>(p, 0x30));
    m.b[rec + 0x9e] &= 0xfe;
    put<uint32_t>(m, rec + 0x6c, 0x3f800000);
    put<uint32_t>(m, rec + 0x3c, get<uint32_t>(p, 0x1c));
    put<uint32_t>(m, rec + 0x1c, get<uint32_t>(p, 0x44));
    put<uint64_t>(m, rec + 0x10, 0);
    put<uint16_t>(m, rec + 0x9c, 0);
    put<uint32_t>(m, rec + 0x80, 0xbf800000);
    put<uint64_t>(m, rec + 0x58, get<uint64_t>(m, 0x1d58));
    const uint64_t modifier = env.FindComponent(actor, kDodgeableAttackModifier);
    put<uint32_t>(m, rec + 0x20, modifier ? env.ComponentHandle(modifier) : 0);
    const uint64_t anim = env.FindComponent(actor, kAnimController);
    put<uint32_t>(m, rec + 0x24, anim ? env.ComponentHandle(anim) : 0);
    if (p[0] & 0x20) {
      if (const uint64_t hr = env.FindComponent(actor, kHitReact)) put<uint64_t>(m, rec + 0x28, env.HitReactReference(hr));
      else if (const uint64_t shot = env.FindComponent(actor, kDodgeableShot))
        put<uint64_t>(m, rec + 0x28, env.ShotReference(shot));
    }
    if (const uint64_t a = env.FindActor(handle))
      if (!env.FindComponent(a, kAudioFocusTracker)) env.CreateAudioFocusTracker(a);
  }
  const float settings358 = env.Settings358();
  env.FindActor(get<uint32_t>(m, rec + 0xc));
  const double now = env.Now();
  put<double>(m, rec + 0x40, now);
  put<double>(m, rec + 0x48, now);
  put<uint32_t>(m, rec + 4, get<uint32_t>(p, 0x20));
  put<uint32_t>(m, rec + 0x88, get<uint32_t>(p, 0));
  put<uint32_t>(m, rec + 0x84, 0);
  put<double>(m, rec + 0x50, (p[0x78] & 1) ? -1.0 : double(widen(sf(get<float>(p, 0x5c))) + sd(now)));
  put<uint32_t>(m, rec + 0x94, get<uint32_t>(p, 0x28));
  put<uint32_t>(m, rec + 0x98, get<uint32_t>(p, 0x24));
  put<uint32_t>(m, rec + 0x64, get<uint32_t>(p, 0x2c));
  put<uint32_t>(m, rec + 0x68, get<uint32_t>(p, 0x30));
  put<uint32_t>(m, rec + 0x6c, 0x3f800000);
  float scale;
  put<float>(m, rec + 0x70, AttackDescPerfect(d, false, &scale, time));
  put<float>(m, rec + 0x74, scale);
  put<uint32_t>(m, rec + 0x78, get<uint32_t>(p, 0x3c));
  put<uint32_t>(m, rec + 0x7c, get<uint32_t>(p, 0x40));
  put<uint32_t>(m, rec + 0x1c, get<uint32_t>(p, 0x44));
  uint8_t category = 0;
  if (const uint64_t a = env.FindActor(handle)) {
    category = 1;
    if (const uint64_t sm = env.FindComponentB(a, kStaticStateMachine); sm && env.InState(sm, true)) category = 3;
    else if (const uint64_t sm2 = env.FindComponentB(a, kStaticStateMachine); sm2 && env.InState(sm2, false))
      category = 2;
  }
  m.b[rec + 0x38] = category;
  float warn = get<float>(p, 0x34);
  if (!(warn >= 0.0f)) warn = settings358;
  put<float>(m, rec + 0x60, warn);
  const float dodge = AttackDescDodge(d, false, time);
  const float div = get<float>(p, 0x54);
  bool activate = true;
  if (div > 0.0f && dodge > 0.0f) {
    put<float>(m, rec + 0x6c, fmin_sse(fmax_sse(float(sf(dodge) / sf(div)), FloatFromBits(0x3e4ccccd)), 1.0f));
    activate = false;
  } else {
    put<uint32_t>(m, rec + 0x6c, 0x3f800000);
    activate = !(dodge > 0.0f);
  }
  if (!activate) {
    activate = true;
    if (!(p[0x78] & 1)) {
      const float lead = fmax_sse(float(sf(get<float>(p, 0x5c)) - (sf(dodge) + sf(FloatFromBits(0x3d086595)))), 0.0f);
      if (lead > 0.0f && !((get<uint32_t>(m, rec + 0x8c) >> 3) & 1)) {
        u32(m, rec + 0x8c) |= 0x10;
        const double at = double(widen(sf(lead)) + sd(get<double>(m, rec + 0x40)));
        put<double>(m, rec + 0x40, at);
        put<double>(m, rec + 0x48, at);
        activate = false;
      }
    }
  }
  if (activate) ThreatActivate(m, rec, env);
  const float dt = float(narrow(sd(env.Now()) - sd(get<double>(m, 0x1d10))));
  const bool immune = env.AttackImmune(handle, dt, env.HeroId());
  uint32_t f = get<uint32_t>(m, rec + 0x8c);
  f = immune ? (f | 0x20000) : (f & ~0x20000u);
  put<uint32_t>(m, rec + 0x8c, f);
  if (fresh) put<uint32_t>(m, rec + 0x8c, f & 0xffffff7e);
}

}  // namespace msm2::state

namespace msm2::state {
namespace {
ThreatMessage Summary(uint32_t hash, uint32_t hero) {
  ThreatMessage m{hash, hero, 0, 0, 0, 0, 0, 1, 0.0f, 0.0f, 0, 0, false};
  m.nullPayload = true;
  return m;
}
float NonNeg(double x) { return float(narrow(dmax_sse(sd(x), sd(0.0)))); }
}  // namespace

void ThreatWindows(DodgeManager& m, bool force, ThreatWindowEnv& env) {
  const uint32_t frame = env.Frame();
  if (!force && get<uint32_t>(m, 0x1ce4) == frame) return;
  put<uint32_t>(m, 0x1ce4, frame);
  const uint64_t tracker = env.Tracker();
  const uint8_t* cfg = env.Config();
  const Vec3 pos = env.HeroPosition();
  const double now = env.Now();
  const float ts = env.ActorTimeStep();
  const float acc = float(sf(ts) * sf(FloatFromBits(0x3dcccccd)));
  float minLead = FloatFromBits(0x7149f2ca);
  const uint8_t* cfg2 = env.Config();
  const uint32_t level = env.DifficultyIndex();
  const float maxBlock = get<float>(cfg2, 0x1170 + size_t(level) * 4);
  const uint8_t old96 = m.b[0x1d96], old97 = m.b[0x1d97];
  m.b[0x1d98] &= 0x9f;
  m.b[0x1d96] = old96 & 7;
  m.b[0x1d97] = old97 & 0xc0;
  bool blockExpired = false;
  {
    const float x = get<float>(cfg, 0x116c);
    const double t = get<double>(m, 0x1d78);
    if (x > 0.0f && t > 0.0) blockExpired = double(sd(now) - sd(t)) > double(widen(sf(x)));
  }
  for (uint32_t i = 0; i < get<uint32_t>(m, kCount); ++i) {
    const size_t rec = kRecords + size_t(i) * kRecordSize;
    const uint64_t actor = env.FindActor(get<uint32_t>(m, rec + 8));
    if (!actor) continue;
    env.PickReaction(i);
    if ((get<uint32_t>(m, rec + 0x88) >> 2) & 1) {
      const uint64_t c = env.FindComponent(actor, 0xc1e0740);
      bool on = c != 0;
      if (c) {
        if (const uint64_t obj = env.FindHandleObject(get<uint32_t>(m, rec + 0x24))) {
          if (0.0f > get<float>(m, rec + 0x80)) {
            if (const uint64_t ent = env.EntityLookup(env.HandleGet(obj)))
              put<float>(m, rec + 0x80, env.ActorValue(actor, ent, 0x949cd751));
          }
          on = env.LayerTime(obj) > get<float>(m, rec + 0x80);
        }
      }
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if (!((f >> 5) & 1)) {
        if (on) put<uint32_t>(m, rec + 0x8c, f | 0x20);
      } else if (!on) {
        put<uint32_t>(m, rec + 0x8c, f | 0x40);
      }
    }
    {
      const uint32_t e0 = get<uint32_t>(m, rec + 0x88);
      if ((e0 >> 19) & 1) {
        const double x0 = get<double>(m, rec + 0x50);
        if (x0 > 0.0 && !(x0 >= now)) {
          if (!env.ImpactBlocked()) {
            put<uint32_t>(m, rec + 0x88, e0 | 0x1000000);
            const double x1 = env.Now();
            if (!(x1 >= x0)) put<double>(m, rec + 0x50, x1);
          }
          put<uint32_t>(m, rec + 4, 2);
        }
      }
    }
    if (((get<uint32_t>(m, rec + 0x8c) >> 4) & 1) && now >= get<double>(m, rec + 0x40)) ThreatActivate(m, rec, env);
    const uint32_t e0 = get<uint32_t>(m, rec + 0x88);
    const uint32_t e4 = get<uint32_t>(m, rec + 0x8c);
    const bool notImpacted = !((e0 >> 24) & 1);
    const bool active = ((e4 >> 3) & 1) && !((e4 >> 6) & 1);
    const bool undodgeable = e0 >> 31;
    const double impact = get<double>(m, rec + 0x50);
    const double lead = impact > 0.0 ? double(sd(impact) - sd(now)) : -10000.0;
    const float x3 = float(sf(acc) + sf(get<float>(m, rec + 0x70)));
    bool perfectWin = false;
    {
      bool check = notImpacted;
      if (!notImpacted) {
        const double thr = ((e0 >> 3) & 1) ? std::bit_cast<double>(0xbfc126e980000000ull)
                                           : std::bit_cast<double>(0xbfb9db22e0000000ull);
        check = lead >= thr;
      }
      if (check) perfectWin = !(lead > double(widen(sf(x3)))) && x3 > 0.0f;
    }
    const float maxDist = get<float>(m, rec + 0x78);
    const bool e4b7 = (e4 >> 7) & 1, e4b22 = (e4 >> 22) & 1, dodged = e4 & 1;
    const bool dodgable = e0 & 1;
    bool inRange = !(maxDist >= 0.0f);
    if (!(0.0f >= get<float>(m, rec + 0x74)) && maxDist > 0.0f) {
      const Vec3 p = env.AttackerPosition(actor);
      const sf dx = sf(pos.x) - sf(p.x), dy = sf(pos.y) - sf(p.y), dz = sf(pos.z) - sf(p.z);
      const sf d2 = (dy * dy + dx * dx) + dz * dz;
      inRange = (sf(maxDist) * sf(maxDist)).v >= d2.v;
    }
    if (active && !dodged && !e4b7) {
      m.b[0x1d96] |= 0x40;
      if (!undodgeable) m.b[0x1d96] |= 0x80;
    }
    if (!((get<uint32_t>(m, rec + 0x88) >> 23) & 1)) {
      if (env.ImpactBlocked() || (active && perfectWin && dodgable && inRange && !dodged && !e4b7))
        put<uint32_t>(m, rec + 0x8c, get<uint32_t>(m, rec + 0x8c) | 0x2000);
      else
        put<uint32_t>(m, rec + 0x8c, get<uint32_t>(m, rec + 0x8c) & 0xffffdfff);
    } else if (!(active && dodgable && !dodged && !e4b7)) {
      put<uint32_t>(m, rec + 0x8c, get<uint32_t>(m, rec + 0x8c) & 0xffffdfff);
    }
    if ((get<uint32_t>(m, rec + 0x8c) >> 13) & 1) {
      m.b[0x1d96] |= 8;
      if ((get<uint32_t>(m, rec + 0x88) >> 7) & 1) m.b[0x1d96] |= 0x20;
      if ((get<uint32_t>(m, rec + 0x88) >> 3) & 1) m.b[0x1d96] |= 0x10;
    }
    const float x6 = get<float>(m, rec + 0x70);
    bool rescaled = false;
    if (m.b[0x1d99] & 1) {
      if (active) {
        const uint8_t b = uint8_t(m.b[rec + 0x9c] + 1);
        m.b[rec + 0x9c] = b;
        m.b[rec + 0x9d] = b;
      }
      const uint8_t cnt = m.b[rec + 0x9c];
      if (env.DebugMode() == 3) {
        put<double>(m, rec + 0x58, double(widen(sf(x6)) + sd(now)));
        rescaled = true;
      } else {
        float s = 1.0f;
        if (!env.DebugNoPenalty() && cnt > 1 && get<uint32_t>(cfg, 0x12b8) != 0) {
          uint32_t n = get<uint32_t>(cfg, 0x12b8) - 1;
          const uint32_t k = uint32_t(cnt) - 2;
          if (k < n) n = k;
          s = env.ParryPenalty(cfg, n);
        }
        put<double>(m, rec + 0x58, double(widen(sf(s) * sf(x6)) + sd(now)));
        rescaled = s > 0.0f;
      }
    }
    const uint8_t parryButton = m.b[0x1d99] & 2;
    float x1;
    {
      const uint8_t cnt = m.b[rec + 0x9c];
      if (env.DebugMode() == 3) {
        x1 = fmax_sse(float(sf(1.0f) * sf(x6)), ts);
      } else {
        float s = 1.0f;
        if (!env.DebugNoPenalty() && cnt > 1 && get<uint32_t>(cfg, 0x12b8) != 0) {
          uint32_t n = get<uint32_t>(cfg, 0x12b8) - 1;
          const uint32_t k = uint32_t(cnt) - 2;
          if (k < n) n = k;
          s = env.ParryPenalty(cfg, n);
        }
        x1 = s > 0.0f ? fmax_sse(float(sf(s) * sf(x6)), ts) : 0.0f;
      }
    }
    // 0x108b92b: past the impact (r14), in the dodge window (r15), in the perfect window (cl), in the parry window (r8).
    bool past = false, dodgeWin = false, perfect = false, parry = false;
    int at;  // 0x99e: dodge window test, 0x943: past it, 0x973: no parry
    if (m.b[rec + 0x38] == 3) {
      past = !(lead >= 0.0);
      at = past ? 0x943 : 0x99e;
    } else if (!notImpacted && !(lead >= 0.0)) {
      past = true;
      at = 0x973;
    } else {
      past = false;
      at = 0x99e;
    }
    if (at == 0x99e) {
      if (x6 > 0.0f && !(lead > double(widen(sf(x6))))) {
        dodgeWin = true;
        at = 0x94b;
      } else {
        at = 0x943;
      }
    }
    if (at == 0x943) at = past ? 0x9b3 : 0x94b;
    if (at == 0x94b) {
      if (x1 > 0.0f && !(lead > double(widen(sf(x1))))) {
        perfect = true;
        at = 0x9ba;
      } else {
        at = 0x9b3;
      }
    }
    if (at == 0x9b3) at = past ? 0x973 : 0x9ba;
    if (at == 0x9ba) {
      if (maxBlock > 0.0f && lead > double(widen(sf(maxBlock)))) parry = false;
      else parry = active;
    }
    const bool kindOk = !(get<uint32_t>(m, rec + 0x3c) == 3 || ((get<uint32_t>(m, rec + 0x88) >> 3) & 1));
    const bool dl = !e4b7 && kindOk;
    uint32_t ecx;
    bool toMin;
    if (active && perfect && dl) {
      m.b[0x1d97] |= 1;
      ecx = get<uint32_t>(m, rec + 0x8c) | 0x1000000;
      put<uint32_t>(m, rec + 0x8c, ecx);
      if (rescaled) {
        ecx |= 0x200000;
        put<uint32_t>(m, rec + 0x8c, ecx);
      }
      toMin = true;
    } else {
      ecx = get<uint32_t>(m, rec + 0x8c) & 0xfedfffff;
      put<uint32_t>(m, rec + 0x8c, ecx);
      toMin = dl;
    }
    if (toMin && !past) minLead = fmin_sse(float(sf(float(narrow(sd(lead)))) - sf(get<float>(m, rec + 0x70))), minLead);
    if ((ecx & 0x1200000) == 0x1200000) {
      m.b[0x1d98] |= 0x20;
      ecx = get<uint32_t>(m, rec + 0x8c);
    }
    if (parry && dl) {
      m.b[0x1d97] |= 2;
      ecx = get<uint32_t>(m, rec + 0x8c) | 0x80000000;
      put<uint32_t>(m, rec + 0x8c, ecx);
      if (parryButton) {
        ecx |= 0x40000000;
        put<uint32_t>(m, rec + 0x8c, ecx);
      } else if (blockExpired) {
        ecx &= ~0x40000000u;
        put<uint32_t>(m, rec + 0x8c, ecx);
      }
    } else {
      ecx &= 0x3fffffff;
      put<uint32_t>(m, rec + 0x8c, ecx);
    }
    if ((ecx & 0xc0000000) == 0xc0000000) {
      m.b[0x1d98] |= 0x40;
      ecx = get<uint32_t>(m, rec + 0x8c);
    }
    const uint32_t target = get<uint32_t>(m, rec + 0xc);
    if (active && undodgeable && !((ecx >> 29) & 1)) {
      const uint32_t hero = env.HeroId();
      uint8_t* msg = env.Post(Msg(0xa9a6e3b9, hero, target, 0, true));
      put<float>(msg, 0x138, NonNeg(double(sd(lead) - widen(sf(x6)))));
      put<float>(msg, 0x13c, NonNeg(lead));
      OrBits(msg, 0x600);
      u32(m, rec + 0x8c) |= 0x20000000;
      ecx = get<uint32_t>(m, rec + 0x8c);
    }
    if (dodgeWin && kindOk && !((ecx >> 27) & 1)) {
      const uint32_t hero = env.HeroId();
      uint8_t* msg = env.Post(Msg(0xa37433d3, hero, target, 0, true));
      put<float>(msg, 0x138, NonNeg(lead));
      msg[0x13c] = undodgeable;
      OrBits(msg, 0x600);
      u32(m, rec + 0x8c) |= 0x8000000;
      ecx = get<uint32_t>(m, rec + 0x8c);
    }
    if (past && ((ecx >> 27) & 1) && !((ecx >> 28) & 1)) {
      const uint32_t hero = env.HeroId();
      uint8_t* msg = env.Post(Msg(0x34e0f948, hero, target, 0, true));
      msg[0x138] = undodgeable;
      OrBits(msg, 0x200);
      u32(m, rec + 0x8c) |= 0x10000000;
      ecx = get<uint32_t>(m, rec + 0x8c);
    }
    if ((get<uint32_t>(m, rec + 0x88) >> 27) & 1) {
      if (active && !((ecx >> 18) & 1)) {
        const uint32_t hero = env.HeroId();
        uint8_t* msg = env.Post(Msg(0x478cafbd, hero, target, 0, true));
        put<float>(msg, 0x138, NonNeg(lead));
        OrBits(msg, 0x200);
        u32(m, rec + 0x8c) |= 0x40000;
        ecx = get<uint32_t>(m, rec + 0x8c);
      }
      if (perfectWin && !((ecx >> 14) & 1)) {
        const uint32_t hero = env.HeroId();
        env.Post(Msg(0x2c88212d, hero, target, 0, true));
        u32(m, rec + 0x8c) |= 0x4000;
        ecx = get<uint32_t>(m, rec + 0x8c);
      }
    }
    const bool hint = ((ecx >> 13) & 1) || (active && perfectWin && inRange);
    if (!dodged && !e4b7 && !e4b22 && hint) env.SlowMoHint(rec);
    {
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if (((f >> 3) & 1) && !((f >> 6) & 1)) {
        if ((get<uint32_t>(m, rec + 0x88) >> 3) & 1) env.SetTargetBits(env.FindActor(get<uint32_t>(m, rec + 8)), 0x40);
        else if (get<int32_t>(m, rec + 4) <= 1) env.SetTargetBits(env.FindActor(get<uint32_t>(m, rec + 8)), 0x80);
      }
    }
    if (active && tracker) env.TrackAttacker(tracker, actor);
    if ((get<uint32_t>(m, rec + 0x88) >> 31) && !((get<uint32_t>(m, rec + 0x8c) >> 6) & 1)) {
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if ((f >> 3) & 1) {
        m.b[0x1d97] |= 0xc;
        put<uint32_t>(m, 0x1d00, get<uint32_t>(cfg, 0xb8));
      } else if ((f >> 4) & 1) {
        m.b[0x1d97] |= 4;
        put<uint32_t>(m, 0x1d00, get<uint32_t>(cfg, 0xb8));
      }
    }
    if (((get<uint32_t>(m, rec + 0x88) >> 27) & 1) && !((get<uint32_t>(m, rec + 0x8c) >> 6) & 1) &&
        ((get<uint32_t>(m, rec + 0x8c) >> 3) & 1))
      m.b[0x1d97] |= 0x10;
    if (((get<uint32_t>(m, rec + 0x88) >> 11) & 1) && active) m.b[0x1d97] |= 0x20;
  }
  for (uint32_t i = 0; i < get<uint32_t>(m, kCount); ++i) {
    const size_t rec = kRecords + size_t(i) * kRecordSize;
    const uint64_t actor = env.FindActor(get<uint32_t>(m, rec + 8));
    const uint32_t f = get<uint32_t>(m, rec + 0x8c);
    if (actor && !((f >> 6) & 1) &&
        ((f & 0x18) || !(double(sd(now) - sd(get<double>(m, rec + 0x48))) > std::bit_cast<double>(0x3fc99999a0000000ull))))
      continue;
    ThreatClear(m, rec, env);
    put<uint32_t>(m, kCount, get<uint32_t>(m, kCount) - 1);
    std::memmove(m.b + rec, m.b + kRecords + size_t(get<uint32_t>(m, kCount)) * kRecordSize, kRecordSize);
    --i;
  }
  if (m.b[0x1d96] & 2) {
    const uint64_t sense = env.SpiderSense();
    const auto edge = [&](uint8_t now_, uint8_t was, uint8_t bit, uint32_t on, uint32_t off) -> int {
      if (now_ & bit) {
        if (!(was & bit)) { env.Post(Summary(on, env.HeroId())); return 1; }
      } else if (was & bit) {
        env.Post(Summary(off, env.HeroId()));
        return -1;
      }
      return 0;
    };
    const int imm = edge(m.b[0x1d96], old96, 8, 0xf2c81442, 0x17b0c78b);
    if (imm > 0 && sense) env.ImminentOn(sense);
    if (imm < 0 && sense) env.ImminentOff(sense);
    edge(m.b[0x1d96], old96, 0x10, 0xe97de69d, 0x1c7bd3c);
    edge(m.b[0x1d96], old96, 0x20, 0xe89cb5f2, 0xdccb20a6);
    if (sense) env.SenseWindow(sense, m.b[0x1d97] & 1, minLead);
    const int perf = edge(m.b[0x1d97], old97, 1, 0x7d65152d, 0xca321643);
    if (perf > 0 && sense) env.ImminentOn(sense);
    if (perf < 0 && sense) env.ImminentOff(sense);
    edge(m.b[0x1d97], old97, 4, 0xf92b6736, 0xe2eedb4);
    edge(m.b[0x1d97], old97, 8, 0x5e7dbaae, 0x97112747);
    edge(m.b[0x1d97], old97, 0x10, 0x57310747, 0xad7da99f);
  }
  m.b[0x1d99] &= 0xfe;
}

}  // namespace msm2::state

namespace msm2::state {

void ThreatRegisterMessage(DodgeManager& m, size_t rec, ThreatEnv& env) {
  if ((get<uint32_t>(m, rec + 0x8c) >> 12) & 1) return;
  const uint32_t handle = get<uint32_t>(m, rec + 8);
  uint8_t* msg = env.Post(Msg(0x5073f4b0, handle, handle, 1));
  const uint32_t e0 = get<uint32_t>(m, rec + 0x88);
  if ((e0 >> 15) & 1) { msg[0x138] = 1; OrBits(msg, 0x200); }
  if (m.b[rec + 0x8a] & 1) { msg[0x139] = 1; OrBits(msg, 0x400); }
  if ((get<uint32_t>(m, rec + 0x88) >> 18) & 1) { msg[0x13a] = 1; OrBits(msg, 0x800); }
  if ((get<uint32_t>(m, rec + 0x88) >> 17) & 1) { msg[0x13b] = 1; OrBits(msg, 0x1000); }
  if ((get<uint32_t>(m, rec + 0x88) >> 11) & 1) { msg[0x13c] = 1; OrBits(msg, 0x2000); }
  u32(m, rec + 0x8c) |= 0x1000;
}

void ThreatSense(DodgeManager& m, ThreatSenseEnv& env) {
  if (!env.HeroIsLocal()) return;
  if (!(m.b[0x1d96] & 2)) {
    env.TimeScaleClear();
    return;
  }
  const uint64_t cam = env.Camera();
  env.Config();
  env.HeroPosition();
  const bool heroComp = env.HeroHasComponent();
  const bool busy = env.WebStateBusy();
  const bool watch = (get<uint32_t>(m, 0x1d30) != 0 || uint32_t(env.Frame708() - env.ZipFrame()) < 0x1e) && !busy;
  float minScale = 1.0f;
  bool any = false;
  for (uint32_t i = 0; i < get<uint32_t>(m, kCount); ++i) {
    const size_t rec = kRecords + size_t(i) * kRecordSize;
    const uint64_t actor = env.FindActor(get<uint32_t>(m, rec + 8));
    if (!actor) continue;
    const uint32_t e0 = get<uint32_t>(m, rec + 0x88);
    const bool ranged = (e0 >> 3) & 1;
    bool offScreenRanged = false, halo = false, sense = false, warn = false;
    if (((get<uint32_t>(m, rec + 0x8c) >> 3) & 1)) {
      if (get<int32_t>(m, rec + 4) < 2) {
        float sphere[4];
        if (const float* x = env.ActorTransform(actor)) {
          const sf cx = sf(x[0x10]), cy = sf(x[0x11]), cz = sf(x[0x12]);
          sphere[0] = float(cx * sf(x[0]) + cy * sf(x[4]) + cz * sf(x[8]) + sf(x[0xc]));
          sphere[1] = float(sf(cx * sf(x[1]) + cy * sf(x[5])) + cz * sf(x[9]) + sf(x[0xd]));
          sphere[2] = float(cx * sf(x[2]) + cy * sf(x[6]) + cz * sf(x[10]) + sf(x[0xe]));
          const float s = fmax_sse(fmax_sse(fabs_bits(x[0x1e]), fabs_bits(x[0x1d])), fabs_bits(x[0x1c]));
          sphere[3] = float(sf(s) * sf(x[0x13]));
        } else {
          sphere[0] = 0.0f;
          sphere[1] = FloatFromBits(0xc9800000);
          sphere[2] = 0.0f;
          sphere[3] = 0.0f;
        }
        const bool vis = env.SphereVisible(cam, sphere, -1.0f);
        env.AttackerPosition(actor);
        const bool dodged = m.b[rec + 0x8c] & 1;
        if (watch && ranged && !vis && (get<uint32_t>(m, rec + 0x88) & 1)) offScreenRanged = !dodged;
        const uint32_t e0b = get<uint32_t>(m, rec + 0x88);
        if (!((e0b >> 8) & 1) && !dodged && !(m.b[rec + 0x8c] & 0x82)) halo = true;
        const uint32_t e4 = get<uint32_t>(m, rec + 0x8c);
        if (!(e4 & 0x400083)) {
          const float ts = get<float>(m, rec + 0x6c);
          if (!(ts >= 1.0f)) minScale = fmin_sse(ts, minScale);
        }
        sense = ((e0b >> 12) & 1) || (watch && !dodged && !((e0b >> 6) & 1) && !(e4 & 0x82));
        if (ranged) {
          if (!vis && env.RangedWarnings()) {
            sense = false;
            offScreenRanged = false;
          }
          warn = (e0b & 1) && !dodged;
        }
        if ((e0b >> 26) & 1) warn = false;
      }
    }
    bool haloOn = heroComp ? false : halo;
    bool senseOn = heroComp ? false : sense;
    bool shown = heroComp ? false : offScreenRanged;
    if (env.SenseNeedsUnparryable() && !((get<uint32_t>(m, rec + 0x88) >> 12) & 1)) {
      senseOn = false;
      shown = false;
    }
    if (env.SenseDisabled()) haloOn = false;
    if (haloOn) {
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if (!((f >> 25) & 1)) {
        put<uint32_t>(m, rec + 0x8c, f | (1u << 25));
        if (const uint64_t ss = env.SpiderSense()) env.SenseAdd(ss, get<uint32_t>(m, rec + 8));
      }
    } else {
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if ((f >> 25) & 1) {
        put<uint32_t>(m, rec + 0x8c, f & ~(1u << 25));
        if (const uint64_t ss = env.SpiderSense()) env.SenseRelease(ss, get<uint32_t>(m, rec + 8));
      }
    }
    if (warn) {
      shown = shown || senseOn;
      uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if (env.RangedWarnings()) {
        if (!((f >> 19) & 1)) {
          const double impact = get<double>(m, rec + 0x50);
          const float perfect = get<float>(m, rec + 0x70);
          put<uint32_t>(m, rec + 0x8c, f | (1u << 19));
          const double now = env.Now();
          const double lead = impact > now ? double(sd(impact) - sd(now)) : 0.0;
          const uint64_t a = env.FindActor(get<uint32_t>(m, rec + 8));
          put<uint32_t>(m, rec + 0x18,
                        env.CreateRangedWarning(a, get<uint32_t>(m, rec + 0x1c), float(narrow(sd(lead))), perfect,
                                                get<uint32_t>(m, rec + 0x98)));
        }
      } else if ((f >> 19) & 1) {
        put<uint32_t>(m, rec + 0x8c, f & ~(1u << 19));
        env.ReleaseHandle(get<uint32_t>(m, rec + 0x18));
      }
    } else {
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if ((f >> 19) & 1) {
        put<uint32_t>(m, rec + 0x8c, f & ~(1u << 19));
        env.ReleaseHandle(get<uint32_t>(m, rec + 0x18));
      }
    }
    if (shown) {
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if (!((f >> 8) & 1)) {
        put<uint32_t>(m, rec + 0x8c, f | 0x100);
        const uint64_t a = env.FindActor(get<uint32_t>(m, rec + 8));
        const float r = get<float>(m, rec + 0x64);
        if (!(r != FloatFromBits(0x7149f2ca) && r == r) && !((get<uint32_t>(m, rec + 0x88) >> 3) & 1) && a)
          if (const uint64_t c = env.FindComponent(a, 0xad6ec60)) env.HitReactNotify(c);
      }
    } else {
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if ((f >> 8) & 1) {
        put<uint32_t>(m, rec + 0x8c, f & ~0x100u);
        env.FindActor(get<uint32_t>(m, rec + 8));
      }
    }
    bool registered = shown;
    if (shown || !senseOn) {
      const uint32_t f = get<uint32_t>(m, rec + 0x8c);
      if ((f >> 10) & 1) {
        put<uint32_t>(m, rec + 0x8c, f & ~0x400u);
        env.FindActor(get<uint32_t>(m, rec + 8));
      }
      if (!shown && !senseOn) ThreatWithdraw(m, rec, env);
      else registered = true;
    } else {
      env.AttackerReact(rec);
      registered = true;
    }
    if (registered) ThreatRegisterMessage(m, rec, env);
    any = any || haloOn;
  }
  const uint8_t f96 = m.b[0x1d96];
  if (any) {
    if (!(f96 & 4)) {
      m.b[0x1d96] = f96 | 4;
      if (const uint64_t ss = env.SpiderSense()) env.SenseAdd(ss, 0);
    }
  } else if (f96 & 4) {
    m.b[0x1d96] = f96 & 0xfb;
    if (const uint64_t ss = env.SpiderSense()) env.SenseRelease(ss, 0);
  }
  if (!(minScale >= 1.0f)) env.TimeScaleSet(minScale, -1.0f);
  else env.TimeScaleClear();
}

}  // namespace msm2::state

namespace msm2::state {
namespace {
size_t Entry(uint32_t i) { return 0x1ae0 + size_t(i) * 0x10; }
}  // namespace

void ThreatImmune(DodgeManager& m, size_t rec, uint32_t bits, ThreatImmunityEnv& env) {
  for (uint32_t i = 0; i < get<uint32_t>(m, 0x1ce0); ++i) {
    if (get<uint32_t>(m, Entry(i)) != get<uint32_t>(m, rec)) continue;
    const uint32_t f = get<uint32_t>(m, Entry(i) + 8) & ~bits;
    put<uint32_t>(m, Entry(i) + 8, f);
    if (f == 0) {
      std::memmove(m.b + Entry(i), m.b + Entry(get<uint32_t>(m, 0x1ce0) - 1), 0x10);
      put<uint32_t>(m, 0x1ce0, get<uint32_t>(m, 0x1ce0) - 1);
      break;
    }
  }
  const uint32_t e4 = get<uint32_t>(m, rec + 0x8c);
  if (e4 & bits) return;
  put<uint32_t>(m, rec + 0x8c, e4 | bits);
  env.AddFilter(get<uint32_t>(m, rec + 0xc));
}

void ThreatTimedImmune(DodgeManager& m, size_t rec, uint32_t bits, float time, int32_t mode, bool detach,
                       ThreatImmunityEnv& env) {
  if (!(get<uint32_t>(m, rec + 0x8c) & bits)) return;
  const uint32_t n = get<uint32_t>(m, 0x1ce0);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t s = get<uint32_t>(m, Entry(i));
    if (s == get<uint32_t>(m, rec) || (s == 0 && get<uint32_t>(m, Entry(i) + 4) == get<uint32_t>(m, rec + 0xc))) {
      if (mode == 0) put<float>(m, Entry(i) + 0xc, fmax_sse(get<float>(m, Entry(i) + 0xc), time));
      else if (mode != 1) put<float>(m, Entry(i) + 0xc, time);
      put<uint32_t>(m, Entry(i) + 8, get<uint32_t>(m, Entry(i) + 8) | bits);
      if (detach) put<uint32_t>(m, Entry(i), 0);
      return;
    }
  }
  if (n >= 0x20) {
    env.DropFilter(get<uint32_t>(m, rec + 0xc));
    return;
  }
  put<uint32_t>(m, Entry(n), detach ? 0 : get<uint32_t>(m, rec));
  put<uint32_t>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 4, get<uint32_t>(m, rec + 0xc));
  put<float>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 0xc, time);
  put<uint32_t>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 8, bits);
  u32(m, 0x1ce0) += 1;
}

void ThreatImmunityTick(DodgeManager& m, float dt, ThreatImmunityEnv& env) {
  int32_t alive[32], expired[32];
  int32_t na = 0, ne = 0;
  const auto addTo = [](int32_t* list, int32_t& n, int32_t h) {
    for (int32_t k = 0; k < n; ++k)
      if (list[k] == h) return;
    if (n < 0x20) list[n++] = h;
  };
  for (uint32_t i = 0; i < get<uint32_t>(m, 0x1ce0); ++i) {
    const float t = get<float>(m, Entry(i) + 0xc);
    if (t > dt || !(dt >= 0.0f)) {
      put<float>(m, Entry(i) + 0xc, float(sf(t) - sf(dt)));
      addTo(alive, na, get<int32_t>(m, Entry(i) + 4));
      continue;
    }
    put<float>(m, Entry(i) + 0xc, 0.0f);
    addTo(expired, ne, get<int32_t>(m, Entry(i) + 4));
    if (get<uint32_t>(m, Entry(i)) != 0) {
      for (uint32_t r = 0; r < get<uint32_t>(m, kCount); ++r) {
        const size_t rec = kRecords + size_t(r) * kRecordSize;
        if (get<uint32_t>(m, Entry(i)) != get<uint32_t>(m, rec)) continue;
        u32(m, rec + 0x8c) &= ~get<uint32_t>(m, Entry(i) + 8);
        break;
      }
    }
    std::memmove(m.b + Entry(i), m.b + Entry(get<uint32_t>(m, 0x1ce0) - 1), 0x10);
    put<uint32_t>(m, 0x1ce0, get<uint32_t>(m, 0x1ce0) - 1);
    --i;
  }
  for (uint32_t r = 0; r < get<uint32_t>(m, kCount); ++r) {
    const size_t rec = kRecords + size_t(r) * kRecordSize;
    if (get<uint32_t>(m, rec + 0x8c) & 0x4018000) addTo(alive, na, get<int32_t>(m, rec + 0xc));
  }
  env.FilterObject();
  for (int32_t k = 0; k < ne; ++k) {
    bool kept = false;
    for (int32_t j = 0; j < na; ++j)
      if (alive[j] == expired[k]) { kept = true; break; }
    if (!kept) env.DropFilter(uint32_t(expired[k]));
  }
}

bool ThreatDodgeDirection(DodgeManager& m, size_t rec, const Vec3& dir, ThreatDodgeEnv& env) {
  const uint64_t a = env.FindActor(get<uint32_t>(m, rec + 8));
  if (!a) return false;
  const uint32_t e0 = get<uint32_t>(m, rec + 0x88);
  const uint32_t f = e0 & 0x78000;
  if (f == 0 || f == 0x78000 || ((e0 >> 25) & 1)) return true;
  const float* x = env.ActorMatrix(a);
  const float c = FloatFromBits(0x3f3504e6), nc = FloatFromBits(0xbf3504e6);
  const sf dx = sf(dir.x), dy = sf(dir.y), dz = sf(dir.z);
  if ((e0 >> 15) & 1) {
    if ((sf(x[1]) * dy + sf(x[0]) * dx) + sf(x[2]) * dz >= sf(c)) return true;
  }
  if ((e0 >> 16) & 1) {
    if (!((sf(x[1]) * dy + sf(x[0]) * dx) + sf(x[2]) * dz > sf(nc))) return true;
  }
  if ((e0 >> 17) & 1) {
    if ((sf(x[8]) * dx + sf(x[9]) * dy) + sf(x[10]) * dz >= sf(c)) return true;
  }
  if (!((e0 >> 18) & 1)) return false;
  const sf t = (sf(x[10]) * sf(-1.0f)) * dz - ((sf(x[8]) * sf(1.0f)) * dx + (sf(x[9]) * sf(1.0f)) * dy);
  return t >= sf(c);
}

uint32_t ThreatReact(DodgeManager& m, const uint8_t* cfg, DodgeReactionEvent& event, uint32_t index,
                     DodgeStartDecision* out, ThreatDodgeEnv& env) {
  const size_t rec = kRecords + size_t(index) * kRecordSize;
  if (!env.FindActor(get<uint32_t>(m, rec + 8))) return 0;
  {
    const uint32_t e4 = get<uint32_t>(m, rec + 0x8c);
    if (!((e4 >> 3) & 1)) return 0;
    if (!((get<uint32_t>(m, rec + 0x88) >> 3) & 1) && ((e4 >> 7) & 1)) return 0;
    if (get<int32_t>(m, rec + 4) >= 2) return 0;
  }
  const uint32_t type = get<uint32_t>(m, 0x1d30);
  if (const uint64_t obj = env.FindHandleObject(get<uint32_t>(m, rec + 0x20)))
    if (!env.ModifierAllows(obj, type)) return 0;
  // Jump table 0x1088a0c over types 1..23: 0x400 (the dodge button), 0xc00 (either), 0x800 (16: the jump button).
  static constexpr uint16_t kNeed[23] = {0x400, 0x400, 0x400, 0x400, 0x400, 0x400, 0x400, 0xc00, 0x400, 0x400, 0x400, 0xc00,
                                         0x400, 0x400, 0xc00, 0x800, 0xc00, 0xc00, 0x400, 0xc00, 0xc00, 0x400, 0xc00};
  const uint32_t need = type - 1 < 23 ? kNeed[type - 1] : 0;
  if (!(get<uint32_t>(m, rec + 0x88) & need)) return 0;
  if ((get<uint32_t>(m, rec + 0x8c) >> 17) & 1) return 0;
  const bool dirOk = !m.b[0x1d95] || ThreatDodgeDirection(m, rec, get<Vec3>(m, 0x1d48), env);
  if (get<uint32_t>(m, rec + 0x8c) & 1) return 0;
  u32(m, rec + 0x8c) |= 1;
  const uint32_t e4 = get<uint32_t>(m, rec + 0x8c);
  uint32_t result;
  if (((e4 >> 1) & 1) || !(get<uint32_t>(m, rec + 0x88) & 1) || !dirOk) {
    result = 1;
  } else {
    if (((e4 >> 20) & 1) && env.HeroHasThreatSensor()) result = 2;
    else result = ((get<uint32_t>(m, rec + 0x8c) >> 13) & 1) | 2;
    if (get<uint32_t>(m, rec + 0x88) & 0x21) ThreatImmune(m, rec, 0x8000, env);
    const uint32_t t = get<uint32_t>(m, 0x1d30);
    if (t - 0xc > 2) {
      float x3 = get<float>(m, rec + 0x7c);
      bool immune = x3 >= 0.0f;
      if (!immune && t == 0x17) {
        x3 = get<float>(cfg, 0x10a0);
        immune = x3 >= 0.0f;
      }
      if (!immune && cfg[0xbc] && result == 2) {
        x3 = get<float>(cfg, 0x98 + size_t(env.DifficultyIndex()) * 4);
        immune = true;
      } else if (!immune && cfg[0xbd] && result == 3) {
        x3 = fmax_sse(get<float>(cfg, 0x98 + size_t(env.DifficultyIndex()) * 4), get<float>(cfg, 0xac));
        immune = true;
      }
      if (immune) ThreatTimedImmune(m, rec, 0x8000, x3, 0, false, env);
    }
  }
  if (out) {
    const uint32_t e0 = get<uint32_t>(m, rec + 0x88);
    out->flags[9 - 4] |= uint8_t((e0 >> 20) & 1);
    out->flags[8 - 4] |= uint8_t((e0 >> 30) & 1);
    if (result == 3 && !((e0 >> 28) & 1)) out->flags[7 - 4] = 1;
    if (((get<uint32_t>(m, rec + 0x88) >> 29) & 1) && result == 2) out->flags[7 - 4] = 1;
  }
  const uint32_t hero = env.HeroId();
  uint8_t* msg = env.Post(Msg(0x49d7b75d, hero, hero));
  put<uint32_t>(msg, 0x138, get<uint32_t>(m, rec + 8));
  OrBits(msg, 0x200);
  put<uint32_t>(msg, 0x13c, get<uint32_t>(m, rec + 0x88));
  OrBits(msg, 0x400);
  put<uint32_t>(event.b, 0x170, result);
  OrBits(event.b, 0x1000);
  env.SendTo(event, get<uint32_t>(m, rec + 8));
  return result;
}

void ThreatBeatPass(DodgeManager& m, ThreatDodgeEnv& env) {
  uint32_t target = 0;
  int32_t move = 0;
  const bool beat = env.BeatToThePunch(target, move);
  env.PacketScope(0);
  bool begun = false;
  for (uint32_t i = 0; i < get<uint32_t>(m, kCount); ++i) {
    const size_t rec = kRecords + size_t(i) * kRecordSize;
    if (beat && get<uint32_t>(m, rec + 8) == target) {
      const uint32_t e0 = get<uint32_t>(m, rec + 0x88);
      if (!((e0 >> 3) & 1) && ((get<uint32_t>(m, rec + 0x8c) >> 3) & 1) && (e0 & 0x81) == 0x81 && !((e0 >> 21) & 1)) {
        if (const uint64_t a = env.FindActor(get<uint32_t>(m, rec + 8))) {
          if (const uint64_t c = env.FindComponent(a, 0xadf08f0)) {
            if (!begun) {
              begun = true;
              env.PacketBegin(move);
            }
            if (env.Interrupts(c)) {
              ThreatImmune(m, rec, 0x10000, env);
              continue;
            }
          }
        }
      }
    }
    if (!(m.b[rec + 0x8e] & 1)) continue;
    const uint32_t n = get<uint32_t>(m, 0x1ce0);
    bool done = false;
    for (uint32_t k = 0; k < n; ++k) {
      const uint32_t s = get<uint32_t>(m, Entry(k));
      if (s == get<uint32_t>(m, rec) || (s == 0 && get<uint32_t>(m, Entry(k) + 4) == get<uint32_t>(m, rec + 0xc))) {
        put<float>(m, Entry(k) + 0xc, fmax_sse(get<float>(m, Entry(k) + 0xc), FloatFromBits(0x3d886595)));
        put<uint32_t>(m, Entry(k) + 8, get<uint32_t>(m, Entry(k) + 8) | 0x10000);
        done = true;
        break;
      }
    }
    if (done) continue;
    if (n > 0x1f) {
      env.DropFilter(get<uint32_t>(m, rec + 0xc));
      continue;
    }
    put<uint32_t>(m, Entry(n), get<uint32_t>(m, rec));
    put<uint32_t>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 4, get<uint32_t>(m, rec + 0xc));
    put<uint32_t>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 0xc, 0x3d886595);
    put<uint32_t>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 8, 0x10000);
    u32(m, 0x1ce0) += 1;
  }
  if (begun) env.PacketScope(1);
  env.PacketScope(2);
}

}  // namespace msm2::state

namespace msm2::state {

void ThreatDamageImmunity(DodgeManager& m, uint32_t target, uint32_t bits, float time, ThreatImmunityEnv& env) {
  for (uint32_t i = 0; i < get<uint32_t>(m, kCount); ++i) {
    const size_t rec = kRecords + size_t(i) * kRecordSize;
    const bool hit = m.b[rec + 0x9e] & 2;
    if (!((get<uint32_t>(m, rec + 8) == target && !hit) || (get<uint32_t>(m, rec + 0xc) == target && hit))) continue;
    if (!(get<uint32_t>(m, rec + 0x8c) & bits)) continue;
    const uint32_t n = get<uint32_t>(m, 0x1ce0);
    bool done = false;
    for (uint32_t k = 0; k < n; ++k) {
      const uint32_t s = get<uint32_t>(m, Entry(k));
      if (s == get<uint32_t>(m, rec) || (s == 0 && get<uint32_t>(m, Entry(k) + 4) == get<uint32_t>(m, rec + 0xc))) {
        const float t = fmax_sse(time, get<float>(m, Entry(k) + 0xc));
        put<uint32_t>(m, Entry(k) + 8, get<uint32_t>(m, Entry(k) + 8) | bits);
        put<float>(m, Entry(k) + 0xc, t);
        done = true;
        break;
      }
    }
    if (done) continue;
    if (n >= 0x20) {
      env.DropFilter(get<uint32_t>(m, rec + 0xc));
      continue;
    }
    put<uint32_t>(m, Entry(n), get<uint32_t>(m, rec));
    put<uint32_t>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 4, get<uint32_t>(m, rec + 0xc));
    put<float>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 0xc, time);
    put<uint32_t>(m, Entry(get<uint32_t>(m, 0x1ce0)) + 8, bits);
    u32(m, 0x1ce0) += 1;
  }
}

void ThreatHitReset(DodgeManager& m) {
  m.b[0x1d98] &= 0xdf;
  put<uint64_t>(m, 0x1d58, 0);
  for (uint32_t i = 0; i < get<uint32_t>(m, kCount); ++i) {
    const size_t rec = kRecords + size_t(i) * kRecordSize;
    put<uint64_t>(m, rec + 0x58, 0);
    m.b[rec + 0x9c] = 0;
    u32(m, rec + 0x8c) &= 0xffdfffff;
  }
}

size_t ThreatRecordOf(const DodgeManager& m, uint32_t handle) {
  for (uint32_t i = 0; i < get<uint32_t>(m, kCount); ++i)
    if (get<uint32_t>(m, kRecords + size_t(i) * kRecordSize + 8) == handle) return kRecords + size_t(i) * kRecordSize;
  return 0;
}

void ThreatRecoveryTimeScale(DodgeManager& m, bool chase, ThreatTimeScaleEnv& env) {
  if (!(m.b[0x1d98] & 0x10)) return;
  env.Config();
  env.Enable();
  size_t ref = chase ? 0x100 : 0xe0;
  if (get<uint32_t>(m, 0x1d34) == 3) ref = chase ? 0x110 : 0xf0;
  const uint8_t* prius = env.Prius(ref);
  uint32_t name = env.NameHash(ref);
  const uint8_t* cfg = env.Config();
  // Jump table 0x108aadc over dodge types 1..22: the HeroDodgeGround entries of types 1..7 and 22.
  static constexpr uint16_t kEntry[22] = {0x138, 0x1c0, 0x248, 0x2d0, 0x358, 0x3e0, 0x4f0, 0, 0, 0, 0,
                                          0,     0,     0,     0,     0,     0,     0,     0,     0,     0, 0x468};
  const uint32_t type = get<uint32_t>(m, 0x1d30);
  if (type - 1 < 22 && kEntry[type - 1] != 0) {
    const size_t e = kEntry[type - 1];
    if (cfg[e + 0x60]) {
      prius = env.Prius(e + 0x68);
      name = env.NameHash(e + 0x68);
    }
  }
  if (prius && 1.0f > get<float>(prius, 0x40)) env.Apply(prius, name);
}

}  // namespace msm2::state
