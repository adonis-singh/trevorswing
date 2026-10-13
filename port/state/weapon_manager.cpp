// HeroWeaponManagerLocal accessors (msm2/weapon_manager.h), from the disassembly.
#include <cstring>

#include "msm2/weapon_manager.h"

namespace msm2::weapon {

int32_t WeaponMode(const WeaponManager& m) { return m.override_ != 0 ? m.override_ : m.mode; }
void SetMode(WeaponManager& m, int32_t v, WeaponManagerEnv& env) { m.mode = v, m.modeFrame = env.Frame(); }
void SetOverride(WeaponManager& m, int32_t v, WeaponManagerEnv& env) { m.override_ = v, m.overrideFrame = env.Frame(); }
void ClearOverride(WeaponManager& m, WeaponManagerEnv& env) { m.override_ = 0, m.modeFrame = env.Frame(); }
void SetState(WeaponManager& m, uint8_t v) { m.state = v; }
void ClearF928(WeaponManager& m) { m.f928 = 0; }
void FireDone(WeaponManager& m, WeaponManagerEnv& env) { m.fireTime = env.TimeBits(); }

bool Ready(WeaponManager& m, WeaponManagerEnv& env) {
  if (m.kind != 0 && ((m.kind - 1u) & 0xfffffff7u) == 0) return env.WeaponOf(m.handle) != 0;
  return false;
}

bool CanFire(const WeaponManager& m, WeaponManagerEnv& env) {
  if (!((m.f744 & 3) == 0)) return false;  // 0x3746780
  if (env.HasObj60() && env.Obj60Vf70(0x13)) return false;
  if (m.f82c & 1) return false;
  if (m.f82c & 2) {
    if (env.HasObj120()) return env.Obj120F68() != 0;
  }
  return true;
}

void SelectedSlot(WeaponManager& m, uint64_t* slotWord, uint32_t* handle, WeaponManagerEnv& env) {
  // vucomiss 0, x; je: equal or unordered
  const auto zero = [](float v) { return v == 0.0f || v != v; };
  if ((zero(m.f858) || zero(m.f85c)) && m.kind != 0) {
    if (const uint64_t weapon = env.WeaponOf(m.handle)) {
      uint32_t kind;
      if (env.SlotKind(weapon, m.slot, &kind)) {
        bool go = false;
        uint32_t want = 0;
        if (kind == 0) {
          if (zero(m.f858)) go = true, want = 1;
        } else if (kind == 1) {
          if (zero(m.f85c)) go = true, want = 0;
        }
        if (go) {
          const uint32_t count = env.SlotCount(weapon);
          for (uint32_t i = 0; i < count; i++) {
            if (i == m.slot) continue;
            uint32_t k;
            if (env.SlotKind(weapon, i, &k) && k == want && env.SlotsCompatible(weapon, m.slot, i)) {
              m.slot = i;
              break;
            }
          }
        }
      }
    }
  }
  // the u64 at +0x910: the slot and the kind
  *slotWord = uint64_t(m.slot) | uint64_t(m.kind) << 32;
  *handle = m.handle;
}

bool FiringActive(WeaponManagerEnv& env) { return env.FiringComp() != 0; }

bool FiringStarted(WeaponManagerEnv& env) {
  const uint64_t comp = env.FiringComp();
  return comp && env.FiringF194(comp) != 0;
}

bool FiringOver(WeaponManagerEnv& env) {
  const uint64_t comp = env.FiringComp();
  if (!comp) return true;
  if (env.FiringF194(comp) != 0) return false;
  // 0x146f8c0: +0x194 clear, then the time in state >= +0x17c (vcomiss; setae: unordered is false)
  const float t = env.FiringTime(comp);
  return t >= env.FiringF17c(comp);
}

}  // namespace msm2::weapon
