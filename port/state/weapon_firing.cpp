// HeroWeaponStateFiring (msm2/weapon_firing.h): the timed state's time 0x3676890, the init 0x146e870, OnEnter 0x146ec80 with the timers 0x146f900, the update
// 0x1470ff0 with the fire 0x146f3d0, and the Local's CheckTransitions 0x1471710 with 0x146e150, from the disassembly.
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
const uint8_t* Raw(const WeaponManager& m) { return reinterpret_cast<const uint8_t*>(&m); }
TimedState& Phase(uint8_t* s) { return *reinterpret_cast<TimedState*>(s + 0x108); }
float F(const uint8_t* p, size_t off) { return Get<float>(p, off); }
// 0x115bf50(manager, hand)
float HandWeight(const WeaponManager& m, uint32_t hand) { return hand > 2 ? 0.0f : F(Raw(m), 0x840 + 4 * size_t(hand)); }
// The weapon's own fire time (+0x6bc) when it has one, else the config's.
float FireTime(const uint8_t* w, const uint8_t* cfg, size_t off) {
  if (w) {
    const float own = F(w, 0x6bc);
    if (own >= 0.0f) return own;
  }
  return F(cfg, off);
}
// The animation's rate, kept within -20 .. 20 (the entity's +0x404, flag bit 0 of +8); not written for a rate that is not finite.
void SetRate(uint8_t* entity, float rate) {
  if ((__builtin_bit_cast(uint32_t, rate) & 0x7f800000u) == 0x7f800000u) return;
  Set<uint32_t>(entity, 8, Get<uint32_t>(entity, 8) | 1);
  const float low = rate > -20.0f ? rate : -20.0f;
  Set<float>(entity, 0x404, low < 20.0f ? low : 20.0f);
}

}  // namespace

float TimedStateTime(const TimedState& s, TimedStateEnv& env) {
  float t;
  double object;
  if (s.flags & 2) t = env.Clock2();
  else if (s.flags & 4) t = float(env.InputTime());
  else if ((s.flags & 8) && env.ObjectTime(s.handle, &object)) t = float(object);
  else t = float(env.GameTime());
  const float d = t - s.time;
  return d > 0.0f ? d : 0.0f;
}

void FiringInit(uint8_t* s, uint32_t actorHandle, TimedStateEnv& env) {
  s[0x10a] = uint8_t((s[0x10a] & 0xf9) | 8);
  Set<uint32_t>(s, 0x110, actorHandle);
  TimedStateSet(Phase(s), 0, env);
  Set<uint32_t>(s, 0x138, 0xda3e8326u);
  Set<uint64_t>(s, 0x13c, 0);
  Set<uint64_t>(s, 0x12c, 0);
  Set<uint32_t>(s, 0x134, 0);
  Set<uint32_t>(s, 0x194, 0x101);
  Set<uint64_t>(s, 0x144, 0);
  Set<uint32_t>(s, 0x14c, 0);
  Set<uint32_t>(s, 0x154, 0);
  Set<float>(s, 0x15c, 1.0f);
  for (const size_t off : {0x160, 0x164, 0x168, 0x16c, 0x170, 0x174, 0x178, 0x17c, 0x180}) Set<float>(s, off, -1.0f);
  Set<uint32_t>(s, 0x190, 0);
  s[0x198] = 0;
  Set<uint32_t>(s, 0x184, 0x7149f2cau);
  Set<uint32_t>(s, 0x188, 0x7149f2cau);
}

void FiringTimers(uint8_t* s, const WeaponManager& m, const uint8_t* def, uint32_t result, FiringEnv& env) {
  const uint8_t* cfg = env.Config();
  uint8_t* w = env.Weapon(Get<uint32_t>(s, 0x100));
  s[0x128] = 0;
  Set<float>(s, 0x180, -1.0f);
  Set<float>(s, 0x158, F(Raw(m), 0x838));
  const uint32_t flags = Get<uint32_t>(def, 0x14);
  if ((Raw(m)[0x745] & 3) == 0 && (flags >> 1 & 1) != 0) {
    s[0x195] = 0;
  } else if (Get<uint32_t>(def, 0x20) == 0x10 || Get<uint32_t>(def, 0xc) == 0xc) {
    s[0x194] = 0;
    s[0x195] = 0;
  }
  s[0x129] = uint8_t(flags >> 10 & 1);
  const uint32_t aimType = env.AimType();
  bool charged = false;
  if (env.ModeClass(def) == kModeClass) {
    Set<uint32_t>(s, 0x138, Get<uint32_t>(def, 0x44));
    if (aimType == 0 && Get<uint32_t>(def, 0xa4) != 0 && env.WeaponCfg221(w)) Set<uint32_t>(s, 0x138, Get<uint32_t>(def, 0xa4));
    Set<uint32_t>(s, 0x13c, Get<uint32_t>(def, 0x94));
    charged = Get<uint32_t>(def, 0xc) == 0xc;
  }
  const bool left = Get<uint32_t>(s, 0x190) == 1;
  if (Get<uint32_t>(s, 0x138) == 0) {
    if (charged && s[0x18c] == 3 && env.AnimFlag(0x180000)) {
      s[0x18c] = 4;
      s[0x196] = 1;
    }
    const uint8_t stance = s[0x18c];
    if (stance == 3) {
      Set<uint32_t>(s, 0x12c, env.StanceAnim());
      if (env.ActorFlag8000()) Set<uint32_t>(s, 0x138, left ? 0x6428fd35u : 0xb069c2eau);
      else Set<uint32_t>(s, 0x138, left ? 0x10dfef3du : 0x7da387eau);
    } else if (stance == 4) {
      Set<uint32_t>(s, 0x138, left ? 0x10dfef3du : 0x7da387eau);
    } else if (stance == 1) {
      Set<uint32_t>(s, 0x138, left ? 0xc6acc5cbu : 0x23a80d26u);
    } else if (stance == 0) {
      if (env.AnimFlag(0x8000) && env.Hero1453e20()) Set<uint32_t>(s, 0x138, 0x17de6a2fu);
      else Set<uint32_t>(s, 0x138, left ? 0x29f12e80u : 0xda3e8326u);
    }
  }
  float rate = -1.0f;
  if (s[0x195] == 0) {
    s[0x129] = 1;
    Set<uint32_t>(s, 0x138, 0);
    Set<uint32_t>(s, 0x160, 0);
  } else {
    if (s[0x18c] == 2) {
      float t = env.PlayingEventTime();
      if (!(t >= 0.0f)) t = FireTime(w, cfg, 0xd0);
      Set<float>(s, 0x160, t);
    } else {
      float animTime, t;
      if (env.HipFire() && w && env.WeaponCfg221(w) && env.AimType() == 0) {
        t = FireTime(w, cfg, 0xd4);
        animTime = __builtin_bit_cast(float, env.GraphWord());
      } else {
        animTime = env.AnimEventTime(Get<uint32_t>(s, 0x138));
        if (!(animTime >= 0.0f)) animTime = F(cfg, 0xcc);
        t = FireTime(w, cfg, 0xd0);
      }
      Set<float>(s, 0x160, t);
      if (w && (env.WeaponVf14(w) >> 24 & 1) != 0) rate = 1.0f;
      else if (t > 0.0f) rate = animTime / t;
      else rate = 1.0f;
    }
    const float base = F(s, 0x160);
    switch (s[0x18c]) {
      case 2:
        s[0x129] = 1;
        Set<uint32_t>(s, 0x138, 0);
        [[fallthrough]];
      case 0: {
        const float hold = base + F(cfg, 0xd8);
        Set<float>(s, 0x164, hold);
        Set<float>(s, 0x168, hold + F(cfg, 0xdc));
        Set<float>(s, 0x17c, base + F(cfg, 0xe0));
        const float stop = F(cfg, 0xe4);
        if (stop > 0.0f) Set<float>(s, 0x16c, stop + base);
        break;
      }
      case 1: {
        const float hold = F(cfg, 0x60) + base;
        Set<float>(s, 0x164, hold);
        Set<float>(s, 0x168, hold + F(cfg, 0x64));
        Set<uint32_t>(s, 0x17c, Get<uint32_t>(cfg, 0x74));
        const float snap = F(cfg, 0x6c);
        Set<float>(s, 0x174, snap);
        Set<float>(s, 0x178, snap + F(cfg, 0x70));
        Set<float>(s, 0x16c, hold + F(cfg, 0x68));
        Set<uint32_t>(s, 0x140, left ? 0xe6b558a7u : 0x6d8f9707u);
        Set<uint32_t>(s, 0x144, left ? 0x6d8f9707u : 0xe6b558a7u);
        Set<uint32_t>(s, 0x148, left ? 0x1023e5aau : 0x13c87d07u);
        Set<float>(s, 0x14c, HandWeight(m, left ? 1 : 0));
        Set<float>(s, 0x150, HandWeight(m, left ? 0 : 1));
        break;
      }
      case 3:
      case 4: {
        float blend = -1.0f;
        const float pitch = F(cfg, 0x88);
        if (pitch > 0.0f) {
          const float hold = pitch + base;
          Set<float>(s, 0x164, hold);
          if (hold > 0.0f) blend = hold + F(cfg, 0x8c);
        } else {
          Set<float>(s, 0x164, -1.0f);
        }
        Set<float>(s, 0x168, blend);
        Set<float>(s, 0x17c, base + F(cfg, 0xe0));
        Set<float>(s, 0x16c, base + F(cfg, 0x84));
        Set<uint32_t>(s, 0x180, Get<uint32_t>(cfg, 0x80));
        Set<float>(s, 0x14c, HandWeight(m, left ? 1 : 0));
        Set<float>(s, 0x150, HandWeight(m, left ? 0 : 1));
        break;
      }
      default: break;
    }
  }
  // The phase by the trigger's kind: the single shots and the tap (1, 2, 7 .. 10) fire in phase 3, a charge-up (4) there only for the result 1.
  TimedState& phase = Phase(s);
  switch (Get<uint32_t>(s, 0x124)) {
    case 1: case 2: case 7: case 8: case 9: case 10:
      TimedStateSet(phase, 3, env);
      s[0x10a] &= 0xfe;
      break;
    case 4: TimedStateSet(phase, result == 1 ? 3 : 1, env); break;
    case 11: case 12: TimedStateSet(phase, 1, env); break;
    default: TimedStateSet(phase, 4, env); break;
  }
  if (s[0x195] != 0) {
    const uint8_t stance = s[0x18c];
    if (stance == 2) {
      Set<uint32_t>(s, 0x114, env.PlayingHandle());
    } else if (stance == 3 || stance == 4 || Get<uint32_t>(s, 0x138) != 0) {
      env.WamPrepare();
      env.FireAnim();
      if (Get<uint32_t>(s, 0x13c) != 0) env.AdditiveAnim();
    }
  }
  uint8_t* entity = env.AnimEntity(Get<uint32_t>(s, 0x114));
  if (!entity && s[0x129] == 0) Set<uint32_t>(s, 0x160, 0);  // no fire animation where one is needed: the shot leaves at once
  if (entity) {
    env.EntityPrepare(entity);
    if (rate >= 0.0f) {
      SetRate(entity, rate);
      if (uint8_t* additive = env.AnimEntity(Get<uint32_t>(s, 0x118))) SetRate(additive, rate);
    }
  }
  env.AnimBatches();
  if (!env.AnimEntity(Get<uint32_t>(s, 0x11c))) {
    const uint32_t v = Get<uint32_t>(Raw(m), 0x864);
    if (v != 0) env.GraphClear(v);
  }
}

void FiringEnter(uint8_t* s, WeaponManager& m, const uint8_t* request, FiringEnv& env) {
  uint8_t* mraw = reinterpret_cast<uint8_t*>(&m);
  env.BaseEnter(request);
  Set<uint32_t>(s, 0x100, Get<uint16_t>(request, 0x23));
  Set<uint32_t>(s, 0x120, request[0x2a]);
  Set<uint32_t>(s, 0x124, 0);
  s[0x18c] = m.state;
  env.ActorFlagSet();
  uint8_t* w = env.Weapon(Get<uint32_t>(s, 0x100));
  const uint8_t* def = nullptr;
  if (w) {
    const uint32_t trigger = Get<uint32_t>(s, 0x120);
    def = env.Mode(w, trigger);
    env.WeaponEntered(w, trigger);
    const float rps = env.RoundsPerSecond(w);
    const float interval = 1.0f / rps;
    const float tiny = __builtin_bit_cast(float, 0x2edbe6ffu), least = __builtin_bit_cast(float, 0x3d086595u);  // f32s 0x5305700 (1e-10) and 0x5367168 (0.0333)
    const float v = tiny < __builtin_fabsf(rps) ? interval : 0.0f;
    Set<float>(s, 0x170, v > least ? v : least);
    if (Get<uint32_t>(request, 0x26) == 9) {
      env.WeaponVf23(w, trigger);
      s[0x194] = 0;
    }
  }
  if (def) {
    Set<uint32_t>(s, 0x124, Get<uint32_t>(def, 0xc));
    if (env.ModeClass(def) == kModeClass) {
      const uint32_t hand = Get<uint32_t>(def, 0x60);
      if (hand != 2) Set<uint32_t>(s, 0x190, hand);
    }
  }
  // 0x115bee0(manager, handle): which of the manager's ten 0x28-byte slots (+0x6c the handle) holds the weapon
  int32_t slot = -1;
  for (int32_t i = 0; i < 10; ++i)
    if (Get<uint32_t>(mraw, 0x6c + 0x28 * size_t(i)) == Get<uint32_t>(s, 0x100)) {
      slot = i;
      break;
    }
  Set<uint32_t>(mraw, 0x874, request[0x25]);
  if (mraw[0x8f0] & 4) {
    mraw[0x8f0] &= uint8_t(~4);
    env.ManagerF8f0Cleared();
  }
  const uint32_t hand = Get<uint32_t>(s, 0x190);
  if (slot != -1) env.SelectSlot(hand == 1, uint32_t(slot));
  // 0x115ca80(manager, hand): the last fire's time and hand, which the hand pick 0x115bae0 reads
  Set<double>(mraw, 0x890, env.GameTime());
  Set<uint32_t>(mraw, 0x88c, hand);
  FiringTimers(s, m, def, Get<uint32_t>(request, 0x26), env);
  env.EnterTail(w);
}

void FiringFire(uint8_t* s, const WeaponManager& m, FiringEnv& env) {
  s[0x194] = 0;
  uint8_t* w = env.Weapon(env.FireHandle(Get<uint32_t>(s, 0x100)));
  if (env.AimComponent()) {
    if (uint8_t* alt = env.AltWeapon()) {
      if (env.AltA(alt) && env.AltB(alt)) {
        w = alt;
      } else if (env.AimComponentType() != 0 && env.AimTarget()) {
        const uint8_t* target = env.TargetComponent();
        if (target && target[0x181] != 0 && env.TargetTest()) w = alt;
      }
    }
  }
  if (!w) return;
  uint32_t trigger = Get<uint32_t>(s, 0x120);
  if (m.f8f1 & 8) {
    if (uint8_t* entity = env.AnimEntity(Get<uint32_t>(s, 0x114))) {
      int32_t v = 0;
      if (env.EntityInt(entity, 0x65df552du, &v) && float(v) != 0.0f) trigger = env.OtherTrigger(Get<uint32_t>(s, 0x120), Get<uint32_t>(s, 0x100));
    }
  }
  env.WeaponFire(w, trigger);
}

void FiringUpdate(uint8_t* s, const WeaponManager& m, FiringEnv& env) {
  uint8_t* entity = env.AnimEntity(Get<uint32_t>(s, 0x114));
  TimedState& phase = Phase(s);
  switch (int8_t(phase.state)) {
    case 1: {
      if (entity) {
        const uint64_t bit = 1ull << (entity[0x1e] & 63);
        if ((env.GraphMask(0) & bit) != 0 && (env.GraphMask(1) & bit) == 0) return;
      }
      TimedStateSet(phase, 2, env);
      return;
    }
    case 2:
      if (s[0x128] == 0 && (!entity || !env.GraphDone(entity[0x1e]))) return;
      TimedStateSet(phase, 3, env);
      return;
    case 3: break;
    default: return;
  }
  if (s[0x194] != 0) {
    const float fireTime = F(s, 0x160);
    if (!(0.0f > fireTime) && TimedStateTime(phase, env) >= fireTime) FiringFire(s, m, env);
    if (s[0x194] != 0) return;
  }
  const uint8_t stance = s[0x18c], now = m.state;
  const float length = F(s, 0x16c);
  bool over = !(0.0f >= length) && TimedStateTime(phase, env) >= length;
  if (!over) over = (uint8_t(stance - 3) <= 1) != (uint8_t(now - 3) <= 1) || (stance == 3) != (now == 3);
  if (!over) over = stance != 2 && now == 2;
  if (!over) {
    if (uint8_t(stance - 3) <= 1) return;
    if (entity && !env.GraphDone(entity[0x1e])) return;
  }
  TimedStateSet(phase, 4, env);
}

bool WeaponIdleReadyRequest(const FiringLocal& d, const WeaponManager& m, FiringCheckEnv& env) {
  const int32_t slot = env.SlotOf(d.handle);
  const uint8_t* object = slot != -1 ? env.SlotObject(slot) : nullptr;
  if (env.HeroStateIsA() && (m.f934 & 4) != 0 && env.RequestIdleReady(4)) return true;
  if (!object) return false;
  const uint32_t key = (uint32_t(Get<uint16_t>(object, 8)) & 0x7ff) << 20 | (Get<uint32_t>(object, 0xc) & 0xfffff);
  if (key == d.key) return false;
  if (!env.ManagerVf32()) return false;
  uint8_t flags = 0;
  if (env.HeroStateIsA() || env.ManagerVf54()) {
    if (env.ManagerVf35() || env.ManagerVf54()) flags = int8_t(Raw(m)[0x8f0]) < 0 || env.ManagerVf54() ? 1 : 2;
  }
  return env.RequestIdleReady(flags);
}

bool FiringCheck(FiringLocal& d, const uint8_t* s, const WeaponManager& m, FiringCheckEnv& env) {
  const uint8_t phase = s[0x108];
  uint8_t* w = env.Weapon(d.handle);
  if (!w && env.RequestIdleReady(0)) return true;
  const bool canFire = env.ManagerCanFire();
  const int32_t slot = env.SlotOf(d.handle);
  if (!canFire || slot == -1) {
    if (d.released == 0 && (d.kind == 3 || d.kind == 4 || d.kind == 11)) {
      d.words.index = 0;
      d.words.result = 0;
    } else if (s[0x194] != 0 || s[0x108] == 4) {
      if (env.RequestIdleReady(0)) return true;
    } else if (!canFire) {
      return false;
    }
  }
  const uint32_t result = d.words.result;
  if (result == 0) {
    if (d.released == 0) {
      d.released = 1;
      if (d.kind == 11) {
        if (int8_t(w[0x188 + 0x38 * size_t(d.trigger)]) == 3) env.WeaponVf25(w, d.trigger);
        else env.WeaponVf26(w, d.trigger);
      } else if (d.kind == 3) {
        env.WeaponVf25(w, d.trigger);
      } else if (d.kind == 4) {
        if (phase == 2) env.WeaponVf26(w, d.trigger);
        else d.released = 0;
      }
    }
  } else if (result == 1 && d.kind == 4 && phase == 2) {
    env.Fire();
  } else if (result == 1 || result == 2) {
    if (env.FiringRequest()) {
      d.reentered = 1;
      return true;
    }
  }
  if (int8_t(w[0x188 + 0x38 * size_t(d.trigger)]) == 1 && WeaponIdleReadyRequest(d, m, env)) return true;
  if (s[0x108] != 4) return false;
  return env.RequestIdleReady(0);
}

}  // namespace msm2::weapon
