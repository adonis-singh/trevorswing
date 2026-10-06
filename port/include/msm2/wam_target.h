// HeroWAMTargetPicker (ClassInfo 0xb216010, 0x31a8 bytes, [hero cache +0x1e8]): the melee target acquisition the
// WAM attack query runs (docs/re/wam-targets.md). The target pick 0xfc8320 dispatches on the query's targeting
// type to a selection function; each builds a filter (0x3d0 bytes, ctor 0xfacd70) from a HeroMeleeConfig range,
// fills its candidates from the hero's HeroEnemyHalo (0xfad550) and picks the best by score into one of 16 result
// slots (0xfb44e0). 0xfc97e0 then describes the picked target for the WAM graph.
//
// Ported: 0xfc8320 for targeting types 1 (air melee 0xfaf920, swing kick 0xfb1a70), 5 (perch 0xfb12f0), 8 (none)
// and type 0 (in the air 0xfaf920; on the ground the X hold 0xfb0f90, else 0xfb0580 with its check 0xfb7de0 then
// 0xfb0020), the active finisher kind 6 of types 0 and 1 (0xfaded0, the lock list refresh 0xfb56d0); the lock path
// 0xfb7ce0; the fill 0xfad550; the pick 0xfb44e0 with 0xfb51d0 (finisher and knock-up tests), 0xfb4910, 0xfb6260,
// 0xfb57e0 (knock-up point, ground reach test 0xfb7f70, WAMTarget bias blocks) and their WAMTarget helpers; the stick
// update 0xfb7c80; 0xfc97e0; the ranged types 2 (0xfb1d00), 3 (0xfb2590), 9 (0xfafee0). Not ported (they throw):
// targeting types 4, 6, 7, 10-16, and more sub-location
// candidates than a filter holds (MSM2 writes past the array).
//
// Everything outside the picker comes from a World the host implements: actors, their transforms and the
// component fields MSM2 reads, the halo query, the awareness visibility test.
#pragma once

#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wamtarget {

// A host actor reference; MSM2's Actor*. 0 is none.
using Actor = uint64_t;

// The object an actor's first qword points at ([actor]): its world matrix and the row lengths.
struct Transform {
  Mat4 m;               // +0x00 rows: right, up (+0x10), forward (+0x20), position (+0x30)
  uint8_t pad40[0x30];
  Vec3 scale;           // +0x70 row lengths; MSM2 divides row 1 by +0x74 and row 2 by +0x78 when they are > 0
};
static_assert(offsetof(Transform, scale) == 0x70);

// HeroMeleeRangeData (reflected, 0x28): the fields 0x1f47470 copies (+0x08..+0x20).
struct Range {
  float maxXZ;          // +0x08 MaxRangeXZ
  float maxTop;         // +0x0c MaxRangeTop
  float maxBottom;      // +0x10 MaxRangeBottom
  float snapMin;        // +0x14 SnapAngleAtMinRange (deg)
  float snapMax;        // +0x18 SnapAngleAtMaxRange (deg)
  float ignoreAngle;    // +0x1c IgnoreAngleRange
  uint8_t ignoreSnapNoInput;  // +0x20 IgnoreSnapAngleOnNoInput
};

// The HeroMeleeConfig values these functions read (0x10b7370 of the hero's HeroMeleeManager).
struct MeleeConfig {
  Range defaultMelee;   // +0x30 DefaultMeleeRange
  Range groundToAir;    // +0xa8 GroundToAirMeleeRange
  Range airMelee;       // +0x58 AirMeleeRange
  Range airToGround;    // +0x80 AirToGroundMeleeRange
  Range swingKick;      // +0xf8 SwingKickMeleeRange
  Range perch;          // +0x1c0 PerchMeleeRange
  Range vault;          // +0x120 VaultMeleeRange (the vault pick 0xfada70)
  Range finisher;       // +0x1e8 ActiveFinisherMeleeRange
  Range finisherAir;    // +0x210 ActiveFinisherAirMeleeRange
  Range finisherAirToGround;  // +0x238 ActiveFinisherAirToGroundMeleeRange
  Range finisherVenom;  // +0x260 HeroVenomActiveFinisherMeleeRange
  Range jumpToAir;      // +0x288 JumpToAirTargetRange
  Vec3 rageBonus;       // +0x6a8 added to DefaultMeleeRange's XZ / top / bottom with picker +0x68 bit 1
  Vec3 venomBonus;      // +0x6c0 the same with bit 2
  // InputAccuracy (HeroMeleeInputAccuracyData at +0x718).
  float distNear;       // +0x720 DistForNearAccuracy
  float distFar;        // +0x724 DistForFarAccuracy
  float innerNear;      // +0x728 InnerAccuracyNear (deg)
  float outerNear;      // +0x72c OuterAccuracyNear (deg)
  float innerFar;       // +0x730 InnerAccuracyFar (deg)
  float outerFar;       // +0x734 OuterAccuracyFar (deg)
};

// A result entry (0x18).
struct Entry {
  uint32_t handle;      // +0x00 actor handle
  float score;          // +0x04
  uint8_t flags;        // +0x08 the candidate's flags (1 from the halo, 8 a forced target)
  uint8_t pad9[3];      // not written
  Vec3 point;           // +0x0c
};
static_assert(sizeof(Entry) == 0x18);

// A result slot (0x310).
struct Slot {
  uint32_t best;        // +0x000 index of the best entry, 0x20 none
  float bestScore;      // +0x004 -1 none
  uint32_t count;       // +0x008
  Entry entries[32];    // +0x00c
  uint32_t gen;         // +0x30c generation; a result id is gen << 4 | slot index
};
static_assert(sizeof(Slot) == 0x310);

// The HeroWAMTargetPicker bytes the functions touch.
struct Picker {
  uint8_t pad0[0x5c];
  Vec3 stickDir;        // +0x5c the stick direction (0xfb7c80, every attack picker update)
  uint8_t flags;        // +0x68 bit 0 stick input, bit 1 rage range bonus, bit 2 venom range bonus
  uint8_t pad69[3];
  uint32_t excluded;    // +0x6c a handle never picked
  Slot slots[16];       // +0x70 result ring
  uint32_t resultId;    // +0x3170 id of the last slot opened
  uint32_t ring;        // +0x3174 next slot (0..15)
  uint32_t fallback;    // +0x3178 fallback search: 1 the actor +0x317c, 2 toward the point +0x3180
  uint32_t fallbackActor;  // +0x317c handle
  Vec3 fallbackPoint;   // +0x3180
  uint32_t aimMode;     // +0x318c 1 forward, 2/3 move direction, 4 the direction +0x3194, 5 the actor +0x3190
  uint32_t aimActor;    // +0x3190 handle
  Vec3 aimDir;          // +0x3194
  uint8_t vaultRan;     // +0x31a0 set by 0xfada70
  uint8_t pad31a1[7];
};
static_assert(offsetof(Picker, stickDir) == 0x5c && offsetof(Picker, flags) == 0x68 &&
              offsetof(Picker, excluded) == 0x6c && offsetof(Picker, slots) == 0x70 &&
              offsetof(Picker, resultId) == 0x3170 && offsetof(Picker, fallback) == 0x3178 &&
              offsetof(Picker, fallbackPoint) == 0x3180 && offsetof(Picker, aimMode) == 0x318c &&
              offsetof(Picker, aimDir) == 0x3194 && sizeof(Picker) == 0x31a8);

// A filter candidate (0x18, filter +0xc8).
struct Cand {
  Actor actor;          // +0x00
  uint8_t flags;        // +0x08 1 from a halo
  uint8_t rangeIndex;   // +0x09 index into the filter's ranges
  uint8_t pad[2];
  Vec3 point;           // +0x0c the actor's position or a sub-location
};
static_assert(sizeof(Cand) == 0x18);

// The selection filter (0x3d0 on the selection function's stack).
struct Filter {
  Vec3 origin;          // +0x00 the hero position (0xfb44e0)
  Vec3 evalOrigin;      // +0x0c the hero position, moved toward the fallback point
  float leadTime;       // +0x18 velocity lead (0.4)
  Range ranges[3];      // +0x20 (0x28 each)
  int32_t rangeCount;   // +0x98
  uint32_t flags;       // +0xa0
  Actor aimActor;       // +0xa8
  Actor fallbackActor;  // +0xb0 passes the angle test
  Actor suggested;      // +0xb8 HeroSuggestedCombatTarget's target (flags & 0x1100)
  int32_t key;          // +0xc0 the WAMTarget bias block (0xfdd820 takes 0..2; ctor -1, 0xfaded0 2)
  bool reachTest;       // +0xc4 the ground reach test 0xfb7f70 for targets outside the height band
  Cand cands[32];       // +0xc8
  uint32_t count;       // +0x3c8
};

// One HeroEnemyHalo result (0x347f8b0's 16-byte records).
struct HaloHit {
  Actor actor;
  float dist;
  uint8_t flagC, flagD;
};

// What MSM2 reads from an actor's components (each `has*` is whether the component exists).
struct TargetInfo {
  // WAMTarget (ClassInfo 0xb2173d0, 0x150 bytes).
  bool hasWamTarget;
  uint64_t wamTarget;          // its host reference (fc97e0 hands it to the WAM context)
  uint32_t wamFlags;           // +0x108 | +0x10c (WAMTargetStateFlags)
  float nearGroundHeight;      // its WAMTargetPrius DefaultNearGroundHeight (+0xb8)
  uint32_t subLocations;       // 0xfdd920: 0 unless +0x11e, then the prius SubLocations count
  uint64_t graph;              // its WAMTargetPrius +0x14 (0xfddd50, the target's WAM graph)
  bool hasGroundProvider;      // the component of handle +0x70 (its vf 0x58 answers GroundProvider)
  bool hasWtMover;             // the MoverStandard of handle +0x5c
  float wtMoverHeight;         // its +0x6e0
  // TargetData (0xc24ffc0).
  bool hasTargetData;
  uint32_t targetTypes;        // +0x4c (1 kHero, 2 kBot, ... 0x4000 kMeleeTarget)
  uint8_t targetable;          // +0x1b6
  // Health (0xc21e6b0).
  bool hasHealth;
  bool dead;                   // vf 0x50
  uint8_t healthFlags;         // +0x100 (bit 1 dying)
  // WAMTargetExclude (0xb2174c0).
  bool hasExclude;
  uint8_t excludeFinishers;    // +0x48 AllowActiveFinishers
  uint8_t excludeCounters;     // +0x49 AllowCounterDodge
  // AwarenessTargetability (0xae7e600).
  bool hasAwareness;
  // WAMTargetOnGround (0xb2175c0).
  bool hasOnGround;
  bool onGround;               // its vf 0x50
  // MoverStandard (0xc22b320).
  bool hasMover;
  float moverGround;           // +0x6dc
  float moverHeight;           // +0x6e0 height above ground
  // MoverManager (0xc22b210).
  bool hasMoverManager;
  // BotStateKnockUpCommunicator (0xae3caf0): +0x5c an active knock-up, +0x6c its point.
  bool hasKnockUp;
  uint8_t knockUpActive;
  Vec3 knockUpPoint;
  // WAMFinisherStateTracker (0xb216a40); World::FinisherAllowed asks it.
  bool hasFinisherTracker;
  // The WAMTarget's HeroMeleeBiasValues blocks (wt +0x78 + key * 0x18; 0xfdd820 / 0x1f45ec0): +0x08 distance add,
  // +0x0c angle add (deg), +0x10 distance scale, +0x14 angle scale.
  float bias[3][4];
  // 0xfddd30(wt): the seconds since it started hovering (the ground-to-air check 0xfb7de0).
  float hoverTime;
};

// A HeroNavPositionTracker point (0x3549420's 0x14 bytes) and the navmesh ray 0x2b7c970 casts from it.
struct NavPoint {
  uint8_t rec[0x14];
};

struct World {
  // The hero actor ([picker +0x10]).
  virtual Actor Hero() = 0;
  // [a]: null when the actor has no transform object.
  virtual const Transform* TransformOf(Actor a) = 0;
  // The actor handle ((u16 a+8 & 0x7ff) << 20 | (u32 a+0xc & 0xfffff)) and its lookup 0x28a8970 (0 when stale).
  virtual uint32_t HandleOf(Actor a) = 0;
  virtual Actor ActorOf(uint32_t handle) = 0;
  // HeroEnemyHalo query 0x347f8b0 on the halo of picker +0x50 (halo 0) or +0x54 (halo 1): the targetable actors
  // whose halo record passed (needC: record bit 16) within `radius` of the hero, at most `max`, in record order.
  virtual uint32_t Halo(int halo, float radius, bool needC, bool needD, HaloHit* out, uint32_t max) = 0;
  virtual void Info(Actor a, TargetInfo* out) = 0;
  // 0xa3a0c0(own AwarenessTargetability, a's, 0): the awareness visibility test.
  virtual bool Visible(Actor a) = 0;
  // Whether the hero has its own AwarenessTargetability (the handle picker +0x58 resolves).
  virtual bool HeroAwareness() = 0;
  // The WAMTarget ground provider's vf 0x58(x): near the ground within x.
  virtual bool GroundProvider(Actor a, float x) = 0;
  // 0xfdd950(wt, out, j): sub-location j's point.
  virtual Vec3 SubLocation(Actor a, uint32_t j) = 0;
  // MoverManager vf 0xc8: returns the speed, *dir = the velocity direction (the actor forward at rest).
  virtual float Velocity(Actor a, Vec3* dir) = 0;
  // Entity_WorldBounds 0x39c130: the bounding sphere centre's y.
  virtual float BoundsCenterY(Actor a) = 0;
  // HeroSuggestedCombatTarget (cache +0x1a8): 0xf271a0 and, when it holds, the handle 0xf27050(sct, tmp, 1).
  virtual bool SuggestedTarget(uint32_t* handle) = 0;
  // HeroMeleeManager (cache +0x178) +0x138: the current melee target's handle.
  virtual uint32_t MeleeTarget() = 0;
  // HeroMoverManager (cache +0xf0) vf 0xb8(mgr, raw, out, 0.1, 1): *out (fb4910 normalizes its (x, 0, z)).
  virtual Vec3 MoveDirection() = 0;
  // 0xf31670(hero, dir, &1.0f, 1, 0.7f, 0, 0): HeroTraversalTracker's adjustment of the attack direction.
  virtual void TraversalAdjust(Vec3* dir) = 0;
  // HeroRangedTargetProcessor (cache +0x138) 0x10dd760(proc, out, 0x80): its target handles (the vault pick's).
  virtual uint32_t RangedTargets(uint32_t* out, uint32_t max) = 0;
  // HeroRangedTargetCollider (cache +0x128) 0x10481a0(coll, type, 1): its target of the type (targeting types 2, 3, 9).
  virtual Actor CollTarget(uint32_t type) = 0;
  // HeroFreeRunTargeting (cache +0x240) 0x10a1170 and its +0x62f8: the free run's target handle (0xfb0020).
  virtual bool FreeRunTarget(uint32_t* handle) = 0;
  // HeroWAMUser (cache +0x1f0): present; 0xfb9c00 its finisher level; 0xfba4d0 (+0x16d bit 0: +0xb8).
  virtual bool HasUser() = 0;
  virtual uint32_t FinisherLevel() = 0;
  virtual bool UserFba4d0() = 0;
  // 0xfc4580(the actor's WAMFinisherStateTracker, level).
  virtual bool FinisherAllowed(Actor a, uint32_t level) = 0;
  // HeroRangedTargetProcessor (cache +0x138) 0x10ddb10(proc, handle): its value for the target, 0 unknown.
  virtual float RangedValue(uint32_t handle) = 0;
  // The WAMGraphAttackPicker (cache +0x208) +0x64: its lock target's handle.
  virtual uint32_t AttackPickerTarget() = 0;
  // HeroMeleeManager (cache +0x178) 0x10b7060(mm, handle): the handle is in its +0x7c list.
  virtual bool MeleeManagerHas(uint32_t handle) = 0;
  // HeroNavPositionTracker (cache +0x2f0): point i (0x3549420(t, &rec, 0, i)) when valid (0x2b7afe0), its position
  // (0x3549040(t, &p, 0, i, 0.25)), and the navmesh ray from it (0x2b7c970 then 0x2b7aeb0: true on a hit, *hit its
  // +0x28 point).
  virtual bool NavPointAt(uint32_t i, NavPoint* rec) = 0;
  virtual bool NavPosition(uint32_t i, Vec3* p) = 0;
  virtual bool NavRay(const NavPoint& rec, const Vec3& from, const Vec3& to, Vec3* hit) = 0;
};

// 0xfb7f70(picker, F, a, &P): a near the ground (0xfb5510 with -1), within 45 deg of elevation from the filter's origin,
// and reachable on the navmesh from one of the hero's 5 nav points within 1 m of the origin: a ray from that point to
// the target shifted by the point's offset across the line (capped at 1 m) without a hit, or hitting within 0.75 m of
// its end.
bool ReachTest(const Filter& f, Actor a, World& w);

// 0xfddd50(wt, &out): the WAMTarget's graph, its prius +0x14 (a hunter's is 0; some bot types have one).
inline uint64_t TargetGraph(const TargetInfo& t) { return t.graph; }

// 0xfb5510(a, x) with 0xfdde70: the actor is near the ground within x (x < 0: its WAMTarget's near-ground height).
bool NearGround(Actor a, const TargetInfo& t, float x, World& w);

// The target lists the WAM graph reads (ctx +0xcc / +0xd8 / +0xe4, 0xfc9770 / 0xfca810): from the result slot of
// `id` (generation id >> 4, at least two entries, a best one), the best entry's handle then a partner entry's are
// appended while the list holds fewer than 2. Partners: another handle whose score is not below 0 (a NaN score
// counts). Each returns whether a partner was found (the list is unchanged otherwise).
struct TargetList {
  uint32_t handles[2];
  int32_t count;
};
// 0xfb2930: the partner whose distance from the hero is closest to the best one's (|d - d0| / 6) and whose direction
// from the hero is closest to the best one's on the hero's horizontal plane: 0.4 * (1 - dist term) + 0.6 * dir term.
bool TargetList1(const Picker& p, uint32_t id, TargetList& out, World& w);
// 0xfb3600: a partner at about the best one's XZ distance (within 1.5 m), within 2 m of it, roughly across the line
// from the hero (|cos| <= 0.5).
bool TargetList2(const Picker& p, uint32_t id, TargetList& out, World& w);
// 0xfb31c0: a partner such that the hero stands between the two (projection 0..1 on the segment, off it by at most a
// band that is widest at the middle).
bool TargetList3(const Picker& p, uint32_t id, TargetList& out, World& w);

// 0xfada70, run by the attack picker's update: the vault target of HeroFreeRunTargeting from the ranged targets
// (VaultMeleeRange, flags 0x205), sets +0x31a0. With a pick, HeroFreeRunTargeting gets the handle (0x10a42c0); with
// none (and with no candidates, when no ring slot is opened) the stick direction, or the hero forward without input
// (0x10a42a0).
struct VaultResult {
  bool hasTarget;
  uint32_t handle;
  Vec3 dir;
};
VaultResult VaultPick(Picker& p, const MeleeConfig& c, World& w);

// 0xfb7c80, run by the attack picker's update: bit 0 = the stick magnitude (0x1136cb0 of cache +0xb8) > 0,
// stickDir = its world direction (0x1136c70).
void UpdateStick(Picker& p, float magnitude, const Vec3& dir);
// HeroWAMTargetPicker vf0 0xfacb00 (its activation): flags bits 1-2 off, result id and ring 0, every slot's generation 1,
// the aim direction 0, aim mode 1 (the hero's forward: a pick without a direction and stick scores along it), no
// fallback.
void PickerActivate(Picker& p);

// 0xfad550(picker, haloHandle, F, targetTypeMask, rangeIndex): the halo's actors within the filter ranges' reach
// (max over ranges of XZ, |top|, |bottom|, * 1.415 + 3) as candidates; with a mask only actors without TargetData
// or with a matching type; every WAMTarget sub-location adds a candidate (MSM2 takes those entries' actor from the
// j-th halo hit, kept here).
void Fill(Filter& f, int halo, uint32_t mask, uint8_t rangeIndex, World& w);
// 0xfb44e0: opens the next ring slot, validates the candidates (0xfb51d0), scores them along the direction
// (0xfb4910), runs the fallback search; returns the slot when it has a best entry.
Slot* Pick(Picker& p, Filter& f, const Vec3& dir, const MeleeConfig& cfg, World& w);
// 0xfb7ce0: a given target; bypass scores it as the only candidate, else it is taken as is when valid.
Slot* PickGiven(Picker& p, Filter& f, Actor a, const Vec3& dir, bool bypass, const MeleeConfig& cfg, World& w);

// The selection functions (picker, dir, lock actor, bypass).
Slot* SelectAir(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w);        // 0xfaf920
Slot* SelectSwingKick(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w);  // 0xfb1a70
Slot* SelectPerch(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w);      // 0xfb12f0
Slot* SelectGroundToAir(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w);  // 0xfb0580
Slot* SelectGround(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w);   // 0xfb0020
Slot* SelectGroundHold(Picker& p, const Vec3& dir, Actor lock, bool bypass, const MeleeConfig& c, World& w);  // 0xfb0f90
// 0xfaded0 (kind 6, the active finisher): HeroVenomActiveFinisherMeleeRange with WAMUser state 0x20000, else in the air
// (state 4) ActiveFinisherAirMeleeRange, else ActiveFinisherMeleeRange; nothing picked: in the air
// ActiveFinisherAirToGroundMeleeRange, else JumpToAirTargetRange. `inAir` / `venom` are 0xfb94e0(user, 4 / 0x20000).
Slot* SelectFinisher(Picker& p, const Vec3& dir, Actor lock, bool bypass, bool inAir, bool venom, const MeleeConfig& c,
                     World& w);
// 0xfb56d0(picker, list, id): the result slot of id (generation id >> 4) keeps only the entries whose handle is in
// the list and re-picks its best (strictly higher score from -1); null when the slot's generation moved on.
Slot* RefreshSlot(Picker& p, const uint32_t* handles, int32_t count, uint32_t id);

// The WAMGraphAttackPicker (0xb216b50) fields 0xfc8320 reads.
struct LockEntry {
  uint32_t handle;      // +0
  int32_t type;         // +4 targeting type
  int32_t kind;         // +8 action kind
};
struct AttackPickerView {
  uint32_t lockHandle;  // +0x64
  const LockEntry* locks;  // +0x78c
  int32_t lockCount;    // +0x798
  uint32_t userFlags;   // HeroWAMUser +0xec
  // HeroWAMUser's lock list (+0x140 handles, +0x148 count) and its result id +0x164 (kind 6).
  const uint32_t* userLocks;
  int32_t userLockCount;
  uint32_t userLockId;
};
// The query fields (0xfc7b30's stack query).
struct Query {
  Vec3 dir;             // +0x04
  int32_t kind;         // +0x14 buffered action kind
  int32_t type;         // +0x20 targeting type (0xfca4b0)
  uint32_t flags;       // +0x2c (bit 12: given targets are scored, not taken)
};
struct PickResult {
  uint32_t handle;      // *rdx
  Vec3 dir;             // *r8
  uint32_t resultId;    // *r9 (picker +0x3170 after a selection, 0 for type 8)
  uint8_t flags;        // [rsp+0x28]: the entry's flags
  bool hasPoint;        // [rsp+0x38] written
  Vec3 point;
};
// 0xfc8320(amp, &handle, &dir, &id, &flags, q, &point, override).
PickResult TargetPick(const AttackPickerView& amp, Picker& p, const Query& q, Actor override, const MeleeConfig& c,
                      World& w);

// 0xfc97e0's output (the WAM context's target part, ctx +0x70).
struct TargetContext {
  uint32_t handle;      // +0x00
  uint32_t pad04;
  Actor actor;          // +0x08
  uint64_t wamTarget;   // +0x10
  uint8_t entryFlags;   // +0x18
  uint8_t pad19[3];
  uint32_t resultId;    // +0x1c
  uint64_t comboTags;   // +0x20
  int32_t location;     // +0x28 WAMCollisionFinder location type, 4 none
  int32_t ranged;       // +0x2c HeroRangedTargetCollider state 0..3
  Vec3 dirXZ;           // +0x30 (x, 0, z) toward the target point
  float distXZ;         // +0x3c
  float dy;             // +0x40
  float facing;         // +0x44 degrees, signed, of the target's forward from the direction to the hero
  float height;         // +0x48 MoverStandard +0x6e0
  uint32_t wamFlags;    // +0x4c
  uint8_t bits;         // +0x50 bit 0 hit react, bit 1 on stairs
};
// The rest of 0xfc97e0's inputs, from the attack picker and the target's components.
struct ContextWorld {
  virtual Vec3 HeroPosition() = 0;                       // Driver_ActorPosition(amp)
  virtual Actor ActorOf(uint32_t handle) = 0;
  virtual const Transform* TransformOf(Actor a) = 0;
  // WAMCollisionFinder (component amp +0x50) record 0xfbe970(finder, handle): its location type, false when none.
  virtual bool Location(uint32_t handle, int32_t* type) = 0;
  virtual uint32_t OwnHandle() = 0;                      // 0x29ba730(amp)
  virtual bool UseOwnLocation() = 0;                     // amp +0xf0 bit 5
  virtual void Info(Actor a, TargetInfo* out) = 0;
  virtual bool HitReact(Actor a) = 0;                    // HitReactGame && 0x69a2d0
  virtual bool ComboTags(Actor a, uint64_t* tags) = 0;   // WAMComboTagTracker: +0x48 | +0x50
  // 0xfc9d90(amp) and the current move (0xfbe2c0(amp +0x6c)): its handle list +0x60 (count +0x68), tags +0xc0.
  virtual bool MoveTags(uint32_t handle, uint64_t* tags) = 0;
  // HeroRangedTargetCollider record 0x10d2f20(cache +0x130, handle, -1): bytes +0x95, +0xb5, +0xd5, +0xf5.
  virtual bool Ranged(uint32_t handle, uint8_t b[4]) = 0;
  // VolumeHunter (0xc20f1e0): -1 none, else 0x33ddbe0(vh, StairVolume) != 0.
  virtual int Stairs(Actor a) = 0;
};
struct ContextQuery {
  uint32_t handle;      // q +0x00
  uint32_t resultId;    // q +0x24
  uint8_t entryFlags;   // q +0x28
  Vec3 point;           // q +0x30
};
// 0xfc97e0(amp, t, q). `t` is cleared (0xfcc590) when the handle has no actor.
void FillContext(TargetContext& t, const ContextQuery& q, ContextWorld& w);

}  // namespace msm2::wamtarget
