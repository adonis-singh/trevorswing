// Slingshot (HeroStateSlingshotPlantLocal): charge 0x13129f0, CheckTransitions 0x1311540, launch 0x1311f20.
// Layouts of MSM2 v1.131.0.0. docs/re/abilities/slingshot.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/zip.h"

namespace msm2::abilities {

// HeroMomentumMoveData (reflection, 0x30).
struct MomentumMoveData {
  uint8_t hdr[0x20];
  float Boost, BoostCap, RetriggerDelay, DecayDelay;  // +0x20
};
static_assert(offsetof(MomentumMoveData, DecayDelay) == 0x2c && sizeof(MomentumMoveData) == 0x30);

// HeroSlingshotSetup (reflection, 0xc8).
struct SlingshotSetup {
  uint8_t hdr[8];
  float ChargeTimeZero, ChargeTimeFull;  // +0x08
  zip::SlingshotData ChargeZero;         // +0x10
  zip::SlingshotData ChargeFull;         // +0x38
  zip::SlingshotData ChargeFullBoosted;  // +0x60
  MomentumMoveData MomentumReward;       // +0x88
  uint8_t aeroHdr[8];                    // +0xb8 AeroReward (HeroSlingshotAeroData, 0x10)
  float AeroMeterMax, AeroMeterDelay;    // +0xc0
};
static_assert(offsetof(SlingshotSetup, ChargeZero) == 0x10 && offsetof(SlingshotSetup, ChargeFull) == 0x38 &&
              offsetof(SlingshotSetup, ChargeFullBoosted) == 0x60 && offsetof(SlingshotSetup, MomentumReward) == 0x88 &&
              offsetof(SlingshotSetup, AeroMeterMax) == 0xc0 && sizeof(SlingshotSetup) == 0xc8);

// HeroSlingshotConfig (reflection, 0x200), getter 0x107dc30.
struct SlingshotConfig {
  uint8_t hdr[0x30];
  SlingshotSetup Standard;  // +0x30
  SlingshotSetup Super;     // +0xf8
  uint8_t camera[0x40];     // +0x1c0 SlingshotCameraData
};
static_assert(offsetof(SlingshotConfig, Standard) == 0x30 && offsetof(SlingshotConfig, Super) == 0xf8 &&
              sizeof(SlingshotConfig) == 0x200);

// Perk modifier data (0x1590e40 of a perk component): op +0x20 (0 set, 1 add, 2 multiply), value +0x24.
struct PerkModifier {
  uint8_t hdr[0x20];
  uint32_t op;
  float value;
};
static_assert(offsetof(PerkModifier, value) == 0x24);
// 0x1585840: base modified by the perk (other ops leave it unchanged).
float PerkModify(float base, const PerkModifier& m);

// HeroStateSlingshotPlantLocal (0x190).
struct SlingshotLocal {
  uint8_t base[0x158];     // +0x10 actor, +0x110 TM, +0x128 pointer cache
  Vec3 aimDir;             // +0x158 unit launch direction (aim steering 0x1312420)
  float charge;            // +0x164 Ramp(chargeTime, ChargeTimeZero, ChargeTimeFull)
  float chargeTime;        // +0x168
  float aimReleased;       // +0x16c time since kAimMode was last down
  uint8_t charging;        // +0x170 kWebZip or kAimMode down every frame since entry
  uint8_t aimLetGo;        // +0x171 latched once aimReleased > 0.07
  uint8_t beam172, beam173;  // +0x172, +0x173 beam-idle exit allowed
  uint8_t pad174[2];
  uint8_t super;           // +0x176 SlingshotSetupSuper
  uint8_t launched;        // +0x177
  uint8_t pad178[8];
  uint8_t beamTarget[8];   // +0x180 (0x34d2d20 resolves it)
  float beamParam;         // +0x188
  uint8_t pad18c[4];
};
static_assert(offsetof(SlingshotLocal, aimDir) == 0x158 && offsetof(SlingshotLocal, charging) == 0x170 &&
              offsetof(SlingshotLocal, super) == 0x176 && offsetof(SlingshotLocal, beamTarget) == 0x180 &&
              offsetof(SlingshotLocal, beamParam) == 0x188 && sizeof(SlingshotLocal) == 0x190);

constexpr uint32_t kActionWebZip = 0x8eed688b;
constexpr uint32_t kActionAimMode = 0x514d1888;

struct SlingshotChargeEnv {
  virtual bool ActionDown(uint32_t action) = 0;         // 0x1056910([TM+0x60], action, 0)
  virtual const PerkModifier* FastChargePerk() = 0;     // SlingshotLaunchFastChargePerk 0xb6b6620, or null
};
// 0x13129f0.
void SlingshotCharge(SlingshotLocal& d, const SlingshotConfig& cfg, float dt, SlingshotChargeEnv& env);

struct SlingshotLaunchEnv {
  virtual bool ChargeBoostPerk() = 0;  // TraversalChargeBoostPerk 0xb6b8510 (inside 0x1396590)
  virtual void TrackerReset() = 0;     // 0xf329f0(tracker, 0, 0, 0)
  virtual void TrackerLaunch(const Vec3& vel) = 0;  // 0xf37ca0(tracker, &vel, &vel)
  virtual void Lockout(float t) = 0;   // 0x1162150([cache+0x260], t, 0)
  virtual bool RequestSwingJump(const Vec3& vel, const state::SwingJumpData& d) = 0;  // HTM +0x3c0(vel, d, 0x12, 8)
  virtual void LaunchSound() = 0;      // 0x2a3eea0(0xbb51c20, 0xb2d0c359, ...)
  virtual void TrackerF33110(float t) = 0;
  virtual void MomentumReward(float boost, float cap, float decay, float retrigger) = 0;  // 0xf37bf0
  virtual void AeroReward(float a, float max, float delay) = 0;                           // 0xf2d830
};
// 0x1311f20. The original also stores hero position + up + 50 * aimDir in the solver's parameter block; the
// solver 0x1396590 only reads the direction, so it is not computed here.
bool SlingshotLaunch(SlingshotLocal& d, const SlingshotConfig& cfg, SlingshotLaunchEnv& env);

struct SlingshotCheckEnv : SlingshotLaunchEnv {
  virtual bool Ready() = 0;            // 0x1310850(processor): +0x140 != +0x144
  virtual bool TransitionBeamIdle(float param) = 0;  // HTM +0x6d8(0x34d2d20(&+0x180), param, 0x5908cfae, 0x210, 0)
  virtual bool TransitionIdle() = 0;   // HTM +0x68(1, 0, 0, 1, 0x1e6e13d8, 0, 1.0f, 0, 0, 0, 1, 0, 0)
};
// 0x1311540.
bool SlingshotCheckTransitions(SlingshotLocal& d, const SlingshotConfig& cfg, SlingshotCheckEnv& env);

}  // namespace msm2::abilities
