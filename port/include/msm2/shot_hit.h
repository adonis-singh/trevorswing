// The hit of a web shot: ShotWebShooter vf48 0x1692700 (called by BasicBullet vf27 0x36076c0 for the "Collision" / "Land" messages) and the damage
// tier pick 0x364b010. Recon: docs/re/web-shooter.md, notes in docs/log/claude-webshooter.md. RVAs are image-relative.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::shot {

// ShotActionDamage (vtable 0x53602e0, 0xf0 bytes, the shot's +0x170): the fields the hit reads and writes.
#pragma pack(push, 1)
struct DamageTier {
  uint32_t a;          // +0x70 + 12 i copied to +0x1c
  uint32_t b;          // +0x74 + 12 i copied to +0x20
  float distance;      // +0x78 + 12 i: the travelled distance from which the tier applies
};
struct DamageAction {
  void** vtable;       // +0x00: slot 2 (+0x10) is vf2 0x364a600, the apply call
  uint8_t pad0[0x10 - 0x8];
  float f10;           // +0x10
  uint8_t pad1[0x18 - 0x14];
  uint32_t f18;        // +0x18 (0x15 set by ShotWebShooter vf0; 0x2d for a headshot)
  uint32_t f1c;        // +0x1c (the tier's a)
  float f20;           // +0x20 (the tier's b)
  float f24;           // +0x24 (100.0 for a headshot)
  uint8_t pad2[0x40 - 0x28];
  uint32_t f40;
  uint8_t pad3[0x70 - 0x44];
  DamageTier tiers[3]; // +0x70 .. +0x94
  uint8_t pad4[0xa0 - 0x94];
  uint32_t tierCount;  // +0xa0
};
#pragma pack(pop)
static_assert(offsetof(DamageAction, f18) == 0x18 && offsetof(DamageAction, f40) == 0x40 && offsetof(DamageAction, tiers) == 0x70 &&
              offsetof(DamageAction, tierCount) == 0xa0 && sizeof(DamageAction) == 0xa4);

// 0x364b010(action, distance): the tier with the largest threshold not above the travelled distance sets +0x1c / +0x20 (no tiers: nothing changes).
void SelectDamageTier(DamageAction& a, float distance);

// The shot object (ShotWebShooter < BasicBullet < SimpleShot < ShotBase): the fields the hit reads.
#pragma pack(push, 1)
struct HitShot {
  uint8_t pad0[0x10];
  const uint8_t* actor;       // +0x10 the shot's own actor ([actor] = its physics object, +8 / +0xc its handle)
  uint8_t pad1[0x58 - 0x18];
  uint32_t weapon;            // +0x58 handle of the WeaponWebShooter that fired it
  uint32_t pad5c;
  uint32_t owner;             // +0x60 handle of the shooter's actor
  uint8_t pad2[0x170 - 0x64];
  DamageAction* action;       // +0x170 ShotActionDamage
  uint8_t pad3[0x180 - 0x178];
  DamageAction* action2;      // +0x180 a second action, run after the first (null for the web shot)
  uint8_t pad4[0x188 - 0x188];
  float attackDelay;          // +0x188 ShotWebShooterPrius AttackDelay
  uint8_t flags;              // +0x18c bit 1 DoHeadshotReacts, bit 2 AlertEnemies, bit 3 HitPassiveIsQuiet, bit 5 "target is a bot", bit 0 / 4 set elsewhere
};
#pragma pack(pop)
static_assert(offsetof(HitShot, actor) == 0x10 && offsetof(HitShot, owner) == 0x60 && offsetof(HitShot, action) == 0x170 &&
              offsetof(HitShot, action2) == 0x180 && offsetof(HitShot, attackDelay) == 0x188 && offsetof(HitShot, flags) == 0x18c);

// Message hashes of the "Collision" message (types 0xd930bcb2 / 0x98901568) and of the damage template fields the hit sets.
constexpr uint32_t kFieldDistance = 0x866571f;      // f32: the travelled distance (damage tier)
constexpr uint32_t kFieldTarget = 0x21eb297b;       // 8-byte entity handle of the hit actor
constexpr uint32_t kFieldJointIndex = 0x7ead9064;   // i32 "JointIndex" (-1 none)
constexpr uint32_t kFieldHitNormal = 0xc3272bc7;    // vec3 "HitNormal"
constexpr uint32_t kTemplateHeadshot = 0x216ac58e;  // byte: set on the damage template for a headshot
constexpr uint32_t kTemplateQuietAttack = 0x5e8211fa;  // byte: kDamageDataQuietAttack on a passive target
constexpr uint32_t kBlackboardAttackDelay = 0x94edad0f;  // the "Attack Delay" personal cooldown

// Component classes by .data RVA (the ClassInfo the lookup compares).
enum ClassId : uint32_t {
  kClsHitCheck = 0xadf8f90,      // a component whose +0x68 bit 0 (ComponentFlag) makes the hit ignore the tier
  kClsBotMarker = 0xae64540,     // present on a bot: the shot is flagged +0x20
  kClsHeadshotMap = 0xc24ffc0,   // joint -> hit-zone slots (the headshot test)
  kClsShooterWeapons = 0xb1eff90,
  kClsDamageRatio = 0xb87d740,   // +0x54 / +0x58 (a ratio above 0.65 sets +0x439)
  kClsBlackboard = 0xc205e40,
  kClsPassive = 0xc1e5a70,
  kClsTargetHit = 0xad6ec60,
  kClsShooterHits = 0xb6b9900
};

// The "Attack Delay" blackboard entry the hit writes (0x3383690): the name, its hash and the value (0xc bytes after the name pointer).
struct BlackboardFloat {
  const char* name;
  uint32_t hash;
  float value;
};

// Every MSM2 call of the hit, in the order it makes them. Pointers are MSM2's objects (opaque unless stated).
struct HitEnv {
  virtual ~HitEnv() = default;
  virtual const uint8_t* FindField(uint32_t hash) = 0;                    // 0x3093b20([[msg] + 0x10], hash): the field's slot byte, null when absent
  virtual void ReadField(uint8_t slot, void* out, uint32_t size) = 0;     // 0x35051c0(msg, slot, out, size): copies the field when present
  virtual const uint8_t* ResolveEntity(const uint64_t* handle) = 0;       // EntityHandle_Resolve 0x34d2d20
  virtual void* FindComponentTable(const uint8_t* actorPlus80, uint32_t cls) = 0;  // 0x29bd860, used when the actor's u16 +0x88 is above 0
  virtual void* FindComponentList(const uint8_t* actorPlus58, uint32_t cls) = 0;   // 0x29bea20
  virtual bool ComponentFlag(void* comp, uint8_t arg) = 0;                // 0x6e82d0
  virtual const uint8_t* JointRecord(const uint8_t* skeleton, int32_t joint) = 0;  // 0x2afca60: 16-byte records, +8 the joint id
  virtual uint8_t HitZoneIndex(void* comp, uint32_t jointId) = 0;         // 0x36a8880
  virtual const uint8_t* HitZone(void* comp, uint8_t index, bool checkValid) = 0;  // 0x36a8730: 0xb8-byte records, +0xae the headshot flag
  virtual void SetTemplateField(HitShot& shot, uint32_t hash, const void* data, uint32_t size) = 0;  // 0x3607a30 -> 0x426030(action + 0xa8, ...)
  virtual const uint8_t* ResolveActor32(const uint32_t* handle) = 0;      // 0x28a8970
  virtual const uint8_t* ShotLookup(const uint32_t* handle) = 0;          // 0x29bd7b0: the weapon object
  virtual uint32_t ShooterWeaponKind(const uint8_t* weaponState) = 0;     // 0x1069280([[comp + 0x108] + 0x78]) (4 = the web shooter is out)
  virtual float BlackboardGet(void* comp, uint32_t hash) = 0;             // 0x33832e0
  virtual void BlackboardSet(void* comp, const BlackboardFloat* entry) = 0;  // 0x3383690
  virtual uint32_t PassiveQuery(void* comp) = 0;                          // 0x329f0b0 (0 = passive)
  virtual uint32_t WeaponType(const uint8_t* weapon) = 0;                 // weapon vf +0x210 (0xd3d7fd29 = web shooter)
  virtual const Vec3* ShotPosition(HitShot& shot) = 0;                    // Driver_ActorPosition 0x29ba760
  virtual void RegisterHit(void* comp, uint32_t target, uint32_t shot, const Vec3* position, const Vec3* direction, uint16_t slot) = 0;  // 0x159f8a0
  virtual void Apply(DamageAction* action, HitShot& shot, void* msg) = 0;  // action vf2 (+0x10) 0x364a600
};

// ShotWebShooter::vf48 0x1692700(shot, msg): the hit's own work (the damage / status messages are built by the actions' vf2).
void ShotWebShooterHit(HitShot& shot, void* msg, HitEnv& env);

}  // namespace msm2::shot
