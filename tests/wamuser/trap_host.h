// A WamUserHost whose every answer traps: the tests override what the function under test may ask.
#pragma once
#include "msm2/wam_user.h"

namespace wamtest {

struct TrapHost : msm2::wamuser::WamUserHost {
  float MoverHeight() override { __builtin_trap(); }
  float MoverContactTime() override { __builtin_trap(); }
  msm2::Vec3 MoverVelocity() override { __builtin_trap(); }
  float MoverDt() override { __builtin_trap(); }
  msm2::Vec3 MoverMove() override { __builtin_trap(); }
  msm2::Vec3 MoverUp() override { __builtin_trap(); }
  bool TrackerSprint() override { __builtin_trap(); }
  bool HasHealth() override { __builtin_trap(); }
  bool HealthVf0() override { __builtin_trap(); }
  float HealthEe6050() override { __builtin_trap(); }
  bool HasTransform() override { __builtin_trap(); }
  msm2::Vec3 TransformForward() override { __builtin_trap(); }
  float TransformScale() override { __builtin_trap(); }
  uint32_t WamVolume() override { __builtin_trap(); }
  int CombatState() override { __builtin_trap(); }
  uint32_t ComboMode() override { __builtin_trap(); }
  int FinisherStorageBase() override { __builtin_trap(); }
  bool HasExtraFinisherStoragePerk() override { __builtin_trap(); }
  msm2::wamuser::SpiderAssault& Assault() override { __builtin_trap(); }
  bool HasItem(uint64_t) override { __builtin_trap(); }
  int CharacterType() override { __builtin_trap(); }
  uint8_t CharacterFlags15d() override { __builtin_trap(); }
  int GameMode() override { __builtin_trap(); }
  bool SuitPowerBit() override { __builtin_trap(); }
  bool CharacterCheck10688b0() override { __builtin_trap(); }
  bool AbilityLocked(uint32_t) override { __builtin_trap(); }
  bool TargetExists(uint32_t) override { __builtin_trap(); }
  bool TargetFinisherLevel(uint32_t, uint32_t*) override { __builtin_trap(); }
  bool TargetFinisherLocked(uint32_t) override { __builtin_trap(); }
  float TargetMarkerHeight(uint32_t) override { __builtin_trap(); }
  void PostTargetFinisher(uint32_t, uint8_t) override { __builtin_trap(); }
  void PostSelfTarget(uint32_t) override { __builtin_trap(); }
  void PostSelf(uint32_t) override { __builtin_trap(); }
  bool FirstAttackHook() override { __builtin_trap(); }
  void ActorEvent(uint32_t) override { __builtin_trap(); }
  void ComboEffect(int) override { __builtin_trap(); }
  void SpendFocus(float) override { __builtin_trap(); }
  void HudLock(bool) override { __builtin_trap(); }
  bool HasChainFinisherPerk() override { __builtin_trap(); }
  bool CombatCameraHold() override { __builtin_trap(); }
  float ComboDecayScale() override { __builtin_trap(); }
  bool HasLockGate() override { __builtin_trap(); }
  bool LockGate(int) override { __builtin_trap(); }
  uint32_t TmFrame() override { __builtin_trap(); }
  bool LockQuery(LockResult*) override { __builtin_trap(); }
  bool MarkerRule() override { __builtin_trap(); }
  uint32_t SpawnMarker(uint32_t, float) override { __builtin_trap(); }
  void StopEffect(uint32_t) override { __builtin_trap(); }
  void PostFinisherHitSelf(uint32_t) override { __builtin_trap(); }
  void PostFinisherHitTarget(uint32_t) override { __builtin_trap(); }
  bool FirstAttackHookEnd() override { __builtin_trap(); }
  void PickerMoveEnd() override { __builtin_trap(); }
  void MoveDamageSourceEnd(uint32_t) override { __builtin_trap(); }
};

}  // namespace wamtest
