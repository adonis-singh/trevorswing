// WeaponBase vf22 0x3732fd0, WeaponWebShooter vf22 0x1886870 and WeaponGame vf87 0x1857a80 / vf50 0x1857c40 / vf92 0x1859a30 (msm2/weapon_web_shooter.h), from the
// disassembly.
#include <cstring>

#include "msm2/weapon_web_shooter.h"

namespace msm2::weapon {
namespace {

uint32_t U32(const uint8_t* p, size_t off) {
  uint32_t v;
  std::memcpy(&v, p + off, 4);
  return v;
}
size_t Slot(uint32_t index) { return 0x188 + size_t(index) * 0x38; }

}  // namespace

bool WeaponTryFire(uint8_t* w, uint64_t input, float f, uint32_t index, uint32_t out[2], TryFireEnv& env) {
  out[0] = index;
  if (index >= env.ModeCount()) return false;
  const uint8_t* mode = env.ModeDef(index);
  const uint32_t kind = env.TriggerKind(index);
  uint32_t result = U32(mode, 0x10);
  const uint8_t slot = w[Slot(index)];
  // the slot states a kind takes: 3: 1 or 3; 4 and 11: 1 to 3; any other: 1
  if (kind == 3) {
    if ((uint8_t(slot - 1) & 0xfd) != 0) return false;
  } else if (kind == 4 || kind == 11) {
    if (uint8_t(slot - 1) > 2) return false;
  } else if (slot != 1) {
    return false;
  }
  uint8_t in[4];
  env.ReadInputs(in, input, f, mode);
  if (w[0x569] != 0) {
    in[1] = in[0];
    if ((in[0] != 0 || in[2] != 0) && env.CanFire(mode)) w[0x569] = 0;
  }
  bool wanted = false;  // dil
  bool charge = true;   // bpl: a refused charge test is reported (vf89)
  switch (kind) {
    case 1: wanted = charge = in[0] != 0; break;
    case 2: wanted = charge = in[1] != 0; break;
    case 3: case 5: case 6: wanted = in[1] != 0, charge = in[0] != 0; break;
    case 4:
      charge = in[0] != 0;
      if (slot == 1) wanted = in[1] != 0, result = 9;
      else if (slot == 2) wanted = true, result = in[1] != 0 ? 9 : 1;
      else if (slot == 3) result = 0;
      break;
    case 7: wanted = charge = in[2] != 0; break;
    case 8: wanted = charge = in[3] != 0; break;
    case 9:
      wanted = charge = in[0] != 0;
      if (env.Vf76(false)) result = 1;
      else result = env.Vf77() ? 2 : 8;
      break;
    case 10:
      if (in[2] != 0) {
        if (env.Vf76(in[0] != 0)) result = 1, wanted = true;
        else if (env.Vf77()) result = 2, wanted = true, charge = false;  // bpl cleared; nothing reads it for result 2
      } else if (in[0] != 0) {
        result = 8, wanted = true;
      }
      break;
    case 11:
      charge = in[0] != 0, wanted = in[1] != 0;
      if (env.Vf79(in[1])) wanted = true, result = 1;
      else if (env.Vf80(in[0], in[1], in[2])) wanted = true, result = 9;
      else if (env.Vf81(in[1], in[2])) wanted = true, result = 2;
      else if (slot == 3) wanted = true, result = 0xa;
      else result = 0;
      break;
    default: break;  // kind 0 and 12 up: nothing wanted
  }
  if (!env.CanFire(mode)) {
    if (wanted) env.Refused(mode);
    return false;
  }
  if (in[0] != 0 || in[2] != 0) w[0x569] = 0;
  if (!wanted) return false;
  if (result == 9 || result == 1 || result == 8) {
    if (U32(mode, 0x1c) != 0x10 && !env.ChargeTest(1.0f, index)) {
      if (result != 8 && charge) env.ChargeRefused(index);
      return false;
    }
  }
  out[1] = result;
  return true;
}

bool WebShooterTryFire(uint8_t* w, uint64_t input, float f, uint32_t index, uint32_t out[2], TryFireEnv& env) {
  if (env.TriggerKind(index) != 0xc) return WeaponTryFire(w, input, f, index, out, env);
  out[0] = index;
  if (index >= env.ModeCount()) return false;
  const uint8_t* mode = env.ModeDef(index);
  const int32_t slot = int8_t(w[Slot(index)]);  // 0x37379f0: movsx
  if (uint32_t(slot - 1) > 2) return false;
  if (env.FireDisabled()) return false;
  uint8_t in[4];
  env.ReadInputs(in, input, f, mode);
  uint32_t result;
  bool can;
  if (slot == 1) {
    result = 9;
    can = env.CanFire(mode);
    if (in[1] == 0) return false;
  } else if (slot == 2) {
    result = in[1] != 0 ? 9 : 1;
    can = env.CanFire(mode);
  } else {
    env.CanFire(mode);
    return false;
  }
  if (!can) {
    if (slot != 2) return false;
    env.Refused(mode);
    env.Cancel(index);
    return false;
  }
  if (result == 9) {
    if (U32(mode, 0x1c) != 0x10 && !env.ChargeTest(1.0f, index)) {
      env.Cancel(index);
      return false;
    }
  } else {
    env.SetSlotState(index, 3);
  }
  out[1] = result;
  return true;
}

bool WeaponGameCanFire(const uint8_t* mode, WeaponGameEnv& env) {
  const uint32_t flags = U32(mode, 0x14);
  if (flags & 0x28) {
    const uint8_t* c = env.UserComponent();
    if (c && U32(c, 0x68) == 0) return false;
  }
  if (flags & 0x40) {
    const uint8_t* c = env.UserComponent();
    if (c && U32(c, 0x68) != 0) return false;
  }
  return env.BaseCanFire(mode);
}

bool WeaponGameChargeTest(const uint8_t* w, float amount, uint32_t index, WeaponGameEnv& env) {
  const float needed = env.ChargeNeeded(amount, index);
  if (!env.HasAmmo() || (w[0x6cc] & 1) != 0 || env.ChargeTestOff()) return true;
  const float have = env.ChargeOf(index);
  return have >= (needed > 0.0f ? needed : 0.0f);  // vmaxss needed, 0 (a NaN gives 0); vcomiss, setae: an unordered charge fails
}

void WeaponGameReadInputs(uint8_t* w, uint8_t out[4], const uint8_t* input, float f, const uint8_t* mode, WeaponInputEnv& env) {
  constexpr uint32_t kButtonCache = 0xb21fc70, kUserState = 0xb224210, kFiringState = 0xb2639b0;
  const uint8_t* user = env.User();
  const uint8_t* cache = user ? env.FindComponent(user, kButtonCache) : nullptr;
  if (!cache || !input) return env.BaseReadInputs(out, input, f, mode);
  int32_t entry;
  std::memcpy(&entry, mode + 8, 4);
  const uint32_t button = U32(input + int64_t(entry) * 0x18, 0x14);
  std::memcpy(w + 0x67c, &button, 4);
  if (button == 0) return env.BaseReadInputs(out, input, f, mode);
  bool sinceDown = false;
  if (const uint8_t* state = env.FindComponent(user, kUserState)) sinceDown = (state[0x934] & 0x10) != 0;
  if (env.FindComponent(user, kFiringState)) sinceDown = true;
  bool fires = false;
  if (const uint8_t* component = env.ManagerComponent(w + 0x5c8)) {
    const uint8_t* manager;
    std::memcpy(&manager, component + 0xd8, 8);
    if (manager) {
      uint64_t owner;
      std::memcpy(&owner, w + 0x10, 8);
      const uint32_t slot = env.ManagerSlot(manager, owner);
      fires = env.ManagerFiresA(manager, slot) && env.ManagerFiresB(manager, slot);
    }
  }
  out[0] = fires || env.Pressed(cache, button, f, sinceDown);
  out[1] = env.Held(cache, button, 0.2f, -1.0f);
  out[2] = env.Tapped(cache, button, f, 1e30f);
  out[3] = env.Tapped(cache, button, f, env.TapMaxHold());
}

}  // namespace msm2::weapon
