// The damage packet of a web shot: ShotActionDamage vf2 0x364a600 (decodes the "Collision" message), vf1 0x364aa20 (queues and fills a DamageEvent), the event
// fill 0x364b440, the status entry 0x3426110 and the action refresh 0x364b750 / 0x364b230. Recon: docs/re/web-shooter.md, notes in docs/log/claude-webshooter.md.
// RVAs are image-relative. The action and the shot are the structs of msm2/shot_hit.h.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/shot_hit.h"

namespace msm2::shot {

// DamageEvent (0x4d0 bytes; DamageEventBase fields from data/re/reflect.tsv). Fields carry two dirty masks (+8 and +0x18) whose bit n is "field n was set".
struct DamageEvent {
  alignas(16) uint8_t b[0x4d0];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t {
    kMask = 0x8, kMask2 = 0x18,
    kSender = 0x2c,           // u32 the shot's actor handle
    kDamager = 0x138,         // u32 handle of the actor issuing the damage
    kType = 0x13c,            // u32 DamageType (8d7e44cf: 22 kWebImpact, 45 kWebFace)
    kAmount = 0x144,          // f32
    kKnockback = 0x150,       // u32 KnockbackLevel (6a957450: 1 kTwitch, 10 kSuperFlyBack)
    kKnockbackAmount = 0x154, // f32
    kKinetic = 0x158,         // f32 KineticMultiplier
    kRequestFlags = 0x160,    // u32
    kIgnoreDuration = 0x164,  // f32
    kRequestId = 0x168,       // u32
    kStatusData = 0x170,      // the DamageStatusData array (0x38-byte entries: +0x28 type, +0x2c amount, +0x30 duration, +0x34 action count; masks at entry +8 / +0x18)
    kImpulse = 0x1c0,         // f32 ImpactImpulse
    kImpactVelocity = 0x1c4,  // f32
    kWeapon = 0x1c8,          // u16
    kDamageHash = 0x1cc,      // u32
    kWeaponNameHash = 0x1d0,  // u32
    kWeaponMacro = 0x1d4,     // u8
  };
  // Dirty-mask bits of the fields the build sets.
  enum : unsigned {
    kBitSender = 1, kBitDamager = 9, kBitType = 10, kBitAmount = 12, kBitKnockback = 15, kBitKnockbackAmount = 16, kBitKinetic = 17, kBitRequestFlags = 19,
    kBitIgnore = 20, kBitRequestId = 21, kBitImpulse = 24, kBitImpactVelocity = 25, kBitWeapon = 26, kBitDamageHash = 27, kBitWeaponName = 28, kBitMacro = 29,
  };
  void Mark(unsigned bit) {
    at<uint64_t>(kMask) |= uint64_t(1) << bit;
    at<uint64_t>(kMask2) |= uint64_t(1) << bit;
  }
};
static_assert(sizeof(DamageEvent) == 0x4d0);

// Template fields of a damage event (custom data by name hash), the head zone lookup and the extra amount a headshot adds.
constexpr uint32_t kTemplateRequestRef = 0xd91c3262;  // 4 bytes: the action's +0x5c when non-zero
constexpr uint32_t kTemplateAuxRef = 0x0a207283;      // 4 bytes: the action's +0x60 when non-zero
constexpr uint32_t kFieldFalloff = 0x9a97b7f1;        // f32 "FalloffFactor" (default 1)
constexpr uint32_t kFieldScaledFlag = 0x0caf3eed;     // u8: the falloff also scales the status amount
constexpr uint32_t kFieldTargetActor32 = 0x51261116;  // u32 "HitActor", the 32-bit form of the target
constexpr uint32_t kHeadHash = 0x37519912;            // crc32_name("head"): the exe computes it once into a thread-safe static (.data 0xc245f28) with 0x307b620
constexpr uint32_t kClsDamageTuner = 0xc25d1e0;       // DamageTunerBase: vf +0x50(target, amount, isDamage) the outgoing modifiers
constexpr uint32_t kClsWeaponBase = 0xc25c5e0;        // WeaponBase: +0x5b8 setup hash, +0x5bc id, vf +0x78 macro type
constexpr uint32_t kClsShotBase = 0xc241da0;          // ShotBase: the shot's own component, found from its actor

// 0x364b440(action, event, damage, status): the action's fields into a queued event.
// 0x3426110(event, type, amount, duration, actionCount): one status entry.
struct EventEnv {
  virtual ~EventEnv() = default;
  virtual uint32_t NewStatus(DamageEvent& e) = 0;                                  // 0x39ed4b0(event): a new entry in the StatusData array, its index
  virtual uint8_t* StatusEntry(DamageEvent& e, uint32_t index) = 0;                // 0x39eef80(event, index)
  virtual const uint8_t* TemplateAt(const DamageAction& a, uint32_t index) = 0;    // 0x39eef20(action + 0xa8, index): +0x28 name hash, +0x30 value, +0x38 size
  virtual const void* TemplateData(const uint8_t* entry) = 0;                      // 0x3098730(entry + 0x30)
  virtual void SetTemplate(DamageEvent& e, uint32_t hash, const void* data, uint32_t size) = 0;  // 0x3425e70
};
void AddStatusEntry(DamageEvent& e, int32_t type, float amount, float duration, float actionCount, EventEnv& env);
void BuildEvent(const DamageAction& a, DamageEvent& e, float damage, float status, EventEnv& env);

// Everything vf1 asks of MSM2, in the order it asks.
struct BuildEnv : ActorEnv, EventEnv {
  // 0x364b750 / 0x364b230 (the refresh from the shot)
  virtual const uint8_t* LookupComponent(const uint32_t* handle) = 0;              // 0x29bd7b0: a component by handle (the shot's motion)
  virtual const Vec3* ComponentVelocity(const uint8_t* comp) = 0;                  // comp vf +0x78(comp, &tmp)
  virtual uint8_t WeaponMacroType(const uint8_t* weapon) = 0;                      // weapon component vf +0x78
  // vf1
  virtual bool DamagerIsPlayer(const uint8_t* damager) = 0;                        // 0x28a5b60
  virtual float TunerModify(void* tuner, const uint8_t* target, float amount, bool isDamage) = 0;  // tuner vf +0x50
  virtual DamageEvent* QueueWithJoint(uint32_t target, const Vec3* direction, const Vec3* position, const Vec3* normal, int32_t joint) = 0;  // 0x34098f0(queue 0xa053210)
  virtual DamageEvent* QueueWithPosition(uint32_t target, const Vec3* direction, const Vec3* position, const Vec3* normal) = 0;            // 0x3409830
  virtual DamageEvent* QueueBare(uint32_t target) = 0;                                                                                      // 0x34097e0
  virtual void* FindWeakspot(DamageEvent& e, uint32_t target, uint32_t nameHash) = 0;   // 0x342b650(event, &target, Weakspot class 0xc219d70, hash, true)
  virtual const uint8_t* JointRecord(const uint8_t* skeleton, int32_t joint) = 0;       // 0x2afca60: 16-byte records, +8 the joint id
  virtual bool WeakspotHit(void* weakspot, const Vec3* position, uint32_t jointId) = 0; // weakspot vf +0x88
  virtual void Post(DamageAction& a, HitShot& shot, const uint8_t* target, const Vec3* position, float damage, float status) = 0;  // action vf3 0x364ae00
};

// 0x364b750(action, shot): copies the shot's and the weapon's identity into the action (false for a null shot, which vf1 never passes).
bool RefreshAction(DamageAction& a, HitShot* shot, BuildEnv& env);
// vf1 0x364aa20(action, shot, target actor, position, normal, direction, joint, falloff, scaled): queues the event for the target and fills it (a null target only runs the post call).
void ShotActionBuild(DamageAction& a, HitShot& shot, const uint8_t* target, const Vec3* position, const Vec3* normal, const Vec3* direction, int32_t joint, float falloff,
                     bool scaled, BuildEnv& env);

// vf2 0x364a600(action, shot, message): reads the "Collision" message and calls vf1.
struct ApplyEnv : ActorEnv {
  virtual void Build(DamageAction& a, HitShot& shot, const uint8_t* target, const Vec3* position, const Vec3* normal, const Vec3* direction, int32_t joint, float falloff,
                     bool scaled) = 0;  // action vf1
};
void ShotActionApply(DamageAction& a, HitShot& shot, ApplyEnv& env);

}  // namespace msm2::shot
