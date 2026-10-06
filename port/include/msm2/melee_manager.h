// The hero's melee manager (HeroMeleeManager, ClassInfo 0xb221b40, [hero cache +0x178]): the WAM move start 0x10b87a0,
// the hit DeliverDamage 0x10b7ff0 and the DamagePacket the hero hands a target (0xfb8d00, the kill check 0xfbcc30, the
// damage modifier 0xf104c0). Notes: docs/re/melee-start.md. Every engine read and write outside these functions is a
// virtual of MeleeEnv; moves and action defs are their MSM2 byte images (the picker port's wam::WamMove layout).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "msm2/math.h"
#include "msm2/wam_user.h"

namespace msm2::melee {

template <class T> inline T Rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
// 0x3098730: a stored pointer word; negative values are offsets from the word's own address.
inline const uint8_t* SelfRel(const uint8_t* p) {
  int64_t v = Rd<int64_t>(p, 0);
  if (v < 0) v = int64_t(int32_t(v)) + int64_t(reinterpret_cast<uintptr_t>(p));
  return reinterpret_cast<const uint8_t*>(v);
}

// WAMSelectorTag bits of the move's +0xd0 (enum 0x2647efd).
enum : uint64_t {
  kActiveFinisher = 1ull << 0,
  kAirCombo = 1ull << 2,
  kComboEnder = 1ull << 3,
  kGroundCombo = 1ull << 4,
  kStealth = 1ull << 10,
  kSwingKick = 1ull << 11,
  kTraversalStrike = 1ull << 12,
  kWebStrike = 1ull << 13,
  kSymbioteBased = 1ull << 14,
  kSlottedAbility = 1ull << 15,
  kIronArmsBased = 1ull << 19,
  kTraversalStrikePerch = 1ull << 20,
  kRageBased = 1ull << 23,
  kMegaVenomBlast = 1ull << 26,
  kRageKillingBlow = 1ull << 32,
};

// The move image (0xfbe2c0's result, 0x1c0 bytes) and its WAMActionNodeDef (+0x90).
struct Move {
  const uint8_t* p;
  const uint8_t* def() const { return Rd<const uint8_t*>(p, 0x90); }
  const uint8_t* variety() const { return Rd<const uint8_t*>(p, 0x98); }  // the WAMAnimVarietyPlug picked
  uint32_t target(int i) const { return Rd<uint32_t>(p, 0x60 + 4 * size_t(i)); }  // +0x60 + 4 i (count may exceed 2)
  int32_t targetCount() const { return Rd<int32_t>(p, 0x68); }
  uint64_t fa0() const { return Rd<uint64_t>(p, 0xa0); }
  int32_t kind() const { return Rd<int32_t>(p, 0xac); }
  uint64_t selector() const { return Rd<uint64_t>(p, 0xd0); }
  uint32_t actionName() const { return Rd<uint32_t>(def(), 0x34); }  // ActionName's hash
  // WAMDamageProperties (0x80): the move's own copy +0x138 when +0x1b8 bit 2, else the def's +0x268.
  const uint8_t* damage() const { return (p[0x1b8] & 4) ? p + 0x138 : def() + 0x268; }
};
// WAMDamageProperties offsets (reflect type 0xda372161).
enum : size_t {
  kDpApplication = 0x28,  // DamageApplicationType object pointer
  kDpType = 0x40,         // Type (DamageType enum 0x8d7e44cf: kMelee 1 ...)
  kDpAmount = 0x44,       // DamageAmount
  kDpBossAmount = 0x48,   // BossDamageAmount
  kDpKnockback = 0x4c,    // KnockbackLevel (enum 0x6a957450: kNone 0, kTwitch, kStagger, kKnockback, kHeavyKnockback,
                          // kKnockdown, kFlyBack, kHeavyKnockdown, kAirborne, kPopUp, kSuperFlyBack 10)
  kDpKnockbackAmount = 0x50,
  kDpKillsTarget = 0x5c,
  kDpNoIgnore = 0x5d,
  kDpPreventDeath = 0x5e,
  kDpIsAirTargeter = 0x60,
  kDpAllowJustFrame = 0x64,
  kDpStatus = 0x68,       // DamageStatus array (self-relative pointer; count +0x70), DamageStatusData 0x38 each
};

// DamagePacket RequestFlags (enum 0x65d7dac2) the hero side writes.
enum : uint32_t {
  kKill = 0x100,
  kFriendlyKnockback = 0x4000,  // the init value
  kForceReact = 0x20000,
  kSpeculative26 = 0x4000000,   // Bit26: the kill check's request
  kModifier27 = 0x8000000,
  kModifier28 = 0x10000000,
  kModifier29 = 0x20000000,
  kPreventKill = 0x40000000,
};
// DamagePacket member bits (bit = the member's index in the reflected order; the packet keeps them at +0x08 and +0x18).
enum : uint64_t {
  kPkDamager = 1ull << 9,
  kPkType = 1ull << 10,
  kPkAmount = 1ull << 12,
  kPkKnockback = 1ull << 15,
  kPkKnockbackAmount = 1ull << 16,
  kPkRequestFlags = 1ull << 19,
  kPkRequestId = 1ull << 21,
  kPkStatusData = 1ull << 22,
  kPkDamageHash = 1ull << 27,
  kPkWeaponNameHash = 1ull << 28,
  kPkTarget = 1ull << 33,
};
// Custom data the hero adds (CustomDataArray +0x180).
enum : uint32_t {
  kCdMove = 0xf74cf9d6,          // u32 the move handle (the target reads it back, 0xbe09a0)
  kCdKind = 0x74356337,          // i32 the packet kind (2 for a hit)
  kCdStealth = 0x216ac58e,       // u8 1 for a kStealth move
  kCdPerchSync = 0x22130281,     // 0x20 bytes for a kStealth move with HeroStateType SyncedToPerch
  kCdUser68 = 0x96f689f2,        // 0x28 bytes of HeroWAMUser +0x68 when +0x68 is nonzero
  kCdNames = 0x2c9c65ac,         // u32 list: the action name and the modifier names (each once)
  kCdInstance = 0x56362500,      // CustomDamageInstanceID (InstanceID = the move handle), kept as its 4-byte word
  kCdSpeculative = 0x3b53413e,   // u32 written by the target's damage system on the kill check
};

// DamageStatusData (0x38): +0x28 StatusType, +0x2c StatusAmount, +0x30 StatusDuration, +0x34 StatusActionCount.
struct DamageStatus {
  int32_t type = 0;
  float amount = 0;
  uint32_t duration = 0;      // the float's bits, copied as a word
  float actionCount = -1.0f;  // 0x39ef810's init
  uint8_t set = 0;            // members written (1 type, 2 amount, 4 duration, 8 action count)
};
struct DamageCustom {
  uint32_t hash;
  std::vector<uint8_t> data;
};

// DamagePacket (reflect 0x298, ctor 0x39ec800 + init 0x39ef460): the fields the hero side writes, with the init values.
struct DamagePacket {
  uint64_t set = 0;                // member bits written after the init
  uint32_t damager = 0;            // +0x138 Damager: the hero's handle
  int32_t type = 0;                // +0x13c Type (kMelee 1)
  float amount = 0;                // +0x144 Amount
  int32_t knockback = 0;           // +0x150 Knockback level
  float knockbackAmount = 0;       // +0x154 KnockbackAmount
  uint32_t requestFlags = kFriendlyKnockback;  // +0x160 RequestFlags
  uint32_t requestId = 0;          // +0x168 RequestId: the move handle
  uint32_t damageHash = 0;         // +0x1cc DamageHash: the action name hash
  uint32_t weaponNameHash = 0;     // +0x1d0 WeaponNameHash
  uint32_t target = 0;             // +0x1e0 Target
  Vec3 hitDirection{}, hitPosition{}, hitNormal{};  // +0x1e8 / +0x218 / +0x248 (written by the kill check only)
  uint32_t responseFlags = 0;      // +0x288 ResponseFlags (the target's damage system writes them)
  std::vector<DamageStatus> status;  // +0x170 StatusData
  std::vector<DamageCustom> custom;  // +0x180 CustomDataArray

  // 0x3426110: one status (amount > 0.0001; type -1 / 0 take the packet's Type, which must then be neither).
  void AddStatus(float amount, int32_t type, uint32_t duration, float actionCount);
  // 0x3426200: AddStatus for each DamageStatusData of an array.
  void AddStatusList(const uint8_t* list, uint32_t count);
  // 0x3425e70: the entry of `hash` (added when missing) resized to `size`, then the bytes copied.
  void SetCustom(uint32_t hash, const void* data, uint32_t size);
  // 0x3426610: copies min(size, entry size) bytes; false without the entry.
  bool ReadCustom(uint32_t hash, void* out, uint32_t size) const;
  void AddName(uint32_t name);        // 0x3420840 (0: nothing)
  bool HasName(uint32_t name) const;  // 0x3420ba0
  DamageCustom* Find(uint32_t hash);
  const DamageCustom* Find(uint32_t hash) const;
};

// HeroCombatActionEvent (reflect 0x150, type 0x25d32fce), posted to the hero by 0x145a420.
struct CombatActionEvent {
  uint64_t set = 0;            // member bits: 9 CombatAction, 10 WAMActionData, 11 TargetData, 12 ActionName,
                               // 13 StealthType, 14 IsDuplicateFromMultiTargetAttack, 15 IsSlottedAbility, 17 IsDodge
  int32_t combatAction = 0;    // +0x138 (enum 0x93437cb0, 0x1459880)
  uint32_t move = 0;           // +0x13c WAMActionData
  uint32_t target = 0;         // +0x140 TargetData (0 without)
  uint32_t actionName = 0;     // +0x144
  uint32_t stealthType = 0;    // +0x148 (1 for kStealthAttack)
  uint8_t isDuplicate = 0;     // +0x14c
  uint8_t isSlottedAbility = 0;// +0x14d
  uint8_t isDodge = 0;         // +0x14f
};

// HeroMeleeManager: the fields 0x10b87a0 writes.
struct MeleeManager {
  uint8_t pad0[0x54];
  uint32_t comp54;         // +0x54 the component 0xfac120 starts (0x29bd7b0)
  uint32_t ability;        // +0x58 the slotted ability's component handle (kSlottedAbility)
  uint8_t pad5c[4];
  uint32_t animDamage;     // +0x60 0x10b6d60's component handle
  uint32_t webEvents;      // +0x64 the move's WebLineEventManager handle
  uint32_t comp68;         // +0x68 the component 0x10b81f0 ends (0xf1c880)
  int32_t f6c;             // +0x6c -1 from a start
  uint32_t targets[2];     // +0x70 the move's first targets
  int32_t targetCount;     // +0x78 min(count, 2) (kept when the move has none)
  uint8_t pad7c[0xfc - 0x7c];
  uint32_t ffc;            // +0xfc 0 from a start
  double targetTime;       // +0x100 the start time of the last move with targets
  double startTime;        // +0x108 game time (0xc10e6e0) at the start
  double endTime;          // +0x110 game time at the move's end (0x10b81f0)
  uint32_t move;           // +0x118 the current move handle
  uint8_t pad11c[0x138 - 0x11c];
  uint32_t comboTarget;    // +0x138 the first target of a kAirCombo + kComboEnder move
  float comboTime;         // +0x13c -1 then
  uint8_t flags;           // +0x140 bit 0 involved attack running, bits 1 / 2 cleared by a start, bit 3 react setup
                           //   done, bit 6 kSlottedAbility of the involved move, bit 7 its KillsTarget
  uint8_t pad141[0x150 - 0x141];
};
static_assert(offsetof(MeleeManager, comp54) == 0x54 && offsetof(MeleeManager, webEvents) == 0x64 &&
              offsetof(MeleeManager, targets) == 0x70 && offsetof(MeleeManager, ffc) == 0xfc &&
              offsetof(MeleeManager, startTime) == 0x108 && offsetof(MeleeManager, move) == 0x118 &&
              offsetof(MeleeManager, comboTarget) == 0x138 && offsetof(MeleeManager, flags) == 0x140);

// The no-transform position (0x378800's static, also 0x10b87a0's).
constexpr float kNoPosition = -1048576.0f;

// Everything outside the ported functions. Actors are the env's opaque ids (0 none; 0x28a8970 resolves a handle).
class MeleeEnv {
 public:
  virtual ~MeleeEnv() = default;
  // Globals and lookups.
  virtual const uint8_t* MoveOf(uint32_t handle) = 0;   // 0xfbe2c0 (the move image), null for a stale or 0 handle
  virtual uint64_t Actor(uint32_t handle) = 0;          // 0x28a8970
  virtual const uint8_t* Transform(uint64_t actor) = 0; // [actor]: the transform (rows +0x00..+0x3f, local point +0x40,
                                                        // scale +0x74), null without
  virtual uint64_t HeroActor() = 0;                     // the hero actor ([user+0x10], [mgr+0x10])
  virtual uint32_t HeroHandle() = 0;                    // the hero actor's handle (actor +8 / +0xc)
  virtual uint32_t ActorHandle(uint64_t actor) = 0;     // an actor's handle ((+8 & 0x7ff) << 20 | +0xc & 0xfffff)
  virtual double GameTime() = 0;                        // 0xc10e6e0
  virtual double Now() = 0;                             // 0xc10e6f8
  // Object pointers inside the graph's def images: their vf+0x40(type hash) IsA.
  virtual bool IsA(const void* object, uint32_t typeHash) = 0;

  // ---- the packet (0xfb8d00) ----
  virtual bool TargetIsBoss(uint64_t target) = 0;       // component 0xad6ec60's vf+0x328 == 10 (false without)
  virtual bool FinisherDamage(uint64_t target, float* amount) = 0;  // WAMFinisherStateTracker 0xb216a40: 0xfc4440
  virtual bool FinisherReady(uint64_t target) = 0;      // that tracker's 0xfc4570: !(+0x68 < 0); false without
  virtual bool CombatCameraOn(uint32_t target) = 0;     // 0x103a4d0(hero actor, target)
  virtual bool HasWeb78() = 0;                          // [cache+0x78] != 0
  virtual bool Web1069900() = 0;                        // 0x1069900([cache+0x78])
  virtual const float* AirDamagePerk() = 0;             // AirDamagePerk 0xb6aebf0: its value (0x156b3b0 multiplies)
  virtual bool StormBringer(uint32_t* value) = 0;       // BlueVenomStormBringerAbility 0xb218ed0: config +0x30
  virtual const float* EfficientPerk() = 0;             // EfficientPerk 0xb6b10f0: its value (0x1574d90 adds)
  // 0x29bd7b0(&handle) on HeroWAMUser +0x64: the damage modifier component (+0x60 / +0x64 / +0x68 / +0x6c), null.
  virtual const uint8_t* DamageModifier(uint32_t handle) = 0;
  virtual uint32_t DamageModifierName() = 0;            // global u32 0xb1f0f7c

  // ---- the kill check (0xfbcc30) ----
  virtual uint8_t Hero36a5f00() = 0;                    // 0x36a5f00(hero actor), the damage context's byte
  virtual void DamageOutgoing(DamagePacket& p, uint8_t ctx, uint64_t target) = 0;  // 0x3424ce0(p, ctx, target)
  virtual void DamageIncoming(DamagePacket& p, uint64_t target) = 0;               // 0x3424a70(p, target)

  // ---- the move start (0x10b87a0) and the hit (0x10b7ff0) ----
  virtual bool HasTrackingSense() = 0;                  // the hero's TrackingSenseComponent 0xb21c650
  virtual wamuser::HeroWAMUser& User() = 0;             // [cache+0x1f0]
  virtual float MoverContactTime() = 0;                 // [cache+0xf8] +0x6dc
  virtual void PickerStart(uint32_t move) = 0;          // 0xfca200([cache+0x208], move)
  virtual bool SlottedAbility(uint32_t move, uint32_t* handle) = 0;  // 0x10ee5b0([cache+0x180], move): its +0x1c
  virtual void SlottedAbilityStart(uint32_t move) = 0;  // 0xfffa40(that ability, move)
  virtual bool HasIronArms() = 0;                       // [cache+0x1d8]
  virtual void IronArmsStart() = 0;                     // 0x10b46e0([cache+0x1d8], 4, 1)
  virtual bool HasMegaVenomBlast() = 0;                 // [cache+0x1b8]
  virtual void MegaVenomBlastStart(uint32_t move) = 0;  // 0x1156de0([cache+0x1b8], move)
  virtual bool HasRage() = 0;                           // [cache+0x220]
  virtual void RageKillingBlowStart() = 0;              // 0x10d09c0([cache+0x220])
  virtual void Comp54Start(uint32_t move) = 0;          // 0xfac120(0x29bd7b0(mgr+0x54), move)
  virtual void CacheA8Vf50(uint32_t v) = 0;             // [cache+0xa8] vf+0x50(v)
  virtual void TrackingSenseAttack() = 0;               // 0x1013280(the TrackingSenseComponent)
  virtual void PostCombatAction(const CombatActionEvent& e) = 0;  // 0x2a3eea0(.., 0x25d32fce, hero, &hero, 1, ..)
  virtual void PostStealthTakedown(uint32_t target) = 0;          // HeroStealthTakedownEvent 0x8ff2409b to the hero
  // HeroTraversalStrikeTakedownEvent 0x40c30462 (no recipient): Orientation translation and TargetActor.
  virtual void PostTraversalStrikeTakedown(uint32_t target, const Vec3& position) = 0;
  virtual void UserMoveStarted(uint32_t move) = 0;      // 0xfba4f0(user, move) (wamuser::MoveStarted)
  // 0x10f87d0([cache+0x1a0], targets (the move's +0x60), [move+0x98]+0x14, notTraversalStrike, 0).
  virtual void StealthTakedownStart(const uint8_t* targets, uint32_t animClass, bool notTraversalStrike) = 0;
  virtual void InvolvedAttackStart() = 0;               // 0x10b96b0(mgr)
  virtual bool HasCombatTargets() = 0;                  // [cache+0x108]
  virtual bool CombatTargets105dcd0(uint64_t actor) = 0;  // 0x105dcd0([cache+0x108], actor)
  // SkirmishJobHost 0xadfaa00 on the actor, its +0x58 job, 0x29bd7b0(job+0x1c) and 0x700370 of it > 1.
  virtual bool SkirmishCrowded(uint64_t actor) = 0;
  virtual bool Hero8b5090() = 0;                        // 0x8b5090(hero actor)
  virtual void CombatCameraStart(uint32_t move, bool force) = 0;  // 0x103a570([cache+0x110], move, force)
  virtual bool ManagerVf30() = 0;                       // the manager's vf+0x30
  virtual void HudAttack(uint32_t actionName, uint32_t firstTarget) = 0;  // 0xaa1c30([cache+0x300], 0xb, name, target)
  virtual bool HasHitReact(uint64_t actor) = 0;         // HitReactGame 0xadf08f0
  virtual void SendHit(uint64_t actor, uint32_t damager, DamagePacket& p) = 0;  // 0x69bdc0(its HitReactGame, damager, p)
  virtual uint32_t CurrentAnim() = 0;                   // Handle_Get([cache+0x50]+0x70)
  virtual bool AnimAsset(uint32_t anim, uint32_t* id) = 0;  // 0x28b6720(0xba9da60, anim): its first word
  virtual uint32_t AnimDamageStart(uint32_t assetId) = 0;   // 0x10b6d60(mgr, id): the component's handle (+0x1c)
  // 0x28a42c0(hero, WebLineEventManager 0xb21e980, init {targets, min(count, 2), +0xf 1}): its handle (+0x1c).
  virtual uint32_t WebLineEvents(const uint32_t* targets, int32_t count) = 0;
  virtual void TimeScaleClear(uint32_t channel) = 0;    // 0x2daf240(0x9f97420, channel)
  virtual void TimeScaleReset(uint32_t channel) = 0;    // 0x2db0240(0x9f97420, channel, 0)
  virtual bool HasTimedStrikeTarget(uint64_t actor) = 0;  // TimedTraversalStrikeTarget 0xad997b0
  virtual void FinisherStat() = 0;                      // 0x3610490(0x18)
  virtual void ReactTank(uint32_t level) = 0;           // 0xee6940([cache+0x90], level)
  virtual void ReactTwitch(uint32_t name) = 0;          // [[cache+0x98]] +0x6c = name
  virtual void DisableReacts() = 0;                     // [cache+0x60] vf+0x50(1, 2, 0)
  virtual void ReactInvulnerable() = 0;                 // 0x34717c0([cache+0x90], 1, 0)
  virtual void ReactAbility(uint32_t actionName) = 0;   // 0xee69d0([cache+0x90], name)

  // ---- the hit window (0x10b85f0 / 0x10b8180) and the react undo 0x10b6a50 ----
  virtual void InvolvedAttackEnd() = 0;                 // 0x10b6b60(mgr) (+0x140 bit 0: an involved attack)
  // 0x10f83c0([cache+0x1a0], move targets, kept): the stealth takedown's end.
  virtual void StealthTakedownEnd(const uint8_t* targets, bool kept) = 0;
  virtual bool HasUser() = 0;                           // [cache+0x1f0]
  virtual void PickerHitStamp() = 0;                    // 0xfbaca0(user) -> 0xfca1d0([cache+0x208])
  virtual void Comp54End() = 0;                         // 0xfac110(0x29bd7b0(mgr+0x54)) -> 0xfac250
  virtual void UserFinisherHit() = 0;                   // 0xfba930([cache+0x1f0]) (a kActiveFinisher move)
  virtual bool RageHit() = 0;                           // [cache+0x220] and its +0x90 bit 0: then 0x10d0a70
  virtual void HudHitWindow() = 0;                      // [cache+0x300] vf+0x58(0xb, -1.0)
  virtual void ReactTankEnd(uint32_t level) = 0;        // 0xee5d60([cache+0x90], level): clears its bit +0x220
  virtual void EnableReacts() = 0;                      // [cache+0x60] vf+0x58(1, 2)
  virtual void ReactVulnerable() = 0;                   // 0x34717c0([cache+0x90], 0, 0)
  virtual void ReactAbilityEnd() = 0;                   // 0xee5df0([cache+0x90])
  // 0x29bd7b0(mgr+0x58) the slotted ability component with its +0x60 set: 0x10edb80 then vf+0x90, +0x60 = 0.
  virtual void SlottedAbilityHitEnd() = 0;

  // ---- the move's end 0x10b81f0 ----
  // 0x10395c0([cache+0x110]) and, when it answers, 0x9c86b0(it, {hero handle, 4, 0x101}): the combat camera's hold.
  virtual void CombatCameraHoldEnd() = 0;
  virtual void UserMoveEnd() = 0;                       // 0xfbabf0([cache+0x1f0]) when present (wamuser::MoveEnded)
  virtual void Comp54MoveEnd() = 0;                     // 0xfac0f0(0x29bd7b0(mgr+0x54)): 0xfac250, its +0x220 = 0
  virtual void CacheA8Vf58(uint32_t bits) = 0;          // [cache+0xa8] vf+0x58(bits) when present
  virtual void TargetAttackEnd(uint64_t actor, uint32_t move) = 0;  // 0x69bd40(its HitReactGame, hero handle, move)
  virtual void TraversalStrikeEnd() = 0;                // 0x10f8770([cache+0x1a0])
  virtual void UserFinisherEnd() = 0;                   // 0xfba8e0([cache+0x1f0])
  virtual void IronArmsEnd() = 0;                       // 0x10b4640([cache+0x1d8], 4)
  virtual void MegaVenomBlastEnd() = 0;                 // 0x1156d40([cache+0x1b8])
  virtual bool TimeScaleActive(uint32_t channel) = 0;   // 0x2daf320(0x9f97420, channel)
  virtual void TimeScaleSet(uint32_t channel) = 0;      // 0x2db0240(0x9f97420, channel, 1)
  virtual void CombatCameraMoveEnd() = 0;               // 0x103b000([cache+0x110])
  virtual void Comp68End() = 0;                         // 0xf1c880(0x29bd7b0(mgr+0x68), 1)
  virtual void RemoveComponent(uint32_t handle) = 0;    // 0x29bd730(&handle)
};

// 0xfb8d00(user, move, kind, packet, flag): the packet a target gets for the move. kind 2 is a hit; kinds 0 / 1 carry
// no damage (Type, Amount, Knockback, KnockbackAmount 0, kKill cleared).
void BuildDamagePacket(const wamuser::HeroWAMUser& user, uint32_t move, int32_t kind, DamagePacket& p, bool flag,
                       MeleeEnv& e);
// 0xf104c0(modifier, packet): the user's damage modifier component (+0x64) on the packet.
void ApplyDamageModifier(const uint8_t* modifier, DamagePacket& p, MeleeEnv& e);
// 0xfbcc30(user, move, target actor): would the move's hit kill the target (the target's damage system answers through
// DamageOutgoing / DamageIncoming).
bool WouldKill(const wamuser::HeroWAMUser& user, uint32_t move, uint64_t target, MeleeEnv& e);
// 0x10b87a0(mgr, move, flags): starts the move; false when the handle resolves to no move. flags bit 2: no packet to
// the targets at the start; bit 1: no anim damage setup.
bool StartMove(MeleeManager& m, uint32_t move, uint32_t flags, MeleeEnv& e);
// 0x10b7ff0(mgr): the current move's hit to each target with a HitReactGame.
void DeliverDamage(MeleeManager& m, MeleeEnv& e);
// 0x10b85f0(mgr): the attack's hit window opens (once per move: +0x140 bit 1): the involved attack's end, the
// stealth takedown's, the picker's lock stamp, the +0x54 component's end, the finisher hit, the react undo for moves
// with def +0x328, rage, the HUD when vf+0x30 answers.
void HitWindowStart(MeleeManager& m, MeleeEnv& e);
// 0x10b8180(mgr): the hit window closes (once: +0x140 bit 2): the react undo unless def +0x328, the slotted ability.
void HitWindowEnd(MeleeManager& m, MeleeEnv& e);
// 0x10b81f0(mgr): the current move ends (the melee states' exits): the combat camera's hold, the hit window opened
// (0x10b85f0, unless +0x140 bit 1) and closed (0x10b8180, inlined), the WAMUser's move end, the +0x54 / +0x68
// components, the targets' HitReactGame, the traversal strike, finisher, IronArms and MegaVenomBlast ends, time scale
// channels 0 and 0x15, the anim damage (AnimImpactEventManager) and WebLineEventManager components removed.
void EndMove(MeleeManager& m, MeleeEnv& e);
// 0x10b6a50(mgr): with +0x140 bit 3, the react settings of the move's start undone.
void ReactEnd(MeleeManager& m, MeleeEnv& e);
// 0x145a420(hero, move, target actor): the HeroCombatActionEvent of a start (target 0: none).
CombatActionEvent CombatAction(uint32_t move, uint64_t target, MeleeEnv& e);
// 0x1459880: the move's CombatAction (enum 0x93437cb0).
int32_t CombatActionOf(uint32_t move, MeleeEnv& e);
// 0x145a070: the action names counted as slotted abilities by the damage modifier.
bool SpecialActionName(uint32_t name);

}  // namespace msm2::melee
