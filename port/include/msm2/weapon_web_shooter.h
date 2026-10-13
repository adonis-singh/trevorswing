// WeaponWebShooter (vtable 0x53b5d98): the overrides ported so far. Recon: docs/re/web-shooter.md.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::weapon {

#pragma pack(push, 1)
struct WebShooterTap {
  uint8_t pad0[0x6d0];
  double tapTime;     // +0x6d0 the game time (global 0xc10e6e0) of the last fire (vf43 0x1886dd0 writes it)
  uint32_t tapHold;   // +0x6d8 the shots a burst still has to fire (the fire sets it from +0x6dc / +0x6e0 less one; 0 with the takes' burst of one)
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

// vf92 0x1886a60 (vtable +0x2e0): the fire-input word of the user for the weapon's trigger. While a burst has shots left (+0x6d8), the manager may fire and
// 0.25 s have not passed since the last fire (+0x6d0), the word is 0x1000001 (pressed and tapped) for a trigger whose Button (the definition's +8) is 0, 1 or 9,
// else 0; without a running burst WeaponGame's own read answers. input8: the definition's +8.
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

// WeaponGame's read of the trigger's four input bytes, vf92 0x1859a30(w, out, input, f, mode) (WeaponWebShooter's own vf92 hands to it when no tap is held). w: the
// weapon (+0x10 its owner word, +0x5c8 the weapon manager's handle, +0x67c u32 the mode's button, written here); input: the user's button table, 0x18-byte entries
// with the action's hash at +0x14, indexed by the mode's +8; f: the press and tap window (0.2 in dev/webshot-5, every call).
struct WeaponInputEnv {
  virtual ~WeaponInputEnv() = default;
  virtual const uint8_t* User() = 0;                                                // 0x3737cb0(w): the weapon's user actor, null without
  // The user's component of a class (0x29bd860(user + 0x80) when the u16 at user +0x88 is not 0, else 0x29bea20(user + 0x58)), null without: the button cache
  // 0xb21fc70, 0xb224210 (+0x934 bit 4 read) and HeroWeaponStateFiring 0xb2639b0.
  virtual const uint8_t* FindComponent(const uint8_t* user, uint32_t classRva) = 0;
  virtual const uint8_t* ManagerComponent(const uint8_t* handle) = 0;               // 0x29bd7b0(w + 0x5c8); +0xd8 the manager
  virtual uint32_t ManagerSlot(const uint8_t* manager, uint64_t owner) = 0;         // 0x1896da0(manager, [w + 0x10])
  virtual bool ManagerFiresA(const uint8_t* manager, uint32_t slot) = 0;            // 0x115df10
  virtual bool ManagerFiresB(const uint8_t* manager, uint32_t slot) = 0;            // 0x115de80: both true: input byte 0 is set without the button
  virtual bool Pressed(const uint8_t* cache, uint32_t button, float window, bool sinceDown) = 0;  // HeroButtonCache_Pressed 0x1056720(cache, button, window, 0, sinceDown)
  virtual bool Held(const uint8_t* cache, uint32_t button, float minHold, float maxAge) = 0;      // 0x1056430(cache, button, minHold, maxAge, 0, 0)
  virtual bool Tapped(const uint8_t* cache, uint32_t button, float window, float maxHold) = 0;    // 0x10569d0(cache, button, window, maxHold, 0, 0)
  virtual float TapMaxHold() = 0;                                                   // the f32 global 0xc27a008 (the "Weapon" debug block 0xc27a000; 0 in the image)
  virtual void BaseReadInputs(uint8_t out[4], const uint8_t* input, float f, const uint8_t* mode) = 0;  // WeaponBase vf92 0x3734fa0
};
// The bytes: [0] the button pressed within f (since it went down when the user has the component 0xb224210 with bit 4 of +0x934, or a Firing component), or the
// manager's two answers; [1] held for 0.2 s; [2] tapped within f after a hold of any length; [3] tapped within f after a hold of at most TapMaxHold. Without a user,
// its button cache, an input table or a button for the mode: the base's read.
void WeaponGameReadInputs(uint8_t* w, uint8_t out[4], const uint8_t* input, float f, const uint8_t* mode, WeaponInputEnv& env);

}  // namespace msm2::weapon
