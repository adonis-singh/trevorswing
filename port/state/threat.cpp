// MSM2's attack queue and records (threat.h, docs/re/spider-sense.md). Each function follows the native body named
// in its comment, call for call.
#include "msm2/threat.h"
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
