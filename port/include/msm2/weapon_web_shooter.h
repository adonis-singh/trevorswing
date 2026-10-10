// WeaponWebShooter (vtable 0x53b5d98): the overrides ported so far. Recon: docs/re/web-shooter.md.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::weapon {

#pragma pack(push, 1)
struct WebShooterTap {
  uint8_t pad0[0x6d0];
  double tapTime;     // +0x6d0 the game time (global 0xc10e6e0) of the last tap that armed the hold
  uint32_t tapHold;   // +0x6d8 nonzero while a tap is being held for the charged shot
};
#pragma pack(pop)
static_assert(offsetof(WebShooterTap, tapTime) == 0x6d0 && offsetof(WebShooterTap, tapHold) == 0x6d8);

struct WebShooterInputEnv {
  virtual ~WebShooterInputEnv() = default;
  virtual uint64_t User() = 0;                         // 0x3737cb0(this): the weapon's user actor or 0
  virtual uint64_t ManagerComponent(uint64_t user) = 0;  // the user's component 0xb2240a0 (HeroWeaponManager) or 0
  virtual bool ComponentVf108(uint64_t comp) = 0;      // its vf +0x108
  virtual double Now() = 0;                            // the f64 global 0xc10e6e0
  // WeaponGame vf92 0x1859a30(this, out, a3, a4, input): the base input read, when no tap is being held.
  virtual void BaseReadInputs(uint32_t* out) = 0;
};

// vf92 0x1886a60 (vtable +0x2e0): the fire-input word of the user for the weapon's trigger. While a tap is held (+0x6d8) and neither the manager
// component is gone nor 0.25 s have passed since +0x6d0, the word is 0x1000001 for a trigger value (input +8) with only bits 0 and 3 clear of
// mask 0xfffffff6 and not 8, else 0; without a held tap WeaponGame's own read answers. input8: the trigger value, the u32 at the input block's +8.
void WebShooterReadInputs(WebShooterTap& w, uint32_t input8, uint32_t* out, WebShooterInputEnv& env);

}  // namespace msm2::weapon
