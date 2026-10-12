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

// The weapon's try-fire decision, asked every frame once per trigger (fire mode) index: WeaponBase vf22 0x3732fd0 (vtable +0xb0) and WeaponWebShooter's override
// 0x1886870, which answers itself for a mode of trigger kind 0xc and hands every other kind to the base. w: the weapon; read here are the trigger's slot state, the
// i8 at +0x188 + 0x38 * index (0x37379f0), and the byte +0x569 (the base clears it once a pressed trigger may fire).
struct TryFireEnv {
  virtual ~TryFireEnv() = default;
  virtual uint32_t ModeCount() = 0;                    // the u32 at [w+0x48] +0xd8: the weapon config's fire modes
  virtual const uint8_t* ModeDef(uint32_t index) = 0;  // [0x3984880([w+0x48], index) +0x18]: the mode's definition (+0x10 its fire result, +0x1c == 0x10: no charge test)
  virtual uint32_t TriggerKind(uint32_t index) = 0;    // vf62 0x3734490 (+0x1f0): the mode definition's +0xc
  // vf92 (+0x2e0; WeaponWebShooter 0x1886a60, WeaponGame 0x1859a30)(w, out, input, f, mode): the four input bytes of the trigger
  virtual void ReadInputs(uint8_t out[4], uint64_t input, float f, const uint8_t* mode) = 0;
  virtual bool CanFire(const uint8_t* mode) = 0;       // vf87 (+0x2b8; WeaponGame 0x1857a80)
  virtual void Refused(const uint8_t* mode) = 0;       // vf85 (+0x2a8; WeaponGame 0x1859ed0): a wanted shot that may not fire
  virtual bool ChargeTest(float amount, uint32_t index) = 0;  // vf50 (+0x190; WeaponGame 0x1857c40) with 1.0
  virtual void ChargeRefused(uint32_t index) = 0;      // vf89 (+0x2c8; WeaponGame 0x1859800)
  virtual void Cancel(uint32_t index) = 0;             // vf26 0x3733600 (+0xd0)
  virtual bool Vf76(bool pressed) = 0;                 // +0x260 (WeaponBase 0x4e50a0)
  virtual bool Vf77() = 0;                             // +0x268
  virtual bool Vf79(uint8_t b1) = 0;                   // +0x278
  virtual bool Vf80(uint8_t b0, uint8_t b1, uint8_t b2) = 0;  // +0x280
  virtual bool Vf81(uint8_t b1, uint8_t b2) = 0;       // +0x288
  virtual bool FireDisabled() = 0;                     // the byte global 0x99e7bf4 (the web shooter's own path only)
  virtual void SetSlotState(uint32_t index, uint8_t state) = 0;  // 0x3738420(w, index, state): the slot's state and its time stamp (+0x1b0 of the slot)
};

// WeaponBase vf22 0x3732fd0(w, input, f, index, out): out[0] the index, out[1] the fire result when it returns true (the mode's own +0x10, or 9 / 1 / 2 / 8 / 0xa / 0
// by the trigger kind and the input bytes).
bool WeaponTryFire(uint8_t* w, uint64_t input, float f, uint32_t index, uint32_t out[2], TryFireEnv& env);
// WeaponWebShooter vf22 0x1886870: kind 0xc by the slot's state (1: fires result 9 on input byte 1; 2: 9 with input byte 1, else 1 and the slot to state 3; 3: nothing).
bool WebShooterTryFire(uint8_t* w, uint64_t input, float f, uint32_t index, uint32_t out[2], TryFireEnv& env);

// Two of the answers the try-fire decision asks, as WeaponGame has them (WeaponWebShooter does not override either).
struct WeaponGameEnv {
  virtual ~WeaponGameEnv() = default;
  virtual const uint8_t* UserComponent() = 0;          // 0x29bd7b0(w + 0x688): the component of the handle at +0x688, or null; +0x68 its u32 state
  virtual bool BaseCanFire(const uint8_t* mode) = 0;   // WeaponBase vf87 0x3734bc0
  virtual float ChargeNeeded(float amount, uint32_t index) = 0;  // 0x185a720(w, amount, index)
  virtual bool HasAmmo() = 0;                          // 0x3737820(w, 0) is not null
  virtual bool ChargeTestOff() = 0;                    // the u32 global 0xc27a004 is 1
  virtual float ChargeOf(uint32_t index) = 0;          // vf49 (+0x188)
};
// vf87 0x1857a80 (can fire): a mode whose flags (+0x14) have 0x08 or 0x20 is refused while the component's state is 0, one with 0x40 while it is not 0; else the base's.
bool WeaponGameCanFire(const uint8_t* mode, WeaponGameEnv& env);
// vf50 0x1857c40 (the charge test): true without an ammo object, with bit 0 of w +0x6cc or with the global set; else the mode's charge is at least max(needed, 0).
bool WeaponGameChargeTest(const uint8_t* w, float amount, uint32_t index, WeaponGameEnv& env);

}  // namespace msm2::weapon
