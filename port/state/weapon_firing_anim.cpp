// HeroWeaponStateFiring's animation side (msm2/weapon_firing.h): the requests 0x146f1c0 / 0x146f0e0, 0x146f340, the mirror 0x1470e70, the batch's 0x14702a0 and
// 0x1470990, and OnExit 0x146ea70 with the manager's 0x115ca50 / 0x115caa0, from the disassembly.
#include <cstring>
#include <initializer_list>

#include "msm2/weapon_firing.h"

namespace msm2::weapon {
namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Set(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float F(const uint8_t* p, size_t off) { return Get<float>(p, off); }
constexpr uint32_t kNever = 0x7149f2cau;  // 1e30
bool Finite(float v) { return (__builtin_bit_cast(uint32_t, v) & 0x7f800000u) != 0x7f800000u; }
// The entity's rate within -20 .. 20 (vmaxss, vminss); the caller tests that it is finite.
void SetRate(uint8_t* entity, float rate) {
  Set<uint32_t>(entity, 8, Get<uint32_t>(entity, 8) | 1);
  const float low = rate > -20.0f ? rate : -20.0f;
  Set<float>(entity, 0x404, low < 20.0f ? low : 20.0f);
}
// 0x3112660(now, target, step): now moved toward target by at most step.
float Approach(float now, float target, float step) {
  const float d = target - now;
  const bool up = 0.0f <= d;
  const float size = up ? d : -d;
  const float move = size < step ? size : step;
  return (up ? move : -move) + now;
}
float EarlyTime(uint8_t* entity, FiringAnimEnv& env) {
  const float t = env.EventTime(entity, kAllowEarlyTransition);
  return 0.0f < t ? t : __builtin_bit_cast(float, kNever);
}
// 0x14711f0, and the end of 0x146f0e0
void CheckAdditive(const uint8_t* s, FiringAnimEnv& env) {
  const uint8_t* e = env.Entity(Get<uint32_t>(s, 0x118));
  if (e && (Get<uint32_t>(e, 4) >> 1 & 1) == 0) env.NotAdditive();
}
// The rate and phase a re-requested animation takes over from the one it replaces (0x14702a0).
bool Again(uint8_t* s, size_t handleOff, size_t timeOff, uint8_t* old, FiringAnimEnv& env) {
  const float phase = F(old, 0x3f4), rate = F(old, 0x404);
  uint8_t* e = env.Entity(env.Request(Get<uint32_t>(old, 0)));
  if (!e) return false;
  FiringEntityPrepare(e, env);
  Set<uint32_t>(s, handleOff, Get<uint32_t>(e, 0x42c));
  Set<float>(s, timeOff, EarlyTime(e, env));
  env.SetPhase(e, phase);
  if (Finite(rate)) SetRate(e, rate);
  return true;
}

}  // namespace

void FiringFireAnim(uint8_t* s, FiringAnimEnv& env) {
  const uint32_t h = env.Request(Get<uint32_t>(s, 0x138));
  Set<uint32_t>(s, 0x114, h);
  if (uint8_t* e = env.Entity(h)) Set<float>(s, 0x184, EarlyTime(e, env));
}

void FiringAdditiveAnim(uint8_t* s, FiringAnimEnv& env) {
  const uint32_t h = env.Request(Get<uint32_t>(s, 0x13c));
  Set<uint32_t>(s, 0x118, h);
  if (uint8_t* e = env.Entity(h)) Set<float>(s, 0x188, EarlyTime(e, env));
  CheckAdditive(s, env);
}

void FiringEntityPrepare(uint8_t* entity, FiringAnimEnv& env) {
  if (!entity) return;
  env.EntityFlag(entity, 0xbcb74ebfu, true);
  for (const uint32_t tag : {0x06341694u, 0xe2e03384u, 0x5398d53bu, 0x3b8958d4u, 0x6db5aa73u, 0x5357f7e0u}) env.EntityPin(entity, tag);
}

void FiringMirror(const WeaponManager& m, uint8_t* entity, FiringAnimEnv& env) {
  constexpr uint32_t kMirror = 0x65df552d, kAimHorizontal = 0xb9381d66;
  if (!entity || (m.f8f1 & 8) == 0) return;
  uint8_t* playing = env.Entity(env.Playing());
  if (!playing || playing == entity) return;
  int32_t main = 0;
  const bool has = env.EntityInt(playing, kMirror, &main);
  if (!env.EntityBound(entity, kMirror)) {
    if (has) env.EntitySetInt(entity, main, kMirror);
    env.EntityFlag(entity, kMirror, true);
  }
  int32_t own = 0;
  if (!env.EntityInt(entity, kMirror, &own) || own == 0) return;
  float aim = 0.0f;
  env.GraphFloat(kAimHorizontal, &aim);
  env.EntityFlag(entity, kAimHorizontal, false);
  env.EntitySetFloat(entity, kAimHorizontal, 1.0f - aim);
  env.EntityFlag(entity, kAimHorizontal, true);
}

void FiringBaseAnim(uint8_t* s, WeaponManager& m, const uint8_t* debug, FiringAnimEnv& env) {
  uint8_t* mraw = reinterpret_cast<uint8_t*>(&m);
  if (s[0x196] == 0 && m.state == 3) {
    s[0x18c] = m.state;
    if (!env.Entity(Get<uint32_t>(s, 0x11c))) {
      const uint8_t* e = env.CurrentOf(Get<uint32_t>(s, 0x12c));
      if (e && (Get<uint32_t>(e, 4) >> 21 & 1) == 0) {
        Set<uint32_t>(s, 0x11c, Get<uint32_t>(e, 0x42c));
        Set<uint32_t>(s, 0x130, Get<uint32_t>(e, 0x3c8));
      }
    }
    const bool had = env.Entity(Get<uint32_t>(s, 0x11c)) != nullptr;
    if (!had || s[0x197] != 0) {
      // The aim driver for the main driver's class (inlined 0x146f590(state, state + 0x198, .., state + 0x15c)).
      const uint8_t* cfg = env.Config();
      const uint8_t* playing = env.Entity(env.Playing());
      const uint32_t main = playing ? Get<uint32_t>(playing, 0) : 0;
      Set<float>(s, 0x15c, 1.0f);
      const uint8_t* match = nullptr;
      if ((debug[0] == 0 || env.Tag(0x5398d53bu) != 0xf467ab84u) && main != 0) {
        for (uint32_t i = 0; i < Get<uint32_t>(cfg, 0xb0); ++i) {
          const uint8_t* a = env.AimAnim(i);
          const uint32_t name = Get<uint32_t>(a, 0x14);
          if (name != 0 && name == main && Get<uint32_t>(a, 0x24) != 0) {
            match = a;
            break;
          }
        }
      }
      uint32_t cls;
      bool byDefault = false;
      if (match) {
        s[0x198] = match[0x28];
        cls = Get<uint32_t>(match, 0x24);
      } else {
        s[0x198] = 0;
        byDefault = true;
        if (env.ActorFlag(0x180000)) Set<uint32_t>(s, 0x15c, Get<uint32_t>(cfg, 0x90));
        cls = Get<uint32_t>(cfg, 0xa4);
      }
      Set<uint32_t>(s, 0x12c, cls);
      bool request = cls != 0;
      if (request && had && cls == Get<uint32_t>(s, 0x134) && byDefault && debug[1] == 0) {
        // The same class again: only when its clips would now be others (a probe's identity against the playing one's).
        const uint32_t probe = env.Probe(cls);
        request = false;
        if (uint8_t* e = env.Entity(probe)) {
          const uint32_t id = env.Ready(e);
          if (id != 0 && id != Get<uint32_t>(s, 0x130)) request = true;
        }
        env.ProbeFree(probe);
      }
      if (request) {
        if (uint8_t* e = env.Entity(env.Request(Get<uint32_t>(s, 0x12c)))) {
          FiringEntityPrepare(e, env);
          const uint32_t name = Get<uint32_t>(s, 0x12c);
          Set<uint32_t>(s, 0x134, name);
          Set<uint32_t>(s, 0x11c, Get<uint32_t>(e, 0x42c));
          Set<uint32_t>(s, 0x130, Get<uint32_t>(e, 0x3c8));
          Set<uint32_t>(mraw, 0x864, name);
          if (e[0x1e] != 0 && s[0x198] != 0) {
            s[0x198] = 0;
            env.SetPhase(e, env.LayerPhase());
          }
        }
        if (s[0x197] != 0) {
          uint8_t* fire = env.Entity(Get<uint32_t>(s, 0x114));
          if (fire && (debug[2] != 0 || (Get<uint32_t>(fire, 4) >> 21 & 1) == 0)) Again(s, 0x114, 0x184, fire, env);
          uint8_t* additive = env.Entity(Get<uint32_t>(s, 0x118));
          if (additive && (Get<uint32_t>(additive, 4) >> 21 & 1) == 0 && Again(s, 0x118, 0x188, additive, env)) CheckAdditive(s, env);
        }
      }
      s[0x197] = 0;
    }
  } else {
    env.Release(Get<uint32_t>(s, 0x11c), 1.0f);
    Set<uint32_t>(s, 0x11c, 0);
    Set<uint64_t>(s, 0x130, 0);
    Set<uint32_t>(mraw, 0x864, 0);
  }
  if (uint8_t* e = env.Entity(Get<uint32_t>(s, 0x11c))) {
    if (e[0x1e] != 0) {
      const float rate = F(e, 0x404), layer = env.LayerRate();
      if (rate < layer || rate > layer) {
        if (Finite(layer)) SetRate(e, layer);
      }
    }
    FiringMirror(m, e, env);
  }
  s[0x198] = 0;
}

void FiringWeights(uint8_t* s, const WeaponManager& m, float dt, FiringAnimEnv& env) {
  uint8_t* fire = env.Entity(Get<uint32_t>(s, 0x114));
  uint8_t* additive = env.Entity(Get<uint32_t>(s, 0x118));
  const float t = env.TimeInState();
  float hold = F(s, 0x164);
  float aim;  // the aim weight's target: 1, or 0 once the pitch hold is over
  if (s[0x18c] != 1) {
    aim = hold >= 0.0f && t > hold ? 0.0f : 1.0f;
    if (fire && t >= F(s, 0x160)) {
      const float post = F(s, 0x180);
      if (post > 0.0f) {
        const float length = F(fire, 0x400);
        const float done = length * F(fire, 0x3f4);
        const float rate = (length - done) / post;
        if (Finite(rate)) SetRate(fire, rate);
        if (additive && Finite(rate)) SetRate(additive, rate);
      } else {
        SetRate(fire, 1.0f);
        if (additive) SetRate(additive, 1.0f);
      }
    }
  } else {
    // Stance 1 (the partial tween): the two hands' weights and the wrist snap.
    float span, to;
    if (hold >= 0.0f && t >= hold) span = F(s, 0x168) - hold, to = 0.0f;
    else span = F(s, 0x160), to = 1.0f;
    Set<float>(s, 0x14c, span > 0.0f ? Approach(F(s, 0x14c), to, dt / span) : to);
    const float fireTime = F(s, 0x160);
    Set<float>(s, 0x150, fireTime > 0.0f ? Approach(F(s, 0x150), 0.0f, dt / fireTime) : 0.0f);
    const float snap = F(s, 0x174);
    float wrist = 0.0f;
    if (to != 0.0f) {
      if (t >= snap) wrist = 1.0f;
      span = F(s, 0x178) - snap;
    }
    if (span > 0.0f) wrist = Approach(F(s, 0x154), wrist, dt / span);
    Set<float>(s, 0x154, wrist);
    hold = F(s, 0x164);
    aim = hold >= 0.0f && t > hold ? 0.0f : 1.0f;
    if (fire && fire[0x1e] != 0) {
      const float rate = env.LayerRate();
      if (Finite(rate)) SetRate(fire, rate);
      if (additive) {
        const float again = env.LayerRate();
        if (Finite(again)) SetRate(additive, again);
      }
    }
  }
  if (const uint32_t name = Get<uint32_t>(s, 0x140)) env.SetVar(name, F(s, 0x14c));
  if (const uint32_t name = Get<uint32_t>(s, 0x148)) env.SetVar(name, F(s, 0x154));
  const auto early = [&](size_t handle, size_t time) {
    const uint8_t* e = env.Entity(Get<uint32_t>(s, handle));
    if (e && F(e, 0x400) * F(e, 0x3f4) >= F(s, time)) {
      env.Release(Get<uint32_t>(s, handle), 1.0f);
      Set<uint32_t>(s, time, kNever);
    }
  };
  early(0x114, 0x184);
  early(0x118, 0x188);
  const float span = aim == 1.0f ? F(s, 0x160) : F(s, 0x168) - F(s, 0x164);
  if (span > 0.0f) aim = Approach(F(s, 0x158), aim, dt / span);
  Set<float>(s, 0x158, aim);
  env.SetVar(kAimWeightVar, aim);
  FiringMirror(m, fire, env);
}

void FiringExit(uint8_t* s, WeaponManager& m, bool again, FiringAnimEnv& env) {
  uint8_t* mraw = reinterpret_cast<uint8_t*>(&m);
  env.BaseExit();
  if (uint8_t* w = env.Weapon(Get<uint32_t>(s, 0x100))) env.WeaponExit(w);
  const float blend = F(s, 0x168) - F(s, 0x164);
  // 0x115ca50(manager, hand, weight, time) and 0x115caa0(manager, weight, time)
  if (const uint32_t hand = Get<uint32_t>(s, 0x190); hand <= 2) {
    Set<float>(mraw, 0x840 + 4 * size_t(hand), F(s, 0x14c));
    Set<float>(mraw, 0x84c + 4 * size_t(hand), blend > 0.0f ? blend : 0.0f);
  }
  Set<float>(mraw, 0x838, F(s, 0x158));
  Set<float>(mraw, 0x83c, blend);
  const bool keep = env.HandWeaponFlag();
  uint8_t* fire = env.Entity(Get<uint32_t>(s, 0x114));
  if (fire && !keep) {
    env.EntityFlag(fire, 0xb9381d66u, true);
    env.EntityFlag(fire, 0x9de5bef1u, true);
  }
  if (s[0x18c] == 2) return;
  if (!again) {
    env.Release(Get<uint32_t>(s, 0x11c), F(s, 0x15c));
    env.Release(Get<uint32_t>(s, 0x114), 1.0f);
    Set<uint32_t>(s, 0x184, kNever);
    env.Release(Get<uint32_t>(s, 0x118), 1.0f);
    Set<uint32_t>(s, 0x188, kNever);
    Set<uint32_t>(mraw, 0x864, 0);
  } else if (fire && (fire[4] & 4) != 0) {
    // 0x146f300 and 0x146f2c0: a looping fire animation does not outlive its shot
    env.Release(Get<uint32_t>(s, 0x114), 1.0f);
    Set<uint32_t>(s, 0x184, kNever);
    env.Release(Get<uint32_t>(s, 0x118), 1.0f);
    Set<uint32_t>(s, 0x188, kNever);
  }
}

}  // namespace msm2::weapon
