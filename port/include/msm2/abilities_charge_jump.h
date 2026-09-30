// Charged jump: HeroTraversalTracker charge update 0xf34cb0 and IsChargeReady 0xf30f00. Layouts of MSM2
// v1.131.0.0. docs/re/abilities/charge-jump.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/abilities_slingshot.h"

namespace msm2::abilities {

// HeroChargeJumpSetup head (HeroTraversalConfig +0x1ce8 ChargeJumpStandard, +0x1d88 ChargeJumpIndoors).
struct ChargeJumpSetupHead {
  uint8_t hdr[8];
  float ChargeTime;  // +0x08
  float MinCharge;   // +0x0c
};
static_assert(offsetof(ChargeJumpSetupHead, MinCharge) == 0xc);

// HeroTransitionManager input bits read by the charge (TM +0x7c0 .. +0x803).
struct ChargeJumpTmBits {
  uint32_t f7c0;  // bit 5: charging blocked
  uint32_t f7c4;  // bit 14 clear: charge input enabled (0x1138660)
  uint8_t pad7c8[0x7ff - 0x7c8];
  uint8_t f7ff;   // bit 2: indoors (0x11389b0)
  uint8_t pad800[2];
  uint8_t f802;   // bit 6: charge input held (0x1138aa0)
  uint8_t f803;   // bit 1: second charge input held (0x11389c0)
};
static_assert(offsetof(ChargeJumpTmBits, f7ff) == 0x3f && offsetof(ChargeJumpTmBits, f803) == 0x43);

// HeroTraversalTracker +0x2fc.
struct ChargeJumpTimers {
  float charge;    // +0x2fc 0..1
  float sinceA;    // +0x300 time without the first charge input (0 while held)
  float sinceB;    // +0x304 time without the second charge input
};

enum class ChargeJumpState { Idle, Run, Roll, BeamBase, SprintMount, VaultDismount };

constexpr uint32_t kEventChargeStart = 0x23a215dc;  // HeroJumpChargeStart
constexpr uint32_t kEventChargeEnd = 0x1ba4fc2e;    // HeroJumpChargeEnd
constexpr uint32_t kEventChargeFull = 0x52d6ed37;   // HeroJumpChargeFull

struct ChargeJumpEnv {
  virtual bool HasA0() = 0;                       // [cache+0xa0] != null
  virtual void AltBinding(bool* down) = 0;        // 0x1138590: optional rebound charge button (0x1056910 pressed)
  virtual bool HasState() = 0;                    // 0x11377b0 (current hero state) != null
  virtual bool StateIs(ChargeJumpState s) = 0;    // IsA 0x29ba530 on its ClassInfo
  virtual const PerkModifier* FastChargePerk() = 0;  // ChargeJumpFastChargePerk 0xb6b03e0 (0x15715d0), or null
  virtual void Event(uint32_t hash) = 0;          // 0x2a3eea0(0xbb51c20, hash, ...)
  virtual bool GroundProbe() = 0;                 // 0xf5f4a0([cache+0x288], .., 1, 10.5f)
  virtual void HudShow(bool first) = 0;           // 0xfbbbe0([cache+0x1f0], 2); first: [cache+0x60] vf +0x50(0x2c, 2, 0)
  virtual void HudHide() = 0;                     // 0xfbbda0([cache+0x1f0]); [cache+0x60] vf +0x58(0x2c, 2)
};

// 0xf34cb0. ready: tracker +0x76e (bit 0 = charged and a jump is possible), hud: tracker +0x76d (bit 7 shown),
// input: [cache+0x288] +0x254e (charge input enabled).
void ChargeJumpUpdate(ChargeJumpTimers& t, uint8_t& ready, uint8_t& hud, uint8_t& input, const ChargeJumpTmBits& tm,
                      const ChargeJumpSetupHead& standard, const ChargeJumpSetupHead& indoors, float dt,
                      ChargeJumpEnv& env);

// 0xf30f00: charge > MinCharge - 0.0001 (the indoors setup when TM +0x7ff bit 2).
bool ChargeJumpReady(float charge, const ChargeJumpTmBits& tm, const ChargeJumpSetupHead& standard,
                     const ChargeJumpSetupHead& indoors);

// ---- launch: 0x1135770, called by TransitionGroundJump 0x110f620 ------------------------------------

struct ChargeJumpVertData {
  uint8_t hdr[8];
  float JumpHeight, TimeToPeak, TimeToFall;
  uint8_t pad14[4];
};
struct ChargeJumpHorzData {
  uint8_t hdr[8];
  float JumpHeight, TimeToPeak, TimeToFall, HorzSpeed;
};
static_assert(sizeof(ChargeJumpVertData) == 0x18 && sizeof(ChargeJumpHorzData) == 0x18);

// HeroChargeJumpSetup (0xa0).
struct ChargeJumpSetup {
  ChargeJumpSetupHead head;
  ChargeJumpVertData VertZero, VertFull, VertFullBoosted;  // +0x10, +0x28, +0x40
  ChargeJumpHorzData HorzZero, HorzFull, HorzFullBoosted;  // +0x58, +0x70, +0x88
};
static_assert(sizeof(ChargeJumpSetup) == 0xa0 && offsetof(ChargeJumpSetup, VertZero) == 0x10 &&
              offsetof(ChargeJumpSetup, HorzZero) == 0x58 && offsetof(ChargeJumpSetup, HorzFullBoosted) == 0x88);

constexpr uint32_t kAnimChargeJumpStanding = 0x2fa5421b;  // horizontal blend < 0.1
constexpr uint32_t kAnimChargeJump = 0x240d9376;

struct ChargeJumpLaunchEnv {
  virtual bool DebugFullCharge() = 0;  // 0x381260(0xac3d400, 0xb) bound and 0x1056910([TM+0x60], it, 1)
  virtual bool BoostPerk() = 0;        // component 0xb6b8510 on the actor: the FullBoosted blocks
};

// 0x1135770(tm, data, force). charge: tracker +0x2fc; blend: TM +0x7d4; force: 1.0f when TransitionGroundJump
// has flag 0x4000, else -1.0f. Writes data anim, f10 (horizontal speed), f14 (launch speed), gravity and
// jumpGravity; false (data untouched) when the charge is below MinCharge.
bool ChargeJumpLaunch(state::SwingJumpData& d, float charge, float blend, float force, const ChargeJumpTmBits& tm,
                      const ChargeJumpSetup& standard, const ChargeJumpSetup& indoors, ChargeJumpLaunchEnv& env);

}  // namespace msm2::abilities
