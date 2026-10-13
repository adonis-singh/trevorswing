// HeroDodgeManager size1da0 from ClassInfo initializer11d571; Continue1089220 and direction1087220/1085810.
#pragma once
#include <cstdint>
#include <span>
#include "msm2/math.h"

namespace msm2::state {
struct DodgeManager {
  alignas(16) uint8_t b[0x1da0];
};
//108e460; packed0x80 record after its separate4-byte slot ID,32 slots of stride0x84.
void DodgeTargetConstruct(std::span<uint8_t, 0x80> target);
//1084130. Vtables must be actual Component/manager metadata, not invented object identities.
//Constructor leaves Actor+10/cache48 and many fields untouched;10839d0 initialize is still required.
void DodgeManagerConstruct(DodgeManager& manager, uint64_t componentVtable, uint64_t managerVtable);
//10839d0 local stack objects:50B incoming Prius,58B parry Prius,24B delegate and30B descriptor.
//Caller owns initial scratch bytes; native writes only32 bits of delegate+10 and descriptor+28.
struct DodgeInitializeWorkspace {
  alignas(16) uint8_t incoming[0x50];
  alignas(16) uint8_t parry[0x58];
  alignas(16) uint8_t delegate[0x18];
  uint8_t descriptor[0x30];
};
struct DodgeInitializeEnv {
  virtual ~DodgeInitializeEnv() = default;
  virtual uint8_t* HeroPointerCache(uint64_t actor) = 0;  //f230a0; actual cache or native null result
  //Required scoped constructor/default/dtor services; retain the same object across all calls.
  virtual void PriusCall(uint32_t routineRva, std::span<uint8_t> object) = 0;
  virtual uint8_t* CreateComponent(uint64_t actor, uint32_t classInfoRva, std::span<uint8_t> prius) = 0;  //28a42c0
  virtual void DamageMode(uint8_t* component, uint32_t mode) = 0;  //341f170(component,0)
  virtual uint64_t NativeAddress(uint32_t rva) = 0;  //actual translated metadata/delegate address
  virtual uint64_t MessageType(uint32_t globalRva) = 0;  //actual registered descriptor pointer value
  virtual void Subscribe(DodgeManager& manager, std::span<uint8_t, 0x30> descriptor) = 0;  //29b9ef0
  virtual void ClearDebugValue() = 0;  //2db0240(9f97420,10,0)
};
//Component vf0 only; actual Actor+10, component/DDL registry and message services must already exist.
void DodgeManagerInitialize(DodgeManager& manager, DodgeInitializeWorkspace& workspace, DodgeInitializeEnv& env);
struct DodgeLifecycleEnv {
  virtual ~DodgeLifecycleEnv() = default;
  virtual void ClearTarget(DodgeManager& manager, std::span<uint8_t, 0xa0> target) = 0;  //10859b0, may change live count/cache
  virtual void ReleaseHitReaction(uint8_t* component) = 0;  //10f4b90(component,0)
  virtual void ClearWamFlags(uint64_t actor, uint32_t flags) = 0;  //fbb030(actor,0x10)
  virtual void ClearDebugValue(uint32_t key) = 0;  //2db0240(9f97420,3,0)
  //29bd860(actor+80) or29bea20(actor+58), b1f26d0. Lookup only; never create a missing cache.
  virtual uint8_t* FindComponent(uint8_t* list, uint32_t classInfoRva, bool indexed) = 0;
};
void DodgeManagerDeactivate(DodgeManager& manager, DodgeLifecycleEnv& env);  //1083d30, Component vf8
void DodgeManagerDetach(DodgeManager& manager, DodgeLifecycleEnv& env);  //1083dc0, Component vf3
//Required services of the four delegates installed by10839d0; no synthetic Actor or registry.
struct DodgeMessageEnv {
  virtual ~DodgeMessageEnv() = default;
  virtual bool Parameter(std::span<uint8_t> message, uint32_t kind, uint32_t name, uint32_t& out) = 0;  //3426610
  virtual uint32_t ResolveParameter(uint32_t value) = 0;  //3742d10(a34eca0,&out,value), native low word
  virtual bool AddAttacker(DodgeManager& manager, uint32_t actor, std::span<uint8_t> message) = 0;  //1085e30
  virtual uint8_t* FindActor(uint32_t id) = 0;  //28a8970, canonical actual registry
  virtual uint8_t* FindComponent(uint8_t* list, uint32_t classInfoRva, bool indexed) = 0;  //29bd860/29bea20
  virtual uint64_t ReactionHandle(uint8_t* component) = 0;  //3ef650(component,&out), actual raw8-byte result
  virtual uint32_t ActorId(DodgeManager& manager) = 0;  //29ba730, reread actual Actor
  virtual void CreateComponent(uint8_t* actor, uint32_t classInfoRva, std::span<const uint8_t, 0x10> prius) = 0;  //28a42c0
  virtual void ResetTargets(DodgeManager& manager) = 0;  //1089ba0, called before reading message/count
  virtual void SetRecoveryMode(DodgeManager& manager, uint8_t mode) = 0;  //108a940(manager,0)
};
//Only1087ee0/1087cc0/1087e20/1087da0 are accepted; each preserves native conditional message reads.
void DodgeManagerMessage(DodgeManager& manager, uint32_t routineRva, std::span<uint8_t> message, DodgeMessageEnv& env);
struct DodgeManagerEnv {
  virtual ~DodgeManagerEnv() = default;
  virtual void ClearDebugValue() = 0;  // 2db0240(9f97420,10,0)
  virtual float RecoveryCap() = 0;  // 107db10(settings)+b4
  virtual bool HasFx() = 0;  // cache+340
  virtual void StopFx(uint32_t hash) = 0;  // 3294980(component,hash)
  virtual uint32_t ActorId() = 0;  // 29ba730(manager)->first word
  virtual void SendEvent(uint32_t hash, uint32_t actor) = 0;  // 2a3eea0(bb51c20,hash,actor,&actor,1,others0)
  virtual Vec3 TargetDirection(std::span<const uint8_t> target, const Vec3& dir, float scale) = 0;  // 1085330
};
void DodgeManagerContinue(DodgeManager& manager, double now, DodgeManagerEnv& env);
Vec3 DodgeManagerDirectionHint(const DodgeManager& manager);
Vec3 DodgeManagerDirection(const DodgeManager& manager, const Vec3& dir, DodgeManagerEnv& env);

struct DodgeStartConfig {
  float airDodgeCooldown;  // HeroDodgeConfig+50
  float counterDamageImmunityTime;  // +b0
  float persistTimes[5];  // +c8 default standard/good/melee/under slam/jump off target
};
struct DodgeManagerConfig {
  DodgeStartConfig start;
  float recoveryCap;  // HeroDodgeConfig+b4 MaxDodgeEndDamageImmunityTime
};
// Numeric fields consumed by Start/Continue: HeroDodgeConfig defaults1f1e2f0 and PersistTimes1f1ef30.
DodgeManagerConfig DodgeManagerConfigDefaults();
struct DodgeStartDecision {
  uint32_t mode;
  uint8_t flags[6];  // native1088a70's10-byte output; Start reads+4/+5/+6/+8/+9
};
// HeroDodgeAttackerEvent235dc60: nested DDLVector3 at138; target/type/result at168/16c/170.
struct DodgeReactionEvent {
  alignas(8) uint8_t b[0x178];
};
struct DodgeReactionEnv {
  virtual ~DodgeReactionEnv() = default;
  virtual void ConstructEvent(DodgeReactionEvent& event) = 0;  //235dc60
  virtual void ResetEvent(DodgeReactionEvent& event) = 0;  //2365a00
  virtual const void* Settings() = 0;  //107db10(cache+80)
  virtual uint32_t React(uint32_t index, const void* settings, DodgeReactionEvent& event,
                         DodgeStartDecision* out) = 0;  //1088650; may change manager/decision/event
  virtual bool CounterBlocked() = 0;  //cache+220 exists and its90 bit0
  virtual uint32_t ActorId() = 0;  //29ba730(manager)
  virtual void SendEvent(const DodgeReactionEvent& event, uint32_t actor) = 0;  //29ba890
  virtual void ClearEventFields(DodgeReactionEvent& event) = 0;  //2363190
  virtual void DestroyEvent(DodgeReactionEvent& event) = 0;  //235e510
};
//1088a70; preserves incoming decision flags, supports null output, rereads live target count/type.
void DodgeManagerDecision(DodgeManager& manager, uint32_t target, DodgeStartDecision* out,
                          DodgeReactionEnv& env);
struct DodgeStartEnv : DodgeManagerEnv {
  virtual const DodgeStartConfig& StartConfig() = 0;  // 107db10(settings)
  virtual void ClearWamFlags(uint32_t flags) = 0;  // fbb030, HeroWAMUser b216130+ec
  virtual void SetWamFlags(uint32_t flags) = 0;  // fb8ca0
  virtual DodgeStartDecision Decision(uint32_t target) = 0;  // 1088a70
  virtual Vec3 ActorForward() = 0;  // actor's transform row2, identity when absent
  virtual void NotifyDirection(uint32_t target, const Vec3& dir, uint32_t type, uint32_t mode) = 0;  //103a810
  virtual void DamageImmunity(uint32_t target, uint32_t flags, float duration) = 0;  //108a410
  virtual float ActorRecoveryTime() = 0;  //3256ed0(actor,a1d4a502,0)
  virtual void SetRecoveryMode(uint8_t mode) = 0;  //108a940
  virtual const void* ResolveTarget(uint32_t target) = 0;  //28a8970
  virtual void NotifyTarget(uint32_t kind, const void* target) = 0;  //145a610(actor,25/26,target)
  virtual bool HasSelector() = 0;  //cache+78
  virtual int32_t SelectorMode() = 0;  //1069280
  virtual bool FindCooldown() = 0;  //actor component c205e40
  virtual bool HasCooldown(uint32_t hash) = 0;  //33834b0
  virtual void RemoveCooldown(uint32_t hash) = 0;  //3383ae0
  virtual void SetCooldown(const char* name, uint32_t hash, float duration) = 0;  //3383690
};
void DodgeManagerStart(DodgeManager& manager, double now, uint32_t type, uint32_t target,
                       const Vec3* dir, bool allowCounterImmunity, DodgeStartEnv& env);
// 0x108ac10: a pending recovery (+0x1d97 bit 6) takes the actor's recovery time into +0x1cfc (not >= 0: recovery
// mode 0) and clears the bit.
void DodgeManagerChain(DodgeManager& manager, DodgeStartEnv& env);
// HeroStateJump vf37 0x12de090 (HeroStateJump_DodgeStart) with `type` its vf39's dodge type (0: nothing): an idle
// manager (+0x1d30 0) starts it, HeroDodgeManager_Start(type, 0, dir = processor +0x430, 1); a busy one chains
// (0x108ac10).
void JumpProcDodgeStart(DodgeManager& manager, double now, uint32_t type, const Vec3& dir, DodgeStartEnv& env);
// The current hero state class (.data 0xb223c48, written by HTM vf12 0x1102720) as the update's IsA tests see it.
struct DodgeCooldownState {
  bool fall;   // IsA HeroStateFall 0xb244ea0
  bool melee;  // IsA HeroStateMeleeAir 0xb23ada0 or HeroStateMeleeTweakSync 0xb23c3e0
  bool swing;  // IsA HeroStateSwing 0xb24b740
};
// The air dodge cooldown block of the manager update 0x108dde0 (0x108de35..0x108df63; batch 0x1083f40, dt = batch dt
// x component +0x18): +0x1cf4 and +0x1cf8 count down by dt (to 0 at most dt); unless the active dodge +0x1d30 is 9,
// both are cleared outside Fall and the melee states, in Swing only once +0x1cf8 is below 0.0001.
void DodgeManagerCooldown(DodgeManager& manager, float dt, const DodgeCooldownState& state);
// The counter recovery block of the manager update 0x108dde0 (after the persist window's block, +0x1ce8): while +0x1cfc (Start's or the chain's recovery
// time: the dodge clip's HeroDodgeTimeScaleStartEvent) is not below 0, the hero graph's layer 0 time at or past it starts the recovery time scale
// 0x108a940(manager, +0x1d98 bit 0), clears that bit and puts +0x1cfc back to -1.
struct DodgeRecoveryEnv {
  virtual ~DodgeRecoveryEnv() = default;
  virtual float GraphTime() = 0;                   // 0x28cc750([manager+0x48]+0x50, 0)
  virtual void SetRecoveryMode(uint8_t mode) = 0;  // 0x108a940(manager, mode)
};
void DodgeManagerRecovery(DodgeManager& manager, DodgeRecoveryEnv& env);
}  // namespace msm2::state
