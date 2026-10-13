// The hit of a web shot: ShotWebShooter vf48 0x1692700 (called by BasicBullet vf27 0x36076c0 for the "Collision" / "Land" messages) and the damage
// tier pick 0x364b010. Recon: docs/re/web-shooter.md, notes in docs/log/claude-webshooter.md. RVAs are image-relative.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::shot {

// ShotActionDamage (vtable 0x53602e0, 0xf0 bytes, the shot's +0x170): the fields the hit, the event build and the action refresh read and write
// (DamageEvent fields: docs/re/web-shooter.md "The damage packet").
#pragma pack(push, 1)
struct DamageTier {
  uint32_t a;          // +0x70 + 12 i copied to +0x1c
  uint32_t b;          // +0x74 + 12 i copied to +0x20
  float distance;      // +0x78 + 12 i: the travelled distance from which the tier applies
};
struct DamageAction {
  void** vtable;       // +0x00: slot 1 (+8) is vf1 0x364aa20 (the build), slot 2 (+0x10) vf2 0x364a600 (the apply), slot 3 (+0x18) vf3 0x364ae00 (the post)
  uint32_t flags;      // +0x08 DamageFlags -> the event's RequestFlags; bit 0x80 lets a non-player damager through
  uint32_t requestId;  // +0x0c -> the event's RequestId
  float f10;           // +0x10 damage
  uint32_t type;       // +0x14 DamageType -> the event's Type (22 kWebImpact)
  uint32_t f18;        // +0x18 status type (0x15 set by ShotWebShooter vf0; 0x2d for a headshot; -1: use the damage type)
  uint32_t f1c;        // +0x1c knockback level (the tier's a)
  float f20;           // +0x20 knockback amount (the tier's b); the third amount the damage tuner adjusts
  float f24;           // +0x24 status amount (100.0 for a headshot)
  float statusDuration;     // +0x28 -> the status entry's third field
  float statusActionCount;  // +0x2c -> the status entry's fourth field when >= 0
  float headshotMod;   // +0x30 the amount's factor when the weak spot is hit
  float damageScale;   // +0x34 the event amount's factor
  float statusScale;   // +0x38 the status amount's factor
  uint8_t pad3c[0x40 - 0x3c];
  float f40;           // +0x40 impulse
  float ignoreDuration;     // +0x44 -> the event's IgnoreDuration when above 1e-4
  float kinetic;       // +0x48 KineticMultiplier (-1: not set)
  uint8_t b4c;         // +0x4c refreshed from the shot (+0x134)
  uint8_t pad4d[3];
  uint32_t damager;    // +0x50 the shooter's handle, refreshed from the shot
  float impactVelocity;     // +0x54 the shot's speed, refreshed
  uint32_t hash58;     // +0x58 DamageHash (the event's when non-zero)
  uint32_t f5c;        // +0x5c refreshed from the shot (+0x10c); template field 0xd91c3262 when non-zero
  uint32_t f60;        // +0x60 refreshed from the shot (+0x68); template field 0xa207283 when non-zero
  uint32_t hash64;     // +0x64 the weapon's setup hash (its +0x5b8), the DamageHash when +0x58 is 0
  uint32_t weaponName; // +0x68 -> the event's WeaponNameHash
  uint16_t weaponId;   // +0x6c the weapon's id (its +0x5bc) -> the event's Weapon
  uint8_t macroType;   // +0x6e the weapon's vf +0x78 -> the event's WeaponMacroType
  uint8_t pad6f;
  DamageTier tiers[3]; // +0x70 .. +0x94
  uint8_t pad94[0xa0 - 0x94];
  uint32_t tierCount;  // +0xa0
  uint8_t pada4[0xa8 - 0xa4];
  uint8_t templates[0xd8 - 0xa8];  // +0xa8 the template field list (0x39eef20 elements)
  uint32_t templateCount;          // +0xd8
  uint8_t padDc[0xe8 - 0xdc];
  float postDamage;    // +0xe8 the post call's damage when it is >= 0
  uint8_t padEc[0xf0 - 0xec];
};
#pragma pack(pop)
static_assert(offsetof(DamageAction, f18) == 0x18 && offsetof(DamageAction, f40) == 0x40 && offsetof(DamageAction, tiers) == 0x70 &&
              offsetof(DamageAction, tierCount) == 0xa0 && offsetof(DamageAction, damager) == 0x50 && offsetof(DamageAction, hash64) == 0x64 && offsetof(DamageAction, weaponId) == 0x6c &&
              offsetof(DamageAction, templateCount) == 0xd8 && offsetof(DamageAction, postDamage) == 0xe8 && sizeof(DamageAction) == 0xf0);

// 0x364b010(action, distance): the tier with the largest threshold not above the travelled distance sets +0x1c / +0x20 (no tiers: nothing changes).
void SelectDamageTier(DamageAction& a, float distance);

// The shot object (ShotWebShooter < BasicBullet < SimpleShot < ShotBase): the fields the hit reads.
#pragma pack(push, 1)
struct HitShot {
  uint8_t pad0[0x10];
  const uint8_t* actor;       // +0x10 the shot's own actor ([actor] = its physics object, +8 / +0xc its handle)
  uint8_t pad1[0x50 - 0x18];
  uint32_t motion;            // +0x50 handle of the shot's motion component (its vf +0x78 gives the velocity)
  uint32_t pad54;
  uint32_t weapon;            // +0x58 handle of the WeaponWebShooter that fired it
  uint32_t pad5c;
  uint32_t owner;             // +0x60 handle of the shooter's actor
  uint32_t pad64;
  uint32_t f68;               // +0x68 -> the action's +0x60
  uint32_t weaponActor;       // +0x6c handle of the weapon's actor (the damage tuner and the WeaponBase component sit on it)
  uint8_t pad70[0x10c - 0x70];
  uint32_t f10c;              // +0x10c -> the action's +0x5c
  uint8_t pad110[0x134 - 0x110];
  uint8_t b134;               // +0x134 -> the action's +0x4c
  uint8_t pad135[0x170 - 0x135];
  DamageAction* action;       // +0x170 ShotActionDamage
  uint8_t onlyDestroyOnTarget;  // +0x178 bit 0: OnlyDestroyOnTarget
  uint8_t pad3[0x180 - 0x179];
  DamageAction* action2;      // +0x180 a second action, run after the first (null for the web shot)
  float attackDelay;          // +0x188 ShotWebShooterPrius AttackDelay
  uint8_t flags;              // +0x18c bit 1 DoHeadshotReacts, bit 2 AlertEnemies, bit 3 HitPassiveIsQuiet, bit 5 "target is a bot", bit 0 / 4 set elsewhere
};
#pragma pack(pop)
static_assert(offsetof(HitShot, actor) == 0x10 && offsetof(HitShot, owner) == 0x60 && offsetof(HitShot, weaponActor) == 0x6c && offsetof(HitShot, f10c) == 0x10c &&
              offsetof(HitShot, b134) == 0x134 && offsetof(HitShot, action) == 0x170 && offsetof(HitShot, action2) == 0x180 &&
              offsetof(HitShot, attackDelay) == 0x188 && offsetof(HitShot, flags) == 0x18c);

// Message hashes of the "Collision" message (types 0xd930bcb2 / 0x98901568) and of the damage template fields the hit sets.
constexpr uint32_t kFieldDistance = 0x866571f;      // f32: the travelled distance (damage tier)
constexpr uint32_t kFieldTarget = 0x21eb297b;       // 8-byte entity handle of the hit actor
constexpr uint32_t kFieldJointIndex = 0x7ead9064;   // i32 "JointIndex" (-1 none)
constexpr uint32_t kFieldHitNormal = 0xc3272bc7;    // vec3 "HitNormal"
constexpr uint32_t kTemplateHeadshot = 0x216ac58e;  // byte: set on the damage template for a headshot
constexpr uint32_t kTemplateQuietAttack = 0x5e8211fa;  // byte: kDamageDataQuietAttack on a passive target
constexpr uint32_t kBlackboardAttackDelay = 0x94edad0f;  // the "Attack Delay" personal cooldown
constexpr uint32_t kFieldHitVelocity = 0xae7d41bf;  // vec3 "HitVelocity"
constexpr uint32_t kFieldHitPosition = 0x568973e3;  // vec3 "HitPosition"
// Messages the shot handles: "Collision", "Land", "Bounce" (0xbc44ba3e) and 0x147079e0.
constexpr uint32_t kMsgCollision = 0xd930bcb2, kMsgLand = 0x98901568, kMsgBounce = 0xbc44ba3e, kMsgSurface = 0x147079e0;
constexpr uint32_t kEventAlertEnemies = 0x90420494;  // GadgetAlertEnemiesEvent

// Component classes by .data RVA (the ClassInfo the lookup compares; names from data/re/classinfo.tsv).
enum ClassId : uint32_t {
  kClsInvestigateStimulus = 0xadf8f90,  // +0x68 bit 0 (ComponentFlag) set: the hit only raises the stimulus and the action is skipped while its amounts are ~0
  kClsVenomBossBot = 0xae64540,         // present: the shot is flagged +0x20 (it hit a Venom boss)
  kClsTargetData = 0xc24ffc0,           // the target's hit zones (the headshot test) / "is a target"
  kClsHeroLocal = 0xb1eff90,            // the shooter's hero component: [+0x108] -> [+0x78] -> its state kind (4 = web shooter out)
  kClsWebbedTracker = 0xb87d740,        // StatusEffectTrackerWebbed: +0x54 web amount, +0x58 its limit; the hit sets +0x439 above a ratio of 0.65
  kClsCooldown = 0xc205e40,             // CooldownComponent: the "Attack Delay" personal cooldown
  kClsAwareness = 0xc1e5a70,            // AwarenessBase: 0x329f0b0 == 0 is "passive" (HitPassiveIsQuiet)
  kClsBot = 0xad6ec60,                  // "Bot": the target is an enemy bot
  kClsWebShooterSplashZonePerk = 0xb6b9900,  // the shooter's perk: RegisterHit 0x159f8a0 counts hits and raises WebShooterSplashZoneEvent
  kClsBreakable = 0xc1fdb30,            // BreakableComponent: hitting one ends the shot (flag +1)
  kClsKickable = 0xc225640,             // KickableComponent: the target is kicked along the reversed HitNormal
  kClsValidKickableAlert = 0xadf92a0    // the component the kick adds to the target (0x28a42c0)
};

// The "Attack Delay" entry the hit writes into the target's CooldownComponent (0x3383690): the name, its hash and the value.
struct BlackboardFloat {
  const char* name;
  uint32_t hash;
  float value;
};

// The calls both hit entry points make: reads of the "Collision" message, entity and component lookups. Pointers are MSM2's objects (opaque unless stated).
struct ActorEnv {
  virtual ~ActorEnv() = default;
  virtual const uint8_t* FindField(uint32_t hash) = 0;                    // 0x3093b20([[msg] + 0x10], hash): the field's slot byte, null when absent
  virtual bool ReadField(uint8_t slot, void* out, uint32_t size) = 0;     // 0x35051c0(msg, slot, out, size): copies the field when present
  virtual const uint8_t* ResolveEntity(const uint64_t* handle) = 0;       // EntityHandle_Resolve 0x34d2d20
  virtual void* FindComponentTable(const uint8_t* actorPlus80, uint32_t cls) = 0;  // 0x29bd860, used when the actor's u16 +0x88 is above 0
  virtual void* FindComponentList(const uint8_t* actorPlus58, uint32_t cls) = 0;   // 0x29bea20
  virtual bool ComponentFlag(void* comp, uint8_t arg) = 0;                // 0x6e82d0
  virtual const uint8_t* ResolveActor32(const uint32_t* handle) = 0;      // 0x28a8970
};

// Every MSM2 call of the hit (vf48), in the order it makes them.
struct HitEnv : ActorEnv {
  virtual const uint8_t* JointRecord(const uint8_t* skeleton, int32_t joint) = 0;  // 0x2afca60: 16-byte records, +8 the joint id
  virtual uint8_t HitZoneIndex(void* comp, uint32_t jointId) = 0;         // 0x36a8880
  virtual const uint8_t* HitZone(void* comp, uint8_t index, bool checkValid) = 0;  // 0x36a8730: 0xb8-byte records, +0xae the headshot flag
  virtual void SetTemplateField(HitShot& shot, uint32_t hash, const void* data, uint32_t size) = 0;  // 0x3607a30 -> 0x426030(action + 0xa8, ...)
  virtual const uint8_t* ShotLookup(const uint32_t* handle) = 0;          // 0x29bd7b0: the weapon object
  virtual uint32_t ShooterWeaponKind(const uint8_t* weaponState) = 0;     // 0x1069280([[comp + 0x108] + 0x78]) (4 = the web shooter is out)
  virtual float BlackboardGet(void* comp, uint32_t hash) = 0;             // 0x33832e0 (CooldownComponent: the current value)
  virtual void BlackboardSet(void* comp, const BlackboardFloat* entry) = 0;  // 0x3383690
  virtual uint32_t PassiveQuery(void* comp) = 0;                          // 0x329f0b0 (0 = passive)
  virtual uint32_t WeaponType(const uint8_t* weapon) = 0;                 // weapon vf +0x210 (0xd3d7fd29 = web shooter)
  virtual const Vec3* ShotPosition(HitShot& shot) = 0;                    // Driver_ActorPosition 0x29ba760
  virtual void RegisterHit(void* comp, uint32_t target, uint32_t shot, const Vec3* position, const Vec3* direction, uint16_t slot) = 0;  // 0x159f8a0
  virtual void Apply(DamageAction* action, HitShot& shot, void* msg) = 0;  // action vf2 (+0x10) 0x364a600
};

// ShotWebShooter::vf27 0x1691d40: the shot's message dispatcher. For "Collision", "Land" and 0x147079e0 it first reacts to the hit actor, then (always) hands
// the message to BasicBullet::vf27 0x36076c0 and destroys the shot when flag bit 0 is set and the shot's actor does not have its +0x10 bit 10.
struct MessageEnv : ActorEnv {
  virtual void NotifyShooter(const uint8_t* target, const uint8_t* shooter) = 0;     // 0x62a030(target, shooter)
  virtual uint8_t* AddComponent(const uint8_t* actor, uint32_t cls) = 0;             // 0x28a42c0(actor, cls, 0): +0x48 is set to the shooter handle
  virtual void ApplyImpulse(uint32_t body, const Vec3* position, const Vec3* impulse) = 0;  // 0x2c0cbb0(world + 0x1ead8, body, position, impulse, 1.0, 0)
  virtual uint8_t* PostEvent(uint32_t hash, uint32_t senderHandle) = 0;              // 0x2a3eea0(bus 0xbb51c20, hash, sender, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0): the event
  virtual void BasicBulletMessage(HitShot& shot, uint32_t hash, void* msg) = 0;      // BasicBullet::vf27 0x36076c0
  virtual void DestroyShot(HitShot& shot) = 0;                                       // shot vf15 (+0x78)
};
void ShotWebShooterMessage(HitShot& shot, uint32_t hash, void* msg, MessageEnv& env);

// BasicBullet::vf27 0x36076c0: "Collision" / "Land" run the hit (vf48) and the landing (vf29) and destroy the shot unless it only dies on a target that has no
// kClsTargetData component; "Bounce" and 0x147079e0 run both and stay; anything else goes to SimpleShot::vf27 0x36152c0.
struct BulletEnv : ActorEnv {
  virtual void Hit(HitShot& shot, void* msg) = 0;                                    // shot vf48 (+0x180)
  virtual void Landed(HitShot& shot, void* msg) = 0;                                 // shot vf29 (+0xe8)
  virtual void DestroyShot(HitShot& shot) = 0;                                       // shot vf15 (+0x78)
  virtual void SimpleShotMessage(HitShot& shot, uint32_t hash, void* msg) = 0;       // SimpleShot::vf27 0x36152c0
};
void BasicBulletMessage(HitShot& shot, uint32_t hash, void* msg, BulletEnv& env);

// ShotWebShooter::vf48 0x1692700(shot, msg): the hit's own work (the damage / status messages are built by the actions' vf2).
void ShotWebShooterHit(HitShot& shot, void* msg, HitEnv& env);

}  // namespace msm2::shot
