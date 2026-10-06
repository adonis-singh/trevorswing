// MSM2 animation-driven web lines: the hero component WebLineEventManager (ClassInfo 0xb21e980, 0x168 bytes, vtable
// 0x5427ff0) handles the clips' StartWebLineEvent (0xc2b52c3b, handler 0x1032d90) and StopWebLineEvent (0x430d2232,
// handler 0x1032e70). A start spawns a WebShooterLine component on the hero (ClassInfo 0xb21ea90, 0xf0 bytes, vtable
// 0x5428060) whose location (a WebLineLocation, 0x40 bytes) says where the far end is; the line acquires a rope of
// the hero's rope manager (msm2/webline.h, 0xaac7a0) and each frame (batch 0x1033490) moves the rope's far end to the
// location. A stop releases the rope; the line dies 2 s later. Every engine call goes through LineEngine.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/math.h"
#include "msm2/webline.h"

namespace msm2::webline {

// ClassInfo RVAs of the components the code looks up (0x29bea20 / Actor_FindComponent 0x29bd860).
enum : uint32_t {
  kRopeManagerClass = 0xae8ae80,          // RopeManager (the hero's is HeroRopeManager)
  kIronArmsClass = 0xb2218c0,             // HeroIronArmsManager
  kPlayableVenomClass = 0xb222050,        // HeroPlayableVenomManager
  kRageModeClass = 0xb222270,             // HeroRageModeManager
  kWebYankClass = 0xb2404b0,              // HeroStateWebYankBase
  kWebRushToMeleeClass = 0xb23fa00,       // HeroStateWebRushToMeleeLocal
  kPointerCacheClass = 0xb1f26d0,         // HeroPointerCache
  kHeroCharacterClass = 0xb1e7120,        // HeroCharacter
  kTargetEntityClass = 0xad6ec60,         // (unnamed; with HeroCharacter: the rope's user flag 0x10)
  kTargetDataClass = 0xc24ffc0,           // TargetData (attach points)
  kSyncedAnimClass = 0xb87e080,           // SyncedAnimManagerGame
  kHitReactClass = 0xadf08f0,             // HitReactGame
  kBotWeaponClass = 0xae07bf0,            // BotWeapon
  kWeaponGameClass = 0xba17420,           // WeaponGame
};

// OverrideLocation types (the location object's type, [event +0x148] +8).
enum : uint32_t {
  kLocationWebEndJoints = 0x8a688f2,  // WebLineLocationWebEndJoints: the hero's web-end joint of the slot's hand
  kLocationDefault = 0x450b47b,       // WebLineLocationDefault: an entity
  kLocationLocator = 0x9d48cacb,      // WebLineLocationLocator: a joint or attached entity of an entity
  kLocationOffset = 0xe0f919f8,       // WebLineLocationOffset: the slot point or entity position plus an offset
};

// WebLineLocation (0x40 bytes; line +0x4c, manager template +0x58): an entity and per side (0, 1) a point, joint or
// attached entity.
struct LineLocation {
  uint32_t ref[2];  // +0x00 entity reference (0x34d2ae0 of the entity), 4-aligned at line +0x4c: Ref / SetRef
  uint32_t entity;  // +0x08 entity handle
  struct Side {  // 0x18 bytes
    uint8_t type;  // +0x0c 0 the entity, 1 an attached entity (HitReactGame), 2 a point, 3 a joint
    uint8_t pad_0d[3];
    uint32_t entity;  // +0x10 the attached entity (type 1)
    uint32_t joint;  // +0x14 joint hash (types 1, 3)
    Vec3 point;  // +0x18 world point (type 2)
  } side[2];  // +0x0c, +0x24
  uint8_t attach;  // +0x3c TargetData attach point index
  uint8_t f3d;  // +0x3d
  uint8_t pad_3e[2];
};

// WebShooterLine (0xf0 bytes). +0x00 .. +0x48 is the engine's component header.
struct WebShooterLine {
  uint64_t vtable;  // +0x00
  uint64_t f08;  // +0x08
  uint64_t actor;  // +0x10 the hero's entity record (component owner)
  float time_scale;  // +0x18 the batch's dt factor
  uint32_t handle;  // +0x1c this component's handle
  uint32_t f20;  // +0x20
  uint8_t refs;  // +0x24
  uint8_t flags;  // +0x25 1 active, 2 destroyed
  uint8_t pad_26[0x1a];
  uint32_t batches;  // +0x40 enabled batch bits
  uint32_t owner;  // +0x44
  uint32_t rope_manager;  // +0x48 the hero's RopeManager handle (vf7 0x10332e0)
  LineLocation location;  // +0x4c
  uint8_t pad_8c[0x4];
  uint64_t config;  // +0x90 the acquire's RopeConfig (0: the kind's)
  uint64_t sound;  // +0x98
  uint32_t fa0;  // +0xa0
  uint32_t fa4;  // +0xa4
  uint8_t fa8;  // +0xa8
  uint8_t pad_a9[0x7];
  int32_t kind;  // +0xb0 rope kind: 2 swing (OverrideRopeType kSwing), else 5
  uint32_t rope;  // +0xb4 rope handle
  int32_t state;  // +0xb8 0 new, 1 attached, 2 stopped
  float timer;  // +0xbc state 2: time to Die
  int32_t hand;  // +0xc0 0 left, 1 right (the rope slot), 2..5 iron arms
  uint8_t side;  // +0xc4 the location side used (1 for hand 0, 2 and 4, else 0)
  uint8_t pad_c5;
  uint8_t ray[4];  // +0xc6 collision ray handle (0x1033910)
  uint8_t pad_ca[2];
  float ray_time;  // +0xcc
  Vec3 impact;  // +0xd0 (0x10337c0)
  uint32_t tentacle;  // +0xdc HeroTentacle handle (0x10347e0)
  float tentacle_timer;  // +0xe0 time to the tentacle's retract (0x1034870)
  float tentacle_retract;  // +0xe4 the retract time (<= 0: 0.2)
  uint8_t line_flags;  // +0xe8 1 ray (0x10337a0), 2 far end on the joint, 4 impact (0x10337c0)
  uint8_t pad_e9[0x7];
};

// WebLineEventManager (0x168 bytes). +0x00 .. +0x48 is the engine's component header.
struct WebLineEventManager {
  uint64_t vtable;  // +0x00
  uint64_t f08;  // +0x08
  uint64_t actor;  // +0x10 the hero's entity record
  uint8_t pad_18[0x30];
  uint32_t entities[2];  // +0x48 location indices 1, 2 (0x10320a0)
  int32_t entity_count;  // +0x50
  uint8_t single;  // +0x54 a start does nothing while the side's ring index is not 0
  uint8_t keep;  // +0x55 a start does not stop the side's lines first
  uint8_t attach_points;  // +0x56 spread lines over the target's TargetData attach points
  uint8_t synced;  // +0x57 location indices through SyncedAnimManagerGame
  LineLocation location;  // +0x58 the lines' location template
  uint32_t ring[2][4];  // +0x98 line handles per side (0 the right-hand slot 1, 1 the left-hand slot 0)
  uint32_t ring_index[2];  // +0xb8
  int32_t spawns;  // +0xc0
  uint32_t first_spawn;  // +0xc4 the frame clock at the first spawn
  uint64_t point_mask;  // +0xc8 slots with a point (SetPoint)
  Vec3 points[11];  // +0xd0 per slot
  uint32_t ignore[4];  // +0x154 entities no line attaches to
  int32_t ignore_count;  // +0x164
};

// StartWebLineEvent / StopWebLineEvent: the bytes the port reads from the event (msg) and its OverrideLocation object
// (loc = [event +0x140]) and type object ([event +0x148]).
struct WebLineEvent {
  uint32_t asset;  // event +0x3c, the event entry 0x3258280 checks
  uint32_t hand;  // event +0x138 HandType: 0, 1 slot 1 (side 0); 2 slot 0 (side 1); 3 both
  uint32_t location_type;  // [event +0x148] +8, 0 when +0x148 is null (no OverrideLocation)
  int32_t rope_type;  // event +0x150 OverrideRopeType: 2 kSwing (rope kind 2), else kind 5
  int32_t index;  // loc +0x28 the location entity index (0x10320a0): 0 the hero, 1.. the manager's entities
  uint32_t joint;  // loc +0x3c (kLocationLocator)
  int32_t attached;  // loc +0x40 (kLocationLocator): 1 the joint is an attached entity's
  Vec3 offset;  // loc +0x50 (kLocationOffset): local offset, rotated by the facing to the far end
};

// An entity record as 0x28a8970 resolves a handle.
struct LineEntity {
  uint64_t id;  // the record (identity)
  uint32_t handle;  // (record +8 & 0x7ff) << 20 | record +0xc & 0xfffff
  bool object;  // record +0 holds an object
  uint8_t kind;  // object +0x5f
  Mat4 matrix;  // object +0x00
  Vec3 center;  // object +0x40
};

// A TargetData attach point (0x36a8730(td, index, 1)).
struct AttachPoint {
  bool entity;  // +0x00 has an entity slot
  bool object;  // the slot's object exists (its matrix, else .data identity 0xa019980)
  Mat4 matrix;  // the slot's object +0x00
  Vec3 entity_pos;  // 0x378800(slot)
  Vec4 local;  // +0x7c
  int32_t type;  // +0xa4
  uint32_t joint;  // +0xa8
  Vec3 offset;  // +0x8c
  Vec3 point;  // +0x3c
  uint8_t local_on;  // +0xb1
};

// The engine side. Entity ids are the records 0x28a8970 returns; component ids the component pointers; a rope
// manager id the RopeManager component.
struct LineEngine {
  virtual bool EventEnabled(const WebLineEvent& ev) = 0;  // 0x3258280(event)
  virtual uint32_t FrameClock() = 0;  // u32 0xc10e6f4
  // 0x28a42c0(actor, WebShooterLine, 0): a new line component, constructed (0x10336d0), attached (vf7 0x10332e0) and
  // activated (vf0 0x1033260); InitShooterLine has their fields.
  virtual WebShooterLine* CreateLine() = 0;
  // 0x29ba570(line, 0): destroy the component (vf8, vf3 = OnDestroy 0x1033340, unregister; flags bit 0 cleared, bit 1
  // set).
  virtual void DestroyLine(WebShooterLine& line) = 0;
  virtual void ComponentReset(void* component) = 0;  // 0x29b9e30(component), the component base's vf3
  virtual WebShooterLine* Line(uint32_t handle) = 0;  // 0x29bd7b0
  virtual std::vector<WebShooterLine*> Lines() = 0;  // 0x29be8a0 / 0x29be600: the hero's WebShooterLine components
  virtual uint64_t ActorId() = 0;  // the hero's entity record (component +0x10)
  virtual uint32_t ActorHandle() = 0;  // 0x29ba730
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760
  // [actor] (the hero's object): its matrix and +0x78; false without one.
  virtual bool ActorObject(Mat4* m, float* f78) = 0;
  virtual bool Entity(uint32_t handle, LineEntity* e) = 0;  // 0x28a8970, false when the handle resolves to nothing
  virtual uint64_t Component(uint64_t entity, uint32_t cls) = 0;  // 0x29bea20 / 0x29bd860, 0 without
  virtual uint64_t EntityRef(uint32_t handle) = 0;  // 0x34d2ae0
  virtual bool RefLive(uint64_t ref) = 0;  // 0x34d2c40
  virtual uint32_t RefHandle(uint64_t ref) = 0;  // 0x34d2e50
  virtual bool Reattach() = 0;  // 0x344f670: the level's flag to re-pick attached entities on a location copy
  virtual uint32_t SyncedEntity(uint64_t synced, int32_t index) = 0;  // 0x36a0940(SyncedAnimManagerGame, &h, index)
  virtual uint8_t AttachPointCount(uint64_t td) = 0;  // 0x36a89e0
  virtual bool AttachPointAt(uint64_t td, uint8_t index, AttachPoint* p) = 0;  // 0x36a8730(td, index, 1)
  // 0x69a850(c, out, 2) then 0x69a910(c, out + n, 2 - n, -1, 0, 0): up to two grabbing entities' handles (0x29ba730
  // of each component); returns the count.
  virtual uint32_t HitReactEntities(uint64_t hit_react, uint32_t (&out)[2]) = 0;
  virtual bool BotWeaponReady(uint64_t bot_weapon) = 0;  // 0x760860
  virtual uint32_t Random() = 0;  // Xorshift128 0x307ec20
  // Joints of an entity's object (kind 0): 0x2b16f20 / 0x2b16f60 and their model matrices 0x2b15dc0 /
  // Anim_JointMatrix 0x2b15fe0.
  virtual bool HasJoint(uint64_t entity, uint32_t joint) = 0;
  virtual bool HasLocator(uint64_t entity, uint32_t joint) = 0;
  virtual Mat4 JointMatrix(uint64_t entity, uint32_t joint) = 0;
  virtual Mat4 LocatorMatrix(uint64_t entity, uint32_t joint) = 0;
  // Attach: 0x2a3eea0 HeroWebFireEvent (0x7507304a) to target, fire type +0x13c (kWebSwing 0x1d974ef7 for kind 2,
  // else kWebZip 0x8eed688b), +0x138 right hand, flags 0xa00, and with locate 0x23eb0b0 its locator (hands 0 .. 5).
  virtual void FireEvent(uint32_t target, uint32_t fire_type, bool right, bool locate, const char* locator) = 0;
  virtual uint32_t IronArmsEntity(uint64_t iron_arms) = 0;  // HeroIronArmsManager +0x48
  virtual const char* IronArmLocator(uint64_t iron_arms, int32_t hand) = 0;  // 0x10b4050
  virtual bool RageActive(uint64_t rage) = 0;  // 0x10d19f0
  // The rope manager (msm2/webline.h) by handle (0x29bd7b0) and its +0x500.
  virtual uint64_t RopeManagerAt(uint32_t handle) = 0;
  virtual int32_t RopeManagerMode(uint64_t m) = 0;
  virtual bool Acquire(uint64_t m, uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user,
                       uint32_t f984) = 0;  // 0xaac7a0
  virtual Rope* RopeAt(uint64_t m, uint32_t handle) = 0;  // 0xab2790
  virtual void FarPoint(uint64_t m, uint32_t handle, const Vec3& p) = 0;  // 0xab51d0
  virtual void FarEntity(uint64_t m, uint32_t handle, uint32_t entity, const Vec3& p, bool local) = 0;  // 0xab5290
  virtual void FarJoint(uint64_t m, uint32_t handle, uint32_t entity, uint32_t joint) = 0;  // 0xab5230
  virtual void ReleaseHandle(uint64_t m, uint32_t* handle, bool now, bool keep) = 0;  // 0xab25e0
  // HeroTentacle (the symbiote's web, +0xdc): HeroPointerCache 0x1460d70(cache, type, 0, 0) and the new
  // component's handle (false when it returns null), the component by handle (0x29bd7b0), its attach target's
  // position (0x2afa310 on +0x58), shoot 0xf2b9d0(t, 0, rate), retract 0xf2bab0(t, 0, time), and aim 0xf2bed0 at
  // a world point (0x2afb180 with the identity rotation), an entity's local point (0x2afae80(.., object, M, 1), M
  // the identity with that translation) or an entity's joint (0x2afa600).
  virtual bool SpawnTentacle(uint64_t pointer_cache, int32_t type, uint32_t* handle) = 0;
  virtual uint64_t TentacleAt(uint32_t handle) = 0;
  virtual bool TentacleTarget(uint64_t t, Vec3* p) = 0;
  virtual void TentacleShoot(uint64_t t, float rate) = 0;
  virtual void TentacleRetract(uint64_t t, float time) = 0;
  virtual void TentacleAimPoint(uint64_t t, const Vec3& p) = 0;
  virtual void TentacleAimEntity(uint64_t t, uint64_t entity, const Vec3& p) = 0;
  virtual void TentacleAimJoint(uint64_t t, uint64_t entity, uint32_t joint) = 0;
};

inline uint64_t Ref(const LineLocation& l) { return uint64_t(l.ref[1]) << 32 | l.ref[0]; }
inline void SetRef(LineLocation& l, uint64_t ref) {
  l.ref[0] = uint32_t(ref);
  l.ref[1] = uint32_t(ref >> 32);
}

// ---- WebLineEventManager ----
// 0x1032d90: StartWebLineEvent.
void StartWebLine(WebLineEventManager& m, const WebLineEvent& ev, LineEngine& e);
// 0x1032e70: StopWebLineEvent.
void StopWebLine(WebLineEventManager& m, const WebLineEvent& ev, LineEngine& e);
// 0x1032f50(m, side): Stop every line of the side's ring, ring index 0.
void StopSide(WebLineEventManager& m, uint8_t side, LineEngine& e);
// 0x1032180(m, side, handle): a live line goes into the side's ring, stopping the one it replaces.
void StoreLine(WebLineEventManager& m, uint8_t side, uint32_t handle, LineEngine& e);
// 0x10330e0(m, &p, slot): the slot's point (slot -1 or past 10: every slot).
void SetPoint(WebLineEventManager& m, const Vec3& p, int32_t slot);
// 0x1031fd0 (vf3): the base 0x29b9e30, then Stop every line of both rings.
void Reset(WebLineEventManager& m, LineEngine& e);
// 0x1032350(m, &out, slot, event): spawns and attaches a line; its handle, 0 when none.
uint32_t Spawn(WebLineEventManager& m, int32_t slot, const WebLineEvent& ev, LineEngine& e);
// 0x10320a0: the location index's entity.
uint32_t LocationEntity(const WebLineEventManager& m, int32_t index, LineEngine& e);

// ---- WebShooterLine ----
// The fields the engine's create (0x10336d0 constructor, vf7 0x10332e0, vf0 0x1033260) sets; rope_manager is the
// hero's RopeManager handle.
void InitShooterLine(WebShooterLine& l, uint32_t rope_manager);
// 0x1033900 = 0x115f9b0(line +0x4c, template): the location copy.
void CopyLocation(LineLocation& dst, const LineLocation& src, LineEngine& e);
// 0x1034080(line, hand).
void Attach(WebShooterLine& l, int32_t hand, LineEngine& e);
// 0x1034e00(line, dt).
void Update(WebShooterLine& l, float dt, LineEngine& e);
// The batch 0x1033490(lines, n, dt): Update and 0x1033910 for each active line.
void UpdateBatch(WebShooterLine* const* lines, int32_t n, float dt, LineEngine& e);
// 0x1034720.
void Stop(WebShooterLine& l, LineEngine& e);
// 0x1033eb0: release the rope (0xab25e0, not now, the handle kept).
void ReleaseRope(WebShooterLine& l, LineEngine& e);
// 0x1033870: release the rope handle (kept) and destroy the line.
void Die(WebShooterLine& l, LineEngine& e);
// 0x1034870: the tentacle's retract.
void RetractTentacle(WebShooterLine& l, LineEngine& e);
// 0x10347e0: spawn the tentacle for hands 0 / 1.
bool SpawnTentacle(WebShooterLine& l, LineEngine& e);
// vf3 0x1033340: the engine's destroy (DestroyLine) calls it.
void OnDestroy(WebShooterLine& l, LineEngine& e);

// ---- WebLineLocation ----
Vec3 LocationPoint(LineLocation& loc, uint8_t side, LineEngine& e);  // 0x115fa80
uint32_t LocationJoint(LineLocation& loc, uint8_t side, LineEngine& e);  // 0x115fdb0
uint8_t LocationType(const LineLocation& loc, uint8_t side);  // 0x1160220 (4 past side 1)
uint32_t LocationSideEntity(LineLocation& loc, uint8_t side, LineEngine& e);  // 0x1160100
uint32_t LocationEntityOf(const LineLocation& loc, LineEngine& e);  // 0x11602a0
void LocationSetPoint(LineLocation& loc, const Vec3& p, uint8_t side);  // 0x1160f90 (both past side 1)
void LocationSetEntity(LineLocation& loc, uint32_t handle, LineEngine& e);  // 0x11610d0
void LocationSetJoint(LineLocation& loc, uint32_t joint, uint8_t side);  // 0x1160f00 (both past side 1)
void LocationSetAttached(LineLocation& loc, uint32_t joint, uint8_t side, LineEngine& e);  // 0x1161030
void LocationPickAttached(LineLocation& loc, uint8_t side, LineEngine& e);  // 0x115f630

static_assert(sizeof(LineLocation) == 0x40);
static_assert(offsetof(LineLocation, side) == 0x0c);
static_assert(offsetof(LineLocation, side[1]) == 0x24);
static_assert(offsetof(LineLocation, attach) == 0x3c);
static_assert(offsetof(WebShooterLine, flags) == 0x25);
static_assert(offsetof(WebShooterLine, batches) == 0x40);
static_assert(offsetof(WebShooterLine, rope_manager) == 0x48);
static_assert(offsetof(WebShooterLine, location) == 0x4c);
static_assert(offsetof(WebShooterLine, config) == 0x90);
static_assert(offsetof(WebShooterLine, kind) == 0xb0);
static_assert(offsetof(WebShooterLine, hand) == 0xc0);
static_assert(offsetof(WebShooterLine, ray) == 0xc6);
static_assert(offsetof(WebShooterLine, impact) == 0xd0);
static_assert(offsetof(WebShooterLine, tentacle) == 0xdc);
static_assert(offsetof(WebShooterLine, line_flags) == 0xe8);
static_assert(sizeof(WebShooterLine) == 0xf0);
static_assert(offsetof(WebLineEventManager, entities) == 0x48);
static_assert(offsetof(WebLineEventManager, location) == 0x58);
static_assert(offsetof(WebLineEventManager, ring) == 0x98);
static_assert(offsetof(WebLineEventManager, ring_index) == 0xb8);
static_assert(offsetof(WebLineEventManager, point_mask) == 0xc8);
static_assert(offsetof(WebLineEventManager, points) == 0xd0);
static_assert(offsetof(WebLineEventManager, ignore) == 0x154);
static_assert(sizeof(WebLineEventManager) == 0x168);

}  // namespace msm2::webline
