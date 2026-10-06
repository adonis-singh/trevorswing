#include "msm2/dodge_config.h"
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace msm2::state {
DodgeCounterAway DodgeCounterAwayDefaults() { return {3.0f, 1.0f, 60.0f}; }
DodgeManagerConfig DodgeManagerConfigDefaults() {
  return {{2.0f, 0.8f, {0.0f, 0.2f, 0.4f, 0.6f, 0.4f}}, 0.1f};
}
int32_t DodgeType(const DodgeTypeInput& in, DodgeTypeEnv& env) {
  // vcomiss0,contactTime/setb: unordered contact counts as grounded; stick's je counts unordered as zero.
  const bool grounded = !(0.0f >= in.contactTime);
  if (in.kind) return 0x22;
  if (in.hasStateClass && env.StateIsA(DodgeTypeState::JumpBase)) return 0x24;
  if (in.hasTracker && env.TrackerTarget() && env.TrackerMode() != 0 && env.TrackerMode() != 1) return 0x2b;
  if (in.targeted) {
    const bool neutral = in.stickMagnitude == 0.0f || std::isnan(in.stickMagnitude);
    return grounded ? (neutral ? 0x2e : 0x2d) : (neutral ? 0x30 : 0x2f);
  }
  if (grounded) return 0x20;
  if (in.hasStateClass && env.StateIsA(DodgeTypeState::DodgeToWall) && in.heightAbove < 1.5f) return 0x20;
  return 0x24;
}

namespace {
void* allocator(void* stored, DodgeConfigEnv& env) { return stored ? stored : env.DefaultAllocator(); }
// HeroJumpMotionData reset1939290, initialize1939810 and numeric defaults19392e0.
void jumpDefaults(DodgeEntry& e, DodgeConfigEnv& env) {
  env.ClearName(e.dragProfileName, allocator(e.jumpConfigAllocator, env));
  env.ClearName(e.dragProfileName, allocator(e.jumpConfigAllocator, env));
  e.jumpConfigAllocator = allocator(e.allocator, env);  // DDL vf9 1f1d390
  if (!e.jumpConfigAllocator) e.jumpConfigAllocator = env.DefaultAllocator();
  e.jumpHeight = 0.75f;
  e.timeToPeak = 0.5f;
  e.timeToFall = -1.0f;
  std::memset(e.dragProfileName, 0, sizeof e.dragProfileName);
  e.buttonThrustAccel = e.buttonThrustAccelGrav = e.buttonThrustTimeMax = 0;
  e.velocityAccelAccelMin = 5;
  e.velocityAccelAccelMax = 30;
  e.velocityAccelTimeMin = 0;
  e.velocityAccelTimeMax = 0.1f;
  e.brakingAcceleration = 8;
  e.facingToInputTimeMin = 0;
  e.facingToInputTimeMax = 0.05f;
  uint64_t present, defaults;
  std::memcpy(&present, e.jumpConfigHeader, 8);
  std::memcpy(&defaults, e.jumpConfigHeader + 0x10, 8);
  present &= ~uint64_t(0x1fff);
  defaults |= 0x1fff;
  std::memcpy(e.jumpConfigHeader, &present, 8);
  std::memcpy(e.jumpConfigHeader + 0x10, &defaults, 8);
  env.ClearName(e.dragProfileName, allocator(e.jumpConfigAllocator, env));
  std::memset(e.dragProfileName, 0, sizeof e.dragProfileName);
  e.noInputTime = 0;
  std::memset(e.jumpConfigHeader, 0, sizeof e.jumpConfigHeader);
}
}  // namespace

bool DodgeBaseDefaults(DodgeEntry& e, DodgeConfigEnv& env) {
  if (!e.allocator) e.allocator = env.DefaultAllocator();
  e.isEnabled = 1;
  e.animStartTime = e.invulnerableTime = e.knockbackImmuneTime = 0;
  e.noInputGoesBackward = 1;
  e.waitForDodgeRecovery = 0;
  jumpDefaults(e, env);
  e.maxFallGravity = e.forceEarlyTransitionStateTime = -1;
  e.faceDodgeDirection = 0;
  e.alignMotionJointWithTravelDirection = 1;
  return true;
}

bool DodgeJumpDefaults(DodgeJumpEntry& e, DodgeConfigEnv& env) {
  std::memset(e.jumpAnimName, 0, sizeof e.jumpAnimName);
  std::memset(e.landAnimName, 0, sizeof e.landAnimName);
  DodgeBaseDefaults(e, env);
  e.translationTime = -1;
  e.baseTranslationDistance = 0;
  e.neutralStickSpeedPct = 0.85f;
  e.forwardStickSpeedPct = 1.25f;
  e.backwardStickSpeedPct = 0.35f;
  e.minForwardStickSpeed = 3;
  e.timeForMaxStickInput = 0;
  e.maxStickInputAtMinTime = 1;
  e.minAnimRate = e.maxAnimRate = -1;
  e.allowSpeedModificationUsingStick = e.restoreFacingOnLand = 1;
  e.requireJumpAnimToFinish = e.useNorthSouthAnimFilterOnly = 0;
  env.SetName(e.jumpAnimName, "Dodge_Jump", 0xbd65b0dd, allocator(e.allocator, env));
  env.SetName(e.landAnimName, "Dodge_Jump_Land", 0xe055d1ac, allocator(e.allocator, env));
  return true;
}

bool DodgeAirDefaults(DodgeAirEntry& e, DodgeConfigEnv& env) {
  std::memset(e.animName, 0, sizeof e.animName);
  DodgeBaseDefaults(e, env);
  env.SetName(e.animName, "Dodge_Air", 0xbf687ec9, allocator(e.allocator, env));
  e.introDuration = 0.1f;
  e.initialSpeed = 12;
  e.dragStartTime = 0.2f;
  e.startingDrag = -3;
  e.endingDrag = -8;
  return true;
}

bool DodgeGroundDefaults(DodgeGroundEntry& e, DodgeConfigEnv& env) {
  if (!e.allocator) e.allocator = env.DefaultAllocator();
  e.isEnabled = 1;
  e.animStartTime = e.invulnerableTime = e.knockbackImmuneTime = 0;
  e.translationDistance = 0;
  e.travelTime = 0.9f;
  e.stopDodgeTime = e.offensiveBreakoutTime = e.defensiveBreakoutTime = e.parryBreakoutTime = 0;
  std::memset(e.animName, 0, sizeof e.animName);
  std::memset(e.recoveryAnimName, 0, sizeof e.recoveryAnimName);
  e.defaultBreakoutTime = 0;
  e.forceRotateToTargetEndTime = -1;
  e.noInputGoesBackward = 1;
  e.waitForDodgeRecovery = 0;
  env.SetName(e.animName, "Dodge", 0x883c064f, allocator(e.allocator, env));
  env.SetName(e.recoveryAnimName, "", 0, allocator(e.allocator, env));
  e.overrideTimeScaleValues = 0;
  e.canCrouchDodge = 0;
  return true;
}

uint32_t DodgeEntryOffset(int32_t type) {
  switch (type) {
    case 0x21: return 0x778;
    case 0x22: return 0x678;
    case 0x24: return 0xd80;
    case 0x25: return 0xf30;
    case 0x26: return 0xe58;
    case 0x27: return 0x878;
    case 0x2d: return 0x978;
    case 0x2e: return 0xa78;
    case 0x2f: return 0xb78;
    case 0x30: return 0xc78;
    default: return 0x578;
  }
}
const DodgeEntry& DodgeConfig::entry(int32_t type) const {
  const uint32_t off = DodgeEntryOffset(type);
  return off < 0xd80 ? static_cast<const DodgeEntry&>(jump[(off - 0x578) / 0x100])
                    : static_cast<const DodgeEntry&>(air[(off - 0xd80) / 0xd8]);
}
const DodgeGroundEntry& DodgeConfig::groundEntry(int32_t type) const {
  const uint32_t off = DodgeGroundOffset(type);
  if (!off) throw std::runtime_error("DodgeConfig: no HeroDodgeGround entry for the roll type");
  return ground[(off - 0x138) / sizeof(DodgeGroundEntry)];
}
uint32_t DodgeConfig::entryClass(int32_t type) {
  return DodgeEntryOffset(type) < 0xd80 ? 0xc5043bf2 : 0xd92af381;
}
}  // namespace msm2::state
