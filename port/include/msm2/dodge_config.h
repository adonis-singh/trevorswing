// HeroDodgeJump/Base/Air DDL defaults (1f1ec80/1f1ee30/1f1e1d0) and manager entry selector10862e0.
#pragma once
#include <array>
#include <string_view>

#include "msm2/assets.h"
#include "msm2/dodge_manager.h"
#include "msm2/dodge_to_wall.h"
#include "msm2/state_dodge.h"
#include "msm2/state_roll.h"
#include "msm2/state_transition_jump.h"

namespace msm2::state {
// String allocation is a boundary; motion code consumes the length/hash at+8/+12.
struct DodgeConfigEnv {
  virtual ~DodgeConfigEnv() = default;
  virtual void* DefaultAllocator() = 0;  // 30a47d0
  virtual void ClearName(uint8_t* record, void* allocator) = 0;  // 30c9170
  virtual void SetName(uint8_t* record, std::string_view name, uint32_t hash, void* allocator) = 0;  // 30c9440
};
bool DodgeBaseDefaults(DodgeEntry& entry, DodgeConfigEnv& env);
bool DodgeJumpDefaults(DodgeJumpEntry& entry, DodgeConfigEnv& env);
bool DodgeAirDefaults(DodgeAirEntry& entry, DodgeConfigEnv& env);
// HeroDodgeGround vf10 0x1f1eb00; its DodgeTimeScale object (0x1f223b0, +0x68) is not modelled.
bool DodgeGroundDefaults(DodgeGroundEntry& entry, DodgeConfigEnv& env);
// HeroDodgeConfig vf10 0x1f1e2f0's +0x58, +0x5c, +0x60.
DodgeCounterAway DodgeCounterAwayDefaults();
uint32_t DodgeEntryOffset(int32_t type);  // offset within native HeroDodgeConfig; unknown types use578

// HeroDodgeManager1087060: the SwingJumpData argument is unused. ClassInfo state/global and tracker queries
// remain external; callbacks retain native order, including two separate mode reads when the first is nonzero.
enum class DodgeTypeState { JumpBase, DodgeToWall };  // ClassInfo b245fb0/b244c70
struct DodgeTypeEnv {
  virtual ~DodgeTypeEnv() = default;
  virtual bool StateIsA(DodgeTypeState type) = 0;  // ClassInfo_IsA29ba530
  virtual bool TrackerTarget() = 0;  // f310a0
  virtual int32_t TrackerMode() = 0;  // f30360
};
struct DodgeTypeInput {
  float contactTime, heightAbove;  // native mover+6dc/+6e0
  float stickMagnitude;
  uint8_t kind;
  bool hasStateClass, hasTracker, targeted;  // targeted: TransitionJump flag bit10
};
int32_t DodgeType(const DodgeTypeInput& in, DodgeTypeEnv& env);

struct DodgeConfig {
  DodgeManagerConfig manager;
  // Native578..c78: default, perch, wall, over, target, neutral target, air target, neutral air target.
  std::array<DodgeJumpEntry, 8> jump;
  // Natived80/e58/f30: from air, counter strafe, counter away.
  std::array<DodgeAirEntry, 3> air;
  // +0x1140 DodgeOnWallData.MaxTimeOnWall: HeroStateDodgeToWall's hold before it falls off (0x12d0ed0).
  float maxTimeOnWall;
  // +0x10c8 TraversalDodgeData BoostMagnitudeStart / Peak / Min / Accel / Decel (HeroTraversalDodgeData defaults
  // vf10 0x1f1f7b0: 5, 26, 2.25, 130, 55): TransitionTraversalDodge's request speeds.
  DodgeTuning traversal;
  // +0x10f8 AirDodgeToWallData and +0x1118 JumpDodgeToWallData (the dodges' probe arming, state_dodge_batch.h).
  DodgeToWallRange airToWall, jumpToWall;
  // +0x10f0 DodgeToWallData MaxRange (HeroDodgeToWallData defaults vf10 0x1f1efc0: 4): the dodge button's wall probes.
  float buttonWallRange;
  // +0x128 JumpOffYankData PeakRelativeInputStart / End / TransitionTime (defaults vf10 0x1f1f0c0: -1, 0.1, 0):
  // 0x1086c10's +0x128, the JumpDodge driver's +0x3c8.
  Vec3 jumpOffYank;
  // +0x64 DodgeIntoWallGraspMaxAngle (HeroDodgeConfig defaults 0x1f1e2f0: 60; HTM vf207 0x112cac0 takes EngineCos of the
  // stored value, radians).
  float wallGraspMaxAngle;
  // Native 0x138..0x4f0 (0x1086f00): DodgeGround, DodgeCounterStrafe, DodgeCounterAway, DodgeGroundHeroVenom,
  // DodgeCounterStrafeHeroVenom, DodgeCounterAwayHeroVenom, DodgeGroundRageMode, DodgeGroundHeroMJ.
  std::array<DodgeGroundEntry, 8> ground;
  // +0x58 CounterDodgeAwayMaxDist, +0x5c CounterDodgeAwayTestDist, +0x60 CounterDodgeAwayMaxAngle (RollType).
  DodgeCounterAway counterAway;
  const DodgeEntry& entry(int32_t type) const;
  // 0x1086f00's entry of a roll type (DodgeGroundOffset); throws for the types without one.
  const DodgeGroundEntry& groundEntry(int32_t type) const;
  static uint32_t entryClass(int32_t type);
};
// Start/Continue manager numerics and the Jump/Air entries; other HeroDodgeConfig systems remain separate.
DodgeConfig LoadDodgeConfig(const assets::Archives& archives);
}  // namespace msm2::state
