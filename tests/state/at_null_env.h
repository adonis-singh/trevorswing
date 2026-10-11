// Default (do-nothing) environments for the Web Whip replays: every engine call answers zero / null. A replay derives its class from these and
// overrides the calls whose answers it takes from the recording.
#pragma once
#include "msm2/state_web_yank_and_throw_phase.h"
#include "msm2/state_web_yank_base_enter.h"
#include "msm2/state_web_yank_and_throw_proc.h"
#include "msm2/state_web_yank_virtuals.h"
#include "msm2/state_web_yank_generic_virtuals.h"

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
  void SelfVfD0(AndThrowProc&, float) override {}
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

struct NullPhaseEnv : AtPhaseEnv {
  uint32_t HeroId() override { return 0; }
  const uint8_t* Entity(uint32_t) override { return nullptr; }
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return nullptr; }
  const uint8_t* HeroConfig() override { return nullptr; }
  uint8_t* Graph() override { return nullptr; }
  float StateClock(const uint8_t*) override { return 0.0f; }
  Vec3 SelfPosition() override { return {}; }
  Vec3 EntityPosition(const uint8_t*) override { return {}; }
  uint32_t LocEntityAt(size_t) override { return 0; }
  float GraphTime(uint32_t) override { return 0.0f; }
  float GraphRate(uint32_t) override { return 0.0f; }
  float GraphLength(uint32_t) override { return 0.0f; }
  const uint8_t* GraphClip(uint32_t) override { return nullptr; }
  void GraphSetRate(float, uint8_t) override {}
  void GraphSetTime(float, uint32_t) override {}
  void GraphReset() override {}
  void GraphTag(uint32_t, uint32_t) override {}
  bool GraphReady() override { return false; }
  uint32_t GraphRequest(uint32_t, float) override { return 0; }
  uint32_t GraphHandle() override { return 0; }
  uint8_t* ClipLookup(uint32_t) override { return nullptr; }
  float ConfigRange(const uint8_t*, uint32_t) override { return 0.0f; }
  float ConfigValue(uint32_t) override { return 0.0f; }
  void ClipEvents(const uint8_t*, uint32_t, float) override {}
  void Call11609d0(const uint8_t*, float*, float*) override {}
  float TimeInPhase(uint32_t) override { return 0.0f; }
  float TimeInState() override { return 0.0f; }
  bool Pressed(uint32_t, float, uint8_t) override { return false; }
  void Consume(uint32_t, uint8_t) override {}
  uint32_t ButtonHash(uint32_t) override { return 0; }
  uint8_t* PostMsg(const AtPost&) override { return nullptr; }
  void EventBus() override {}
  void CacheObjF0Vf68() override {}
  void Call1161800() override {}
  void Lines12a7180() override {}
  void Call145a610(uint32_t, const uint8_t*) override {}
  uint8_t* Cache228() override { return nullptr; }
  void Call1053810(const uint8_t*, uint32_t, uint32_t, uint32_t, uint8_t) override {}
  void Call1053990(const uint8_t*) override {}
  bool HasPose() override { return false; }
  void Pose50(uint32_t, uint32_t) override {}
  void Pose58(uint32_t, uint32_t) override {}
  void ReleaseHandle(size_t) override {}
  void Call2bd6bc0(const uint8_t*) override {}
  void Call609b20(const uint8_t*, uint32_t) override {}
  void Call609a40(const uint8_t*, const uint8_t*) override {}
  void CallAffda0(const uint8_t*, uint32_t, uint32_t) override {}
  void CallAffd00(const uint8_t*, const Vec3&) override {}
  void Call129a0f0() override {}
  void Call129a670() override {}
  void WamCarry(const uint8_t*, float, float) override {}
  float WamValue(const uint8_t*) override { return 0.0f; }
  uint32_t PerkClip(const uint8_t*, uint8_t) override { return 0; }
  float PerkRate(const uint8_t*) override { return 0.0f; }
  const uint8_t* ConfigEntry(const uint8_t*, uint32_t) override { return nullptr; }
  void Call298d3f0(uint32_t) override {}
  const uint8_t* Call37030(const uint8_t*) override { return nullptr; }
  bool ObjHas(uint32_t) override { return false; }
  uint8_t ObjFlags(uint32_t) override { return 0; }
  const uint8_t* ObjFind(uint32_t) override { return nullptr; }
  uint8_t* AddLineMgr(size_t, uint8_t) override { return nullptr; }
  uint8_t* AddIntroMgr() override { return nullptr; }
  void* HandleObject(uint32_t) override { return nullptr; }
  float LineProgress(const void*) override { return 0.0f; }
  bool SelfVf30(AndThrowProc&) override { return false; }
  uint32_t SelfVfB8(AndThrowProc&, uint8_t) override { return 0; }
  void SelfVfC0(AndThrowProc&, const uint8_t*) override {}
  void SelfVfC8(AndThrowProc&, uint32_t) override {}
  bool SelfVfE0(AndThrowProc&, const uint8_t*) override { return false; }
  void SelfVfE8(AndThrowProc&) override {}
  bool SelfVfF8(AndThrowProc&, uint32_t) override { return false; }
  void SelfVf100(AndThrowProc&, uint8_t, uint8_t) override {}
  void SelfVf120(AndThrowProc&) override {}
  void SelfVf138(AndThrowProc&) override {}
  void SelfVf140(AndThrowProc&, uint32_t, uint8_t) override {}
  void SelfVf148(AndThrowProc&, uint32_t, uint8_t) override {}
  void SelfVf150(AndThrowProc&, uint32_t, uint8_t, uint8_t) override {}
  void SelfVf158(AndThrowProc&, const uint8_t*) override {}
};

struct NullBaseEnterEnv : WybEnv {
  void StateOnEnter(AndThrowProc&, const uint8_t*) override {}
  void LocCopy(uint8_t*, const uint8_t*) override {}
  void LocTemp() override {}
  void LocSetA(uint8_t*, uint32_t) override {}
  void LocSetB(uint8_t*, uint8_t) override {}
  uint32_t LocEntityAt(size_t) override { return 0; }
  const uint8_t* Entity(uint32_t) override { return nullptr; }
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return nullptr; }
  const uint8_t* Transform(const uint8_t*) override { return nullptr; }
  Vec3 ActorPosition(AndThrowProc&) override { return {}; }
  const uint8_t* ActorTransform(AndThrowProc&) override { return nullptr; }
  void LineList(WybLineList&) override {}
  const uint8_t* ObjC10(uint32_t) override { return nullptr; }
  uint8_t ObjC40(uint32_t, uint32_t) override { return 0; }
  const uint8_t* HandleObject(uint32_t) override { return nullptr; }
  void ObjA8Vf50(uint32_t) override {}
  void MoverSetF5c8(float, float, float) override {}
  uint32_t HeroId(AndThrowProc&) override { return 0; }
  void PostEntityMessage(uint32_t, uint32_t) override {}
  uint32_t AddShotComponent(const uint8_t*) override { return 0; }
  void TrackerSet(const uint8_t*, uint32_t) override {}
  void HeroTrackingOn(const uint8_t*) override {}
  float MoverF6dc() override { return 0.0f; }
  bool HasObj318() override { return false; }
  void Obj318Enter(float) override {}
  void Call_fbb0a0() override {}
  void TrackerFallMode() override {}
  void RegisterHandler(uint32_t, uint64_t) override {}
  bool MsgIsReact(const uint8_t*) override { return false; }
  void LineEventSet(const void*, uint8_t) override {}
};

struct NullVirtualsEnv : WyvEnv {
  uint32_t HeroId(AndThrowProc&) override { return 0; }
  const uint8_t* Entity(uint32_t) override { return nullptr; }
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return nullptr; }
  uint32_t LocEntityAt(size_t) override { return 0; }
  Vec3 ActorPosition(AndThrowProc&) override { return {}; }
  Vec3 EntityPosition(const uint8_t*) override { return {}; }
  const uint8_t* ActorTransform(AndThrowProc&) override { return nullptr; }
  const uint8_t* HeroConfig(AndThrowProc&) override { return nullptr; }
  uint8_t LocQuery(size_t, uint8_t) override { return 0; }
  uint32_t LocHandle(size_t, uint8_t) override { return 0; }
  Vec3 LocPosition(AndThrowProc&, size_t, const Vec3&) override { return {}; }
  void ClipTimes(AndThrowProc&, const uint8_t*, float*, float*) override {}
  void Call11609d0(AndThrowProc&, const uint8_t*, float*, float*) override {}
  float ConfigRange(AndThrowProc&, const uint8_t*, uint32_t) override { return 0.0f; }
  float ConfigValue(AndThrowProc&, uint32_t) override { return 0.0f; }
  uint32_t GraphClipHandle(AndThrowProc&, uint32_t) override { return 0; }
  uint8_t* ClipLookup(uint32_t) override { return nullptr; }
  void GraphCall28cc150(AndThrowProc&, uint32_t) override {}
  float Angle(const Vec3&, const Vec3&) override { return 0.0f; }
  bool MiReady(const uint8_t*) override { return false; }
  void MiSetF(const uint8_t*, float) override {}
  void MiStart(const uint8_t*, uint32_t, float, uint32_t) override {}
  void Call323de00(const uint8_t*) override {}
  uint8_t* AddComponent(const uint8_t*, uint32_t, const uint32_t*, int) override { return nullptr; }
  void Call29ba570(const uint8_t*) override {}
  void Call_be0e90(uint32_t, uint32_t, uint32_t, const Vec3&, const Vec3&, const Vec3&) override {}
  void Call_be0df0(uint32_t, uint32_t, uint32_t) override {}
  uint8_t* EventBegin() override { return nullptr; }
  void EventPost(uint8_t*, uint32_t) override {}
  void EventEnd(uint8_t*) override {}
  uint8_t* PostMsg(const AtPost&) override { return nullptr; }
  void* HandleObject(uint32_t) override { return nullptr; }
  void Call1034720(void*) override {}
  void BaseVf148(AndThrowProc&, uint32_t, uint8_t) override {}
  void Call1032fc0(void*) override {}
  const uint8_t* SwingConfig(const uint8_t*) override { return nullptr; }
  void Call_ab3060(const uint8_t*, uint32_t, float) override {}
  void Call_ab3010(const uint8_t*, uint32_t, float) override {}
  void Call_ab30b0(const uint8_t*, uint32_t, uint8_t) override {}
};

struct NullGenericVirtualsEnv : WgvEnv {
  uint32_t HeroId(const uint8_t*) override { return 0; }
  const uint8_t* Entity(uint32_t) override { return nullptr; }
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return nullptr; }
  uint32_t LocEntityAt(const uint8_t*, size_t) override { return 0; }
  const uint8_t* HeroConfig(const uint8_t*) override { return nullptr; }
  Vec3 ActorPosition(const uint8_t*) override { return {}; }
  Vec3 EntityPosition(const uint8_t*) override { return {}; }
  const uint8_t* ActorMatrix(const uint8_t*) override { return nullptr; }
  const uint8_t* ActorBasis(const uint8_t*) override { return nullptr; }
  void* HandleObject(const uint8_t*) override { return nullptr; }
  bool SelfVf30(uint8_t*) override { return false; }
  uint32_t SelfVfB8(uint8_t*, uint8_t) override { return 0; }
  void SelfVfC8(uint8_t*, const uint8_t*) override {}
  void SelfVf110(uint8_t*) override {}
  void SelfVf118(uint8_t*) override {}
  void SelfVf120(uint8_t*) override {}
  void SelfVf128(uint8_t*, const uint8_t*) override {}
  void BaseLook(uint8_t*) override {}
  uint32_t BaseVfB8(uint8_t*, uint8_t) override { return 0; }
  void BaseVf34(uint8_t*) override {}
  void BaseVf35(uint8_t*) override {}
  void BaseVf150(uint8_t*, uint32_t, uint8_t, uint8_t) override {}
  void BaseLines(uint8_t*) override {}
  void EntryMessage(uint8_t*) override {}
  void EntryLines(uint8_t*) override {}
  void GraphTag(const uint8_t*, uint32_t, uint32_t) override {}
  uint32_t GraphRequest(const uint8_t*, uint32_t, float) override { return 0; }
  uint32_t GraphHandle(const uint8_t*) override { return 0; }
  const uint8_t* ClipLookup(uint32_t) override { return nullptr; }
  float ClipRange(const uint8_t*, const uint8_t*, uint32_t) override { return 0.0f; }
  bool AnimNearEnd(uint8_t*, float, uint32_t) override { return false; }
  void StateSet(uint8_t*, uint8_t) override {}
  void EventBus(const uint8_t*) override {}
  void LookUpdate(const uint8_t*, uint8_t*, float) override {}
  void HitPauseInit(uint8_t*) override {}
  void HitPausePost(void*, const uint8_t*) override {}
  void* Sink(const uint8_t*) override { return nullptr; }
  void PostTransition(void*, uint32_t, uint32_t, const char*) override {}
  void GroupSet(void*, uint32_t) override {}
  void Call1053990(const uint8_t*) override {}
  uint8_t* AttackBegin(uint32_t, uint32_t, uint32_t, const Vec3&, const Vec3&, const Vec3&) override { return nullptr; }
  uint8_t* AttackBegin2(uint32_t, uint32_t, uint32_t) override { return nullptr; }
  void AttackSetMove(uint8_t*, uint32_t) override {}
  void AttackCustom(uint8_t*, uint64_t, uint64_t, uint64_t, uint64_t, uint32_t) override {}
  uint8_t* PostEventEea0(const AtPost&) override { return nullptr; }
  uint8_t* PostEventF080(const AtPost&) override { return nullptr; }
  void Call145a610(const uint8_t*, uint32_t, const uint8_t*) override {}
  uint8_t* AddComponent(const uint8_t*, uint32_t) override { return nullptr; }
  void Call_f18880(uint8_t*, uint32_t) override {}
  void ListSend(const uint8_t*, const WgList&) override {}
  const uint8_t* SwingConfig(const uint8_t*) override { return nullptr; }
  void Call_ab3060(const uint8_t*, uint32_t, float) override {}
  void Call_ab3010(const uint8_t*, uint32_t, float) override {}
  void Call_ab30b0(const uint8_t*, uint32_t, uint8_t) override {}
  void LineSetDir(const uint8_t*, const Vec3&) override {}
  void ScopeBegin() override {}
  uint64_t ScopeToken() override { return 0; }
  void ScopeEnd() override {}
  void ClipEventCall(const uint8_t*, const uint8_t*, const uint8_t*, float, uint32_t, uint64_t) override {}
  void MarkerSetVec(const uint8_t*, const Vec3&) override {}
};

}  // namespace msm2::state
