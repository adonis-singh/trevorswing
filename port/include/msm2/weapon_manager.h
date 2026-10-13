// HeroWeaponManagerLocal (the hero's weapon manager: [cache+0xd0] and [cache+0xd8] are the same object) accessors the weapon transition, the fire states and
// the web shooter call (docs/re/web-shooter.md). Layout of MSM2 v1.131.0.0; only the fields used are named.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::weapon {

#pragma pack(push, 1)
struct WeaponManager {
  uint8_t pad0[0x744];
  uint8_t f744;        // +0x744 bits 0 and 1 block firing (0x3746780)
  uint8_t pad745[0x82c - 0x745];
  uint32_t f82c;       // +0x82c bit 0 blocks firing, bit 1: the +0x120 object's +0x68 decides
  uint8_t pad830[0x858 - 0x830];
  float f858, f85c;    // +0x858 / +0x85c cooldowns of the two slot kinds
  uint8_t pad860[0x878 - 0x860];
  int32_t mode;        // +0x878
  int32_t override_;   // +0x87c
  uint32_t modeFrame;  // +0x880 the frame value of the last mode change
  uint32_t overrideFrame;  // +0x884
  uint8_t state;       // +0x888
  uint8_t pad889[0x8d0 - 0x889];
  uint64_t slot0Weapon;  // +0x8d0 the weapon of slot 0 while bit 4 of +0x8f1 is set (0x115bac0)
  uint8_t pad8d8[0x8f1 - 0x8d8];
  uint8_t f8f1;        // +0x8f1 bit 4: slot 0's weapon is +0x8d0 and the other slots have none
  uint8_t pad8f2[0x910 - 0x8f2];
  uint32_t slot;       // +0x910 the selected slot
  uint32_t kind;       // +0x914 the weapon kind (1 or 9 usable)
  uint32_t handle;     // +0x918 the weapon handle
  uint8_t pad91c[4];
  uint64_t fireTime;   // +0x920 the f64 game time of the last fire request (the bits)
  uint64_t f928;       // +0x928 a request handed in from outside: the trigger index and, at +0x92c, the fire result (taken by the poll when that is 1)
  uint32_t f930;       // +0x930 its weapon handle
  uint8_t f934;        // +0x934 bit 4: the gadget buttons are polled (0x115e770: only with weapons in the slots 6 .. 9); bit 2 read by 0x146e150
  uint8_t pad935[0x940 - 0x935];
};
#pragma pack(pop)
static_assert(offsetof(WeaponManager, mode) == 0x878 && offsetof(WeaponManager, slot) == 0x910 && offsetof(WeaponManager, fireTime) == 0x920 &&
              offsetof(WeaponManager, f928) == 0x928 && offsetof(WeaponManager, slot0Weapon) == 0x8d0 && offsetof(WeaponManager, f8f1) == 0x8f1 &&
              offsetof(WeaponManager, f934) == 0x934 && sizeof(WeaponManager) == 0x940);

struct WeaponManagerEnv {
  virtual ~WeaponManagerEnv() = default;
  virtual uint64_t WeaponOf(uint32_t handle) = 0;  // 0x3747290(manager, handle): the weapon object or 0
  virtual bool SlotKind(uint64_t weapon, uint32_t slot, uint32_t* kind) = 0;  // 0x185a9b0(weapon, slot) (class 0x18b5f6c5): its +0x60; false without
  virtual uint32_t SlotCount(uint64_t weapon) = 0;  // 0x3737980
  virtual bool SlotsCompatible(uint64_t weapon, uint32_t selected, uint32_t other) = 0;  // weapon vf +0x440(weapon, slot(selected), slot(other))
  virtual uint32_t Frame() = 0;       // the u32 global 0xc10e708
  virtual uint64_t TimeBits() = 0;    // the f64 global 0xc10e6e0 as bits
  virtual bool HasObj60() = 0;        // [[this+0x8d8]+0x60] != null
  virtual bool Obj60Vf70(uint32_t a) = 0;  // its vf +0x70(a)
  virtual bool HasObj120() = 0;       // [[this+0x8d8]+0x120] != null
  virtual uint32_t Obj120F68() = 0;   // its +0x68
  // The actor's HeroWeaponStateFiring component (class 0xb2639b0, [this+0x10]): 0 without.
  virtual uint64_t FiringComp() = 0;
  virtual uint8_t FiringF194(uint64_t comp) = 0;   // its +0x194
  virtual float FiringF17c(uint64_t comp) = 0;     // its +0x17c
  virtual float FiringTime(uint64_t comp) = 0;     // 0x3673d70(comp): the time in the state
};

int32_t WeaponMode(const WeaponManager& m);                                   // 0x115c140
void SetMode(WeaponManager& m, int32_t v, WeaponManagerEnv& env);              // 0x115cb90
void SetOverride(WeaponManager& m, int32_t v, WeaponManagerEnv& env);          // 0x115cbb0
void ClearOverride(WeaponManager& m, WeaponManagerEnv& env);                   // 0x115b440
void SetState(WeaponManager& m, uint8_t v);                                    // 0x115ca20
void ClearF928(WeaponManager& m);                                              // 0x115d990
void FireDone(WeaponManager& m, WeaponManagerEnv& env);                        // 0x115e0e0
bool Ready(WeaponManager& m, WeaponManagerEnv& env);                           // 0x115dd50
bool CanFire(const WeaponManager& m, WeaponManagerEnv& env);                   // vf +0x108 0x115ab10
void SelectedSlot(WeaponManager& m, uint64_t* slotWord, uint32_t* handle, WeaponManagerEnv& env);  // 0x115db00
bool FiringActive(WeaponManagerEnv& env);                                      // 0x115c720
bool FiringStarted(WeaponManagerEnv& env);                                     // 0x115dfb0: the Firing component's +0x194 set
bool FiringOver(WeaponManagerEnv& env);                                        // 0x115e000 (with 0x146f8c0)

}  // namespace msm2::weapon
