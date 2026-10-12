// The fly back the Web Whip's thrown weapon gives the ped it hits (docs/re/web-yank.md "Round ten"): 0x129a0f0 (HeroStateWebYankAndThrow, called by the Local's exit and by the
// throw step at the release) puts a FlybackReactionMod (ClassInfo 0xb2624b0) on the weapon actor (the state's +0x308), whose two floats are the hero config's per-spin
// YankThrowSpinData entries (HeroMeleeConfig +0xd08; PerSpinData, 0x18 bytes each: +0xc ThrowDamageMultiplier, +0x10 KineticMultiplier) interpolated between the entry of
// the spins done before and the one now (spin count +0x38c, progress +0x390), and the web whip perk's value (0x15a0cb0, WebWhipPitchWebStatusPerk 0xb6b9cf0) when the data
// flag +0x39d bit 1 is set. From the disassembly; every engine call is one virtual of FlybackModEnv.
#pragma once
#include <cstdint>

#include "msm2/state_web_yank_and_throw.h"

namespace msm2::state {

struct FlybackModEnv {
  virtual ~FlybackModEnv() = default;
  virtual const uint8_t* Entity(uint32_t id) = 0;                                  // 0x28a8970(&id)
  virtual const uint8_t* FindComp(const uint8_t* actor, uint32_t cls) = 0;         // 0x29bd860 / 0x29bea20 by the actor's +0x88 selector
  virtual const uint8_t* HeroConfig(const AndThrowProc& p) = 0;                    // 0x10b7370([[p+0xf0]+0x178])
  virtual const uint8_t* SpinEntry(const uint8_t* cfg, uint32_t index) = 0;        // 0x1f487a0(cfg + 0xd08, index): 24-byte entries
  virtual void Destroy(const uint8_t* comp) = 0;                                   // 0x29ba570(comp, 0)
  virtual uint8_t* AddComponent(const uint8_t* actor, uint32_t cls) = 0;           // 0x28a42c0(actor, cls, 0)
  virtual float PerkValue(const uint8_t* perk) = 0;                                // 0x15a0cb0(perk)
};

// 0x129a0f0(p): nothing without the weapon entity, or when it holds a YankForcedTarget (0xb23fe80) whose +0x4d byte is 0, or with no spin entries (config +0xd38).
void FlybackModFromSpin(const AndThrowProc& p, FlybackModEnv& env);

}  // namespace msm2::state
