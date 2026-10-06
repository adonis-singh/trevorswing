#include "msm2/dodge_config.h"
#include <cstring>
#include <stdexcept>

namespace msm2::state {
namespace {
struct Names final : DodgeConfigEnv {
  void* DefaultAllocator() override {
    static uint8_t token;
    return &token;
  }
  void ClearName(uint8_t* record, void*) override { std::memset(record, 0, 16); }
  void SetName(uint8_t* record, std::string_view name, uint32_t hash, void*) override {
    // Traversal consumes length/hash only; no game heap/string pointer is retained.
    std::memset(record, 0, 16);
    const uint32_t length = uint32_t(name.size());
    std::memcpy(record + 8, &length, 4);
    std::memcpy(record + 12, &hash, 4);
  }
} names;
using Node = assets::ConfigNode;
void object(const Node& node) {
  if (node.kind != Node::Kind::Object) throw std::runtime_error("HeroDodgeConfig: expected object");
}
template <class T> void number(T& field, const Node& node, const char* name) {
  if (const auto* value = node.find(name)) {
    if (value->kind != Node::Kind::Number) throw std::runtime_error("HeroDodgeConfig: expected numeric field");
    field = T(value->number);
  }
}
void name(uint8_t* record, const Node& node, const char* field) {
  if (const auto* value = node.find(field)) {
    if (value->kind != Node::Kind::String) throw std::runtime_error("HeroDodgeConfig: expected string field");
    names.SetName(record, value->text, assets::NameHash(value->text), nullptr);
  }
}
// Reflection HeroDodgeJumpBase and nested HeroJumpMotionData; stale serialized fields are ignored by DDL.
void base(DodgeEntry& e, const Node& node) {
  object(node);
  number(e.isEnabled, node, "IsEnabled");
  number(e.animStartTime, node, "AnimStartTime");
  number(e.invulnerableTime, node, "InvulnerabeTime");
  number(e.knockbackImmuneTime, node, "KnockbackImmuneTime");
  number(e.noInputGoesBackward, node, "NoInputGoesBackward");
  number(e.waitForDodgeRecovery, node, "WaitForDodgeRecovery");
  number(e.maxFallGravity, node, "MaxFallGravity");
  number(e.forceEarlyTransitionStateTime, node, "ForceEarlyTransitionStateTime");
  number(e.faceDodgeDirection, node, "FaceDodgeDirection");
  number(e.alignMotionJointWithTravelDirection, node, "AlignMotionJointWithTravelDirection");
  if (const auto* jump = node.find("JumpConfig")) {
    object(*jump);
    number(e.jumpHeight, *jump, "JumpHeight");
    number(e.timeToPeak, *jump, "TimeToPeak");
    number(e.timeToFall, *jump, "TimeToFall");
    number(e.buttonThrustAccel, *jump, "ButtonThrustAccel");
    number(e.buttonThrustAccelGrav, *jump, "ButtonThrustAccelGrav");
    number(e.buttonThrustTimeMax, *jump, "ButtonThrustTimeMax");
    number(e.velocityAccelAccelMin, *jump, "VelocityAccelAccelMin");
    number(e.velocityAccelAccelMax, *jump, "VelocityAccelAccelMax");
    number(e.velocityAccelTimeMin, *jump, "VelocityAccelTimeMin");
    number(e.velocityAccelTimeMax, *jump, "VelocityAccelTimeMax");
    number(e.brakingAcceleration, *jump, "BrakingAcceleration");
    number(e.facingToInputTimeMin, *jump, "FacingToInputTimeMin");
    number(e.facingToInputTimeMax, *jump, "FacingToInputTimeMax");
    number(e.noInputTime, *jump, "NoInputTime");
    name(e.dragProfileName, *jump, "DragProfileName");
  }
}
void jump(DodgeJumpEntry& e, const Node* node) {
  DodgeJumpDefaults(e, names);
  if (!node) return;
  base(e, *node);
  number(e.allowSpeedModificationUsingStick, *node, "AllowSpeedModificationUsingStick");
  number(e.translationTime, *node, "TranslationTime");
  number(e.baseTranslationDistance, *node, "BaseTranslationDistance");
  number(e.neutralStickSpeedPct, *node, "NeutralStickSpeedPct");
  number(e.forwardStickSpeedPct, *node, "ForwardStickSpeedPct");
  number(e.backwardStickSpeedPct, *node, "BackwardStickSpeedPct");
  number(e.minForwardStickSpeed, *node, "MinForwardStickSpeed");
  number(e.timeForMaxStickInput, *node, "TimeForMaxStickInput");
  number(e.maxStickInputAtMinTime, *node, "MaxStickInpuAtMinTime");
  number(e.minAnimRate, *node, "MinAnimRate");
  number(e.maxAnimRate, *node, "MaxAnimRate");
  number(e.restoreFacingOnLand, *node, "RestoreFacingOnLand");
  number(e.requireJumpAnimToFinish, *node, "RequireJumpAnimToFinish");
  number(e.useNorthSouthAnimFilterOnly, *node, "UseNorthSouthAnimFilterOnly");
  name(e.jumpAnimName, *node, "JumpAnimName");
  name(e.landAnimName, *node, "LandAnimName");
}
void air(DodgeAirEntry& e, const Node* node) {
  DodgeAirDefaults(e, names);
  if (!node) return;
  base(e, *node);
  name(e.animName, *node, "AnimName");
  number(e.introDuration, *node, "IntroDuration");
  number(e.initialSpeed, *node, "InitialSpeed");
  number(e.dragStartTime, *node, "DragStartTime");
  number(e.startingDrag, *node, "StartingDrag");
  number(e.endingDrag, *node, "EndingDrag");
}
void ground(DodgeGroundEntry& e, const Node* node) {
  DodgeGroundDefaults(e, names);
  if (!node) return;
  object(*node);
  number(e.isEnabled, *node, "IsEnabled");
  number(e.animStartTime, *node, "AnimStartTime");
  number(e.invulnerableTime, *node, "InvulnerabeTime");
  number(e.knockbackImmuneTime, *node, "KnockbackImmuneTime");
  number(e.noInputGoesBackward, *node, "NoInputGoesBackward");
  number(e.waitForDodgeRecovery, *node, "WaitForDodgeRecovery");
  number(e.translationDistance, *node, "TranslationDistance");
  number(e.travelTime, *node, "TravelTime");
  number(e.stopDodgeTime, *node, "StopDodgeTime");
  number(e.offensiveBreakoutTime, *node, "OffensiveBreakoutTime");
  number(e.defensiveBreakoutTime, *node, "DefensiveBreakoutTime");
  number(e.parryBreakoutTime, *node, "ParryBreakoutTime");
  number(e.defaultBreakoutTime, *node, "DefaultBreakoutTime");
  number(e.forceRotateToTargetEndTime, *node, "ForceRotateToTargetEndTime");
  name(e.animName, *node, "AnimName");
  name(e.recoveryAnimName, *node, "RecoveryAnimName");
  number(e.overrideTimeScaleValues, *node, "OverrideTimeScaleValues");
  number(e.canCrouchDodge, *node, "CanCrouchDodge");
}
}  // namespace

DodgeConfig LoadDodgeConfig(const assets::Archives& archives) {
  const auto config = assets::LoadConfig(archives, "configs/hero/hero_dodgeconfig.config");
  if (config.type != "HeroDodgeConfig") throw std::runtime_error("HeroDodgeConfig: unexpected asset type");
  object(config.content);
  DodgeConfig out{};
  out.manager = DodgeManagerConfigDefaults();
  number(out.manager.start.airDodgeCooldown, config.content, "AirDodgeCooldown");
  number(out.manager.start.counterDamageImmunityTime, config.content, "CounterDodgeDamageImmunityTime");
  number(out.manager.recoveryCap, config.content, "MaxDodgeEndDamageImmunityTime");
  if (const auto* persist = config.content.find("PersistTimes")) {
    object(*persist);
    constexpr const char* fields[] = {"DefaultStandardDodge", "DefaultGoodDodge", "MeleeDodge", "DodgeUnderSlam", "JumpOffTarget"};
    for (size_t i = 0; i < std::size(fields); ++i) number(out.manager.start.persistTimes[i], *persist, fields[i]);
  }
  constexpr const char* jumps[] = {"DodgeJumpDefault", "DodgeJumpFromPerch", "DodgeJumpFromWall", "DodgeJumpOver",
      "DodgeJumpOffTarget", "DodgeJumpOffTargetNeutralInput", "DodgeJumpOffTargetAir", "DodgeJumpOffTargetNeutralInputAir"};
  constexpr const char* airs[] = {"DodgeJumpFromAir", "DodgeCounterFromAirStrafe", "DodgeCounterFromAirAway"};
  for (size_t i = 0; i < out.jump.size(); ++i) jump(out.jump[i], config.content.find(jumps[i]));
  for (size_t i = 0; i < out.air.size(); ++i) air(out.air[i], config.content.find(airs[i]));
  constexpr const char* grounds[] = {"DodgeGround", "DodgeCounterStrafe", "DodgeCounterAway", "DodgeGroundHeroVenom",
      "DodgeCounterStrafeHeroVenom", "DodgeCounterAwayHeroVenom", "DodgeGroundRageMode", "DodgeGroundHeroMJ"};
  for (size_t i = 0; i < out.ground.size(); ++i) ground(out.ground[i], config.content.find(grounds[i]));
  out.counterAway = DodgeCounterAwayDefaults();
  number(out.counterAway.maxDist, config.content, "CounterDodgeAwayMaxDist");
  number(out.counterAway.testDist, config.content, "CounterDodgeAwayTestDist");
  number(out.counterAway.maxAngle, config.content, "CounterDodgeAwayMaxAngle");
  out.maxTimeOnWall = FloatFromBits(0x3ea8f5c3);  // HeroDodgeOnWallData vf10 0x1f1efa0: 0.33
  if (const auto* onWall = config.content.find("DodgeOnWallData")) {
    object(*onWall);
    number(out.maxTimeOnWall, *onWall, "MaxTimeOnWall");
  }
  out.traversal = {5.0f, 26.0f, 2.25f, 130.0f, 55.0f};
  if (const auto* t = config.content.find("TraversalDodgeData")) {
    object(*t);
    number(out.traversal.speed, *t, "BoostMagnitudeStart");
    number(out.traversal.target, *t, "BoostMagnitudePeak");
    number(out.traversal.target2, *t, "BoostMagnitudeMin");
    number(out.traversal.rate, *t, "BoostMagnitudeAccel");
    number(out.traversal.rate2, *t, "BoostMagnitudeDecel");
  }
  const auto toWall = [&](DodgeToWallRange& r, const char* field) {
    r = {10.0f, 4.0f, 2.0f, 0.0f, 20.0f, 3.0f};  // HeroAirDodgeToWallData vf10 0x1f1e030
    if (const auto* n = config.content.find(field)) {
      object(*n);
      number(r.maxRange, *n, "MaxRange");
      number(r.initialExtra, *n, "InitialExtraRange");
      number(r.finalExtra, *n, "FinalExtraRange");
      number(r.lookAhead, *n, "LookAheadTime");
      number(r.maxAngle, *n, "MaxAngleDeviation");
      number(r.minSpeed, *n, "MinSpeed");
    }
  };
  out.buttonWallRange = 4.0f;  // HeroDodgeToWallData vf10 0x1f1efc0
  if (const auto* n = config.content.find("DodgeToWallData")) {
    object(*n);
    number(out.buttonWallRange, *n, "MaxRange");
  }
  toWall(out.airToWall, "AirDodgeToWallData");
  toWall(out.jumpToWall, "JumpDodgeToWallData");
  out.wallGraspMaxAngle = 60.0f;
  number(out.wallGraspMaxAngle, config.content, "DodgeIntoWallGraspMaxAngle");
  out.jumpOffYank = {-1.0f, 0.1f, 0.0f};
  if (const auto* n = config.content.find("JumpOffYankData")) {
    object(*n);
    number(out.jumpOffYank.x, *n, "PeakRelativeInputStart");
    number(out.jumpOffYank.y, *n, "PeakRelativeInputEnd");
    number(out.jumpOffYank.z, *n, "PeakRelativeTransitionTime");
  }
  return out;
}
}  // namespace msm2::state
