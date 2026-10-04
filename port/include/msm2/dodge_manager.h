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
}  // namespace msm2::state
