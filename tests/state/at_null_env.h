// Default (do-nothing) environments for the Web Whip replays: every engine call answers zero / null. A replay derives its class from these and
// overrides the calls whose answers it takes from the recording.
#pragma once
#include "msm2/state_web_yank_and_throw_proc.h"

namespace msm2::state {

struct NullRunEnv : AtRunEnv {
  uint32_t HeroId() override { return 0; }
  const uint8_t* Entity(uint32_t) override { return nullptr; }
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return nullptr; }
  void BaseInit() override {}
  void BaseVf21() override {}
  uint32_t PerkYank(const uint8_t*, bool) override { return 0; }
  uint32_t PerkThrow(const uint8_t*, bool) override { return 0; }
  float PerkRate(const uint8_t*) override { return 0.0f; }
  float PerkSpeed(const uint8_t*) override { return 0.0f; }
  const uint8_t* HeroConfig() override { return nullptr; }
  uint8_t* Graph() override { return nullptr; }
  void GraphTag(uint32_t, uint32_t) override {}
  uint8_t* PostMessage(uint32_t, uint32_t) override { return nullptr; }
  void Call12a76f0() override {}
  void Call12a6fe0() override {}
  void TailVf110() override {}
  void TailVf118() override {}
  void Tail129aa50() override {}
  void BaseExit(uint64_t) override {}
  bool HasPose() override { return false; }
  void PoseCall(uint32_t, uint32_t) override {}
  void ReleaseHandle(size_t) override {}
  void SturdyOff(const uint8_t*) override {}
  const uint8_t* Cache228() override { return nullptr; }
  void Call10537b0() override {}
  const uint8_t* Call2be4170() override { return nullptr; }
  void Call2bd7490(const uint8_t*, uint32_t) override {}
  bool Vf6() override { return false; }
  void CombatCameraOff() override {}
  bool HasStance() override { return false; }
  void StanceClear() override {}
  bool HasMover() override { return false; }
  void MoverClearBits(uint32_t) override {}
  void LocalBaseInit() override {}
  void Init420(uint8_t*) override {}
  uint64_t MessageClass(const char*) override { return 0; }
  bool ObjVf700() override { return false; }
  bool ObjVfC8(float) override { return false; }
  bool Call108ac00() override { return false; }
  bool ObjVfF8() override { return false; }
  uint32_t SelfVf88() override { return 0; }
  uint8_t SelfVf80() override { return 0; }
  bool ObjVf2a8(uint8_t, uint32_t, float) override { return false; }
  bool ObjVfB0() override { return false; }
  bool Transitions() override { return false; }
  float StateClock(const uint8_t*) override { return 0.0f; }
  const float* ActorMatrix() override { return nullptr; }
  Vec3 ActorPosition(AndThrowLocal&) override { return {}; }
  AtMsg* MsgNew(uint64_t) override { return nullptr; }
  void MsgField(AtMsg*, uint32_t, const void*, uint32_t) override {}
  void MsgSend(AndThrowLocal&, AtMsg*) override {}
  void MsgSendA(AndThrowLocal&, AtMsg*) override {}
  void MsgTarget(AndThrowLocal&, AtMsg*) override {}
  void MsgKeepAlive(AndThrowLocal&, AtMsg*, float) override {}
  void DriverUpdate(AndThrowLocal&, float) override {}
  float TimeSinceMessage(AndThrowLocal&) override { return 0.0f; }
  float TimeInState(AndThrowLocal&) override { return 0.0f; }
  void SelfVf98(AndThrowLocal&, bool) override {}
  void SelfVfA0(AndThrowLocal&) override {}
  void SelfVfA8(AndThrowLocal&) override {}
  void SelfVfB0(AndThrowLocal&, float, AtMsg*) override {}
  void FxStop(AndThrowLocal&) override {}
  void FxStart(AndThrowLocal&) override {}
  void WamRelease() override {}
  Vec3 PlatformPos(const uint8_t*, const Vec3&, const Vec3&) override { return {}; }
  void LocalBaseEnter(AndThrowLocal&, const uint8_t*) override {}
  void LocSetAttached(AndThrowLocal&, uint8_t) override {}
  uint32_t LocId1160180(AndThrowLocal&) override { return 0; }
  uint32_t LocEntity(AndThrowLocal&) override { return 0; }
  void Call_afa480(AndThrowLocal&) override {}
  void Lock271f0(float) override {}
  void Lock26ea0(uint32_t) override {}
  void Wam104a980(uint32_t) override {}
  void Wam1047b20(uint32_t) override {}
  uint64_t EventSink() override { return 0; }
  bool HasEventBus() override { return false; }
  void PostTransition(uint64_t, uint32_t, uint32_t, const char*) override {}
  void LocalBaseExit(AndThrowLocal&) override {}
  void Call_afa4a0(AndThrowLocal&) override {}
  bool HasCamObj() override { return false; }
  void CamEnd() override {}
  bool HasWam() override { return false; }
  void WamEnd() override {}
  bool HasLock() override { return false; }
  void LockEnd() override {}
  const uint8_t* Processor(AndThrowLocal&) override { return nullptr; }
  void ReleaseLocalHandle(size_t) override {}
  void ProcCall129a0f0(const uint8_t*) override {}
  Vec3 ComponentPosition(const uint8_t*) override { return {}; }
  void Launch(const uint8_t*, uint32_t, const Vec3&, const Vec3&) override {}
  void Call14595b0(uint32_t, float) override {}
  void PostDeinit(uint64_t, uint32_t, const char*) override {}
  float GraphTime() override { return 0.0f; }
  float GraphRate() override { return 0.0f; }
  AtGraphMotion GraphMotion() override { return {}; }
  void GraphFacing(const Vec3&, const AtFacingDesc&) override {}
  float ProcCall129a670(const uint8_t*) override { return 0.0f; }
  bool AirCombatBoost(const uint8_t*, float*) override { return false; }
  Vec3 Cushion(const uint8_t*, const Vec3&, float, const Vec3&) override { return {}; }
  void MoveActor(const Vec3&) override {}
  void BaseUpdate(AndThrowLocal&, AtMsg*, const Vec3&, const Vec3&) override {}
};

struct NullProcEnv : AtProcEnv {
  uint32_t HeroId() override { return 0; }
  const uint8_t* Entity(uint32_t) override { return nullptr; }
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return nullptr; }
  void BaseInit() override {}
  void BaseVf21() override {}
  uint32_t PerkYank(const uint8_t*, bool) override { return 0; }
  uint32_t PerkThrow(const uint8_t*, bool) override { return 0; }
  float PerkRate(const uint8_t*) override { return 0.0f; }
  float PerkSpeed(const uint8_t*) override { return 0.0f; }
  const uint8_t* HeroConfig() override { return nullptr; }
  uint8_t* Graph() override { return nullptr; }
  void GraphTag(uint32_t, uint32_t) override {}
  uint8_t* PostMessage(uint32_t, uint32_t) override { return nullptr; }
  void Call12a76f0() override {}
  void Call12a6fe0() override {}
  void TailVf110() override {}
  void TailVf118() override {}
  void Tail129aa50() override {}
  void BaseExit(uint64_t) override {}
  bool HasPose() override { return false; }
  void PoseCall(uint32_t, uint32_t) override {}
  void ReleaseHandle(size_t) override {}
  void SturdyOff(const uint8_t*) override {}
  const uint8_t* Cache228() override { return nullptr; }
  void Call10537b0() override {}
  const uint8_t* Call2be4170() override { return nullptr; }
  void Call2bd7490(const uint8_t*, uint32_t) override {}
  bool Vf6() override { return false; }
  void CombatCameraOff() override {}
  bool HasStance() override { return false; }
  void StanceClear() override {}
  bool HasMover() override { return false; }
  void MoverClearBits(uint32_t) override {}
  void LocalBaseInit() override {}
  void Init420(uint8_t*) override {}
  uint64_t MessageClass(const char*) override { return 0; }
  bool ObjVf700() override { return false; }
  bool ObjVfC8(float) override { return false; }
  bool Call108ac00() override { return false; }
  bool ObjVfF8() override { return false; }
  uint32_t SelfVf88() override { return 0; }
  uint8_t SelfVf80() override { return 0; }
  bool ObjVf2a8(uint8_t, uint32_t, float) override { return false; }
  bool ObjVfB0() override { return false; }
  bool Transitions() override { return false; }
  void BaseEnter(const uint8_t*) override {}
  void LocSetAttached(uint8_t) override {}
  uint32_t LocId1160180() override { return 0; }
  uint32_t LocEntity() override { return 0; }
  uint32_t Call145fe00() override { return 0; }
  void SturdyOn(const uint8_t*) override {}
  void MomentumOn(const uint8_t*, uint32_t) override {}
  void StanceSet() override {}
  void MoverSetBits(uint32_t) override {}
  void SelfVfA8() override {}
  void SelfVfB0() override {}
  uint8_t* LineEvent(size_t) override { return nullptr; }
  uint8_t LineEventQuery(uint8_t*, uint8_t) override { return 0; }
  void LineEventAttach(uint8_t*, uint8_t, uint8_t) override {}
  void RegisterHandler(uint32_t, uint64_t) override {}
  uint64_t MsgClassOf(const void*) override { return 0; }
  bool MsgLookup(const void*, uint32_t, uint32_t*) override { return false; }
  bool MsgRead(const void*, uint32_t, void*, uint32_t) override { return false; }
  bool MsgPresent(const void*, int32_t) override { return false; }
  void HandleInit(uint8_t*) override {}
  uint32_t HandleId(const uint8_t*) override { return 0; }
  void StateMessageApply(AndThrowProc&, const void*, uint8_t) override {}
  float GraphTime() override { return 0.0f; }
  float GraphRate() override { return 0.0f; }
  float Call129a670(AndThrowProc&) override { return 0.0f; }
  void WamCarry(const uint8_t*, float, float) override {}
  bool ButtonDown(uint32_t) override { return false; }
  uint32_t ButtonHash(uint32_t) override { return 0; }
  void WamUserEnd() override {}
  void WamUserCarry(const uint8_t*, uint32_t, float) override {}
  uint32_t LocId11606f0(AndThrowProc&) override { return 0; }
  void SelfVfD0(AndThrowProc&) override {}
  void SelfVfD8(AndThrowProc&, float) override {}
  void SelfVfF0(AndThrowProc&) override {}
  void SelfVf108(AndThrowProc&) override {}
  void InitProcessor() override {}
  void LookYaw(float, float) override {}
  void LookPitch(float, float) override {}
  void LookDone() override {}
  void ExitBase() override {}
  uint32_t LocEntityAt(size_t) override { return 0; }
  void Call1011100(const uint8_t*) override {}
  void Call1010230(const uint8_t*, uint32_t, uint32_t) override {}
  void SelfVf138() override {}
  bool HasObjA8() override { return false; }
  void ObjA8Vf58(uint32_t) override {}
  bool HasObj1f8() override { return false; }
  void Obj1f8Call1161330(uint8_t) override {}
  bool HasObj318() override { return false; }
  void Obj318End() override {}
  bool SelfVf160() override { return false; }
  void SelfVf148(uint32_t, uint8_t) override {}
  void GraphCall28cb150() override {}
  uint8_t* PostBaseMessage(uint32_t, uint32_t) override { return nullptr; }
  uint32_t LineEventHandle(const uint8_t*, uint8_t) override { return 0; }
  bool HandleResolves(uint32_t) override { return false; }
  const void* HandleObject(uint32_t) override { return nullptr; }
  const void* ObjClass(const void*) override { return nullptr; }
  bool IsA(const void*, uint32_t) override { return false; }
  void SelfVf158(const void*) override {}
  void Call29ba570(const uint8_t*) override {}
};

}  // namespace msm2::state
