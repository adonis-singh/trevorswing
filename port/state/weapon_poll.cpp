// The hero's weapon poll (msm2/weapon_poll.h): the timed state 0x3676910 / 0x3738420, WeaponGame vf21 0x1858060, the driver's 0x146daf0 / 0x146dd50 / 0x146e350 and
// the manager's 0x115df30 / 0x115e100 / 0x115bac0 / 0x115dd90 / 0x115dc50 / 0x115d980, from the disassembly.
#include <cstring>

#include "msm2/weapon_poll.h"

namespace msm2::weapon {
namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Set(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

constexpr uint32_t kNoAnnounceClass = 0x31cfefeb;

void Clear(PollWords& d) { d = {0, 0, 0xffffffffu}; }
// The manager's dword +0x744 has 0x300: the byte +0x745's low two bits.
bool Blocked300(const WeaponManager& m) { return (reinterpret_cast<const uint8_t*>(&m)[0x745] & 3) != 0; }
// 0x115bac0(manager, slot)
uint8_t* Weapon(WeaponManager& m, uint32_t slot, WeaponPollEnv& env) {
  if ((m.f8f1 & 0x10) == 0) return env.SlotWeapon(slot);
  return slot == 0 ? reinterpret_cast<uint8_t*>(m.slot0Weapon) : nullptr;
}

}  // namespace

void TimedStateSet(TimedState& s, uint8_t state, TimedStateEnv& env) {
  float t;
  double object;
  if (s.flags & 2) t = env.Clock2();
  else if (s.flags & 4) t = float(env.InputTime());
  else if ((s.flags & 8) && env.ObjectTime(s.handle, &object)) t = float(object);
  else t = float(env.GameTime());
  if (s.state != state) s.previous = s.state;
  s.flags |= 1;
  s.time = t;
  s.state = state;
}

void WeaponSetSlotState(uint8_t* w, uint32_t index, uint8_t state, uint32_t stamp, TimedStateEnv& env) {
  uint8_t* slot = w + 0x188 + size_t(index) * 0x38;
  TimedStateSet(*reinterpret_cast<TimedState*>(slot), state, env);
  Set<uint32_t>(slot, 0x28, stamp);
}

void WeaponGameTryFireAll(const uint8_t* w, uint64_t input, float f, uint32_t out[2], FireAllEnv& env) {
  uint32_t hand = 2;
  if (env.HasManager()) hand = env.Hand();
  if (env.HasConfig()) {
    const uint32_t n = env.ModeCount();
    bool firing = false, busy = false;
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t kind = env.TriggerKind(i);
      if (kind == 4 || kind - 11 <= 1) continue;
      const uint8_t state = w[0x188 + size_t(i) * 0x38];
      if (state == 3) firing = true;
      else if (env.ConfigF140() != 0 && state > 2) busy = true;
    }
    if (firing || busy) return;
    for (uint32_t i = 0; i < n; ++i) {
      const uint8_t* def = env.ModeDef(i);
      const bool ofHand = def && Get<uint32_t>(def, 0x60) == hand;
      uint32_t answer[2] = {0, 0};
      if (!env.TryFire(input, f, i, answer)) continue;
      if (ofHand) {
        out[0] = answer[0], out[1] = answer[1];
        return;
      }
      if (out[1] == 0) out[0] = answer[0], out[1] = answer[1];
    }
  }
  if (out[0] >= env.ModeTotal()) return;
  const uint8_t* mode = env.Mode(out[0]);
  if (Get<uint32_t>(mode, 0xc) != 0xc || out[1] != 1) return;
  const bool two = w[0x624] == 2;
  const int32_t charged = env.ChargedIndex(two, out[0]);
  if (charged < 0) return;
  out[0] = uint32_t(charged);
  if (two) env.ChargedEvent(charged);
}

void WeaponPollOne(PollWords& d, uint8_t* w, PollButton* input, uint32_t action, WeaponPollEnv& env) {
  const PollButton first = input[0];
  if (action != 0) input[0] = {env.Device(), 0, 0, action};
  if (w) {
    w[0xac] = 0;
    w[0x111] = 0;
    uint32_t flags = Get<uint32_t>(w, 0x68) | 0x80 | 0x20000;
    const uint8_t* mv = env.Mover();
    const float dt = Get<float>(mv, 0x44c);
    const float inv = 0.0f < dt ? 1.0f / dt : 0.0f;  // vcmpltss 0, dt; vblendvps: an unordered dt gives 0
    Set<float>(w, 0xec, (Get<float>(mv, 0x2d4) - Get<float>(mv, 0x3c4)) * inv);
    Set<float>(w, 0xf0, (Get<float>(mv, 0x2d8) - Get<float>(mv, 0x3c8)) * inv);
    Set<float>(w, 0xf4, (Get<float>(mv, 0x2dc) - Get<float>(mv, 0x3cc)) * inv);
    Set<float>(w, 0xf8, inv * Get<float>(mv, 0x304));
    Set<float>(w, 0xfc, inv * Get<float>(mv, 0x308));
    Set<float>(w, 0x100, inv * Get<float>(mv, 0x30c));
    Set<uint64_t>(w, 0x114, Get<uint64_t>(mv, 0x2f8));
    Set<uint32_t>(w, 0x11c, Get<uint32_t>(mv, 0x300));
    flags |= 0x2000 | 0x4000 | 0x40000;
    uint32_t actor = 0;
    if (env.MoverActor(&actor)) flags |= 0x200000;
    else actor = 0, flags &= ~0x200000u;
    Set<uint32_t>(w, 0x130, actor);
    Set<uint32_t>(w, 0x68, flags);
    env.TryFireAll(w, input, 0.2f, &d.index);
    if (d.result != 0) {
      d.handle = Get<uint32_t>(w, 0x5bc);
      if (((d.result - 1) & 0xfffffff7u) == 0) env.Aim(w);
    }
  }
  input[0] = first;
}

void WeaponPoll(PollWords& d, WeaponManager& m, WeaponPollEnv& env, WeaponManagerEnv& me) {
  PollButton table[12];
  const uint64_t device = env.Device();
  for (int i = 0; i < 11; ++i) table[i] = {device, 0, 0, kPollActions[i]};
  table[11] = {};
  Clear(d);
  // 0x115dd90 / 0x115dc50 / 0x115d990: a request handed in
  if (uint32_t(m.f928 >> 32) == 1 && me.WeaponOf(m.f930) != 0) {
    d.index = uint32_t(m.f928), d.result = uint32_t(m.f928 >> 32), d.handle = m.f930;
    ClearF928(m);
  }
  bool gadgets = false;
  if (m.f934 & 0x10) gadgets = !env.GadgetsBlocked();
  if (gadgets) {
    for (uint32_t i = 0; i < 4 && d.result == 0; ++i) WeaponPollOne(d, Weapon(m, 6 + i, env), table, kGadgetActions[i], env);
    if (d.result != 0) env.GadgetTaken();
  } else {
    if (d.result == 0) WeaponPollOne(d, Weapon(m, 3, env), table, 0, env);
    if (d.result == 0 && !env.Slot0Blocked()) WeaponPollOne(d, Weapon(m, 0, env), table, 0, env);
  }
  if (d.result != 0) {
    m.slot = 0, m.kind = 0;  // 0x115d980
    const uint32_t result = d.result;
    if (FiringStarted(me) && result == 1) Clear(d);
  } else if (Ready(m, me)) {
    uint64_t word;
    SelectedSlot(m, &word, &d.handle, me);
    d.index = uint32_t(word), d.result = uint32_t(word >> 32);
  }
  if (d.result == 0 || env.ManagerCanFire()) return;
  const uint64_t weapon = me.WeaponOf(d.handle);
  const uint8_t* mode = weapon ? env.ModeOf(weapon, d.index) : nullptr;
  if (Blocked300(m) || !mode || (Get<uint32_t>(mode, 0x14) >> 1 & 1) == 0) {
    Clear(d);
    m.slot = 0, m.kind = 0;
  }
}

bool FireNeedsHeroState(const WeaponManager& m, FiringRequestEnv& env, WeaponManagerEnv& me) {
  const int32_t mode = WeaponMode(m);
  if (mode == 3) return true;
  if (mode != 2) return false;
  const uint32_t frame = me.Frame(), hero = env.HeroF_b70();
  return !(hero > m.modeFrame && hero >= frame);
}

void StoreRequest(WeaponManager& m, const PollWords& d, WeaponManagerEnv& me) {
  if (m.kind == 0 || ((m.kind - 1) & 0xfffffff7u) != 0 || me.WeaponOf(m.handle) == 0) m.fireTime = me.TimeBits();
  m.slot = d.index, m.kind = d.result;
  m.handle = d.handle;
}

bool WeaponFiringRequest(PollWords& d, WeaponManager& m, FiringRequestEnv& env, WeaponManagerEnv& me) {
  const uint32_t result = d.result;
  if (result == 8) {
    const uint64_t weapon = me.WeaponOf(d.handle);
    if (weapon && env.ManagerCanFire()) env.WeaponVf78(weapon);
    Clear(d);
    return false;
  }
  if (result == 2) {
    const uint32_t index = d.index;
    if (const uint64_t weapon = me.WeaponOf(d.handle)) env.WeaponCancel(weapon, index);
    Clear(d);
    return false;
  }
  if (result != 1 && result != 9) return false;
  const uint32_t handle = d.handle;
  const uint64_t weapon = me.WeaponOf(handle);
  const bool can = env.ManagerCanFire();
  const uint32_t index = d.index;
  const uint8_t* mode = weapon ? env.ModeOf(weapon, index) : nullptr;
  const bool direct = !Blocked300(m) && mode && (Get<uint32_t>(mode, 0x14) >> 1 & 1) != 0;
  if (!weapon) {
    Clear(d);
    return false;
  }
  if (direct) {
    env.WeaponVf24(weapon, index);
    return false;
  }
  if (!can) return false;
  if (FireNeedsHeroState(m, env, me) || FiringStarted(me)) {
    StoreRequest(m, d, me);
    return false;
  }
  if (mode) {
    const uint32_t shot = Get<uint32_t>(mode, 0x28);
    if (shot < env.ShotCount(weapon) && env.ShotClass(weapon, shot) != kNoAnnounceClass) env.ShotAnnounce(weapon, shot);
  }
  uint8_t request[0x30] = {};
  env.RequestInit(request);
  request[0x25] = reinterpret_cast<const uint8_t*>(&m)[0x874];
  Set<uint16_t>(request, 0x23, uint16_t(handle));
  Set<uint32_t>(request, 0x26, result);
  request[0x2a] = uint8_t(index);
  return env.RequestFiring(request);
}

}  // namespace msm2::weapon
