// HeroStateMeleeIntoCollision (ClassInfo 0xb23b2c0, 0x4f8 bytes, vtable 0x5449758) on HeroStateMeleeBase (0xb23b0c0,
// 0x458): the melee state of the WAM moves whose HeroStateType is WAMHeroStateType_IntoCollision (ComboWall*,
// ComboWallThrash*, ComboRailing*, ComboEnderWall / Railing): a synced attack whose SyncedAnimManagerGame anchor is
// pinned to the place the WAMCollisionFinder found behind the target (msm2/wam_collision_finder.h), in the frame of
// what the target stood on. docs/log/claude-combatfix.md "Round three" and "Round four". Here: the state's own virtuals
// and batch update, with everything of HeroStateMeleeBase they call as an engine call, and MeleeIntoCollisionOnBase,
// which answers those calls with the ported base (msm2/state_melee_synced.h): the whole state.
//
// The state's own fields (the functions take the processor's image):
//   +0x458 the manager's component handle      +0x45c the location type (1 wall, 2 drop, 3 low obstacle)
//   +0x460 the ground object's handle           +0x464 the hit body's handle
//   +0x468 the point, +0x474 its normal, +0x480 the move's direction, in the world
//   +0x48c the hit's material                   +0x490 the ground object's transform (identity without one)
//   +0x4d0 the point, +0x4dc the normal, +0x4e8 the direction, in the ground object's frame
// Of the base: +0x13c the target's handle, +0x144 the move's heading, +0x158 the target's sub-location.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/melee_transition.h"
#include "msm2/state_melee_synced.h"

namespace msm2::state {

constexpr size_t kMeleeIntoCollisionSize = 0x4f8;
constexpr uint32_t kMeleeIntoCollisionClass = 0xb23b2c0, kMeleeIntoCollisionLocalClass = 0xb23b3c0;

struct MeleeIntoCollisionEngine {
  virtual ~MeleeIntoCollisionEngine() = default;
  // 0x28a8970(&handle): false without the object; *transform its [object] (null: the identity 0xa019980 is taken).
  virtual bool Entity(uint32_t handle, const uint8_t** transform) = 0;
  // ---- vf11
  virtual void BaseEnter(const MeleeIntoCollisionData& d) = 0;  // HeroStateMeleeBase vf11 0x1247170(state, data)
  // 0xfbbbc0([cache +0x1f0], place): the WAM user's +0x68 .. +0x8f = {type, ground, body, point, normal, material}.
  virtual void UserPlace(const uint8_t place[0x28]) = 0;
  virtual bool ExactClass() = 0;       // vf9() == 0xb23b2c0
  virtual void Vf29() = 0;             // HeroStateMeleeBase vf29 0x1248060 (vf22 .. vf28, vf25 among them)
  // 0xfc2a60(state, cache): the hero's WAMComboTagHelperWallThrash (0xb216820) removed and added anew.
  virtual void WallThrashHelper() = 0;
  // ---- vf25
  virtual void BaseVf25() = 0;         // HeroStateMeleeBase vf25 0x1247bd0
  virtual void RemoveManager() = 0;    // the hero's SyncedAnimManagerGame (0xb87e080), when it has one: 0x29ba570(it, 0)
  virtual uint64_t Target() = 0;               // 0x28a8970(+0x13c): the target's actor, 0 without
  virtual Vec3 TargetPosition(uint64_t target) = 0;  // 0x378800(target)
  virtual Vec3 HeroPosition() = 0;             // Driver_ActorPosition 0x29ba760
  // The move's clip (0x28ce180(graph, +0x150, 1) -> EntityRegistry_Lookup 0xba9da60) sampled over its length
  // (0x28d79e0(clip, &out, 0, clip +0x400, 0)): out +0x3c; false without the clip.
  virtual bool ClipTravel(float* v) = 0;
  // the move's DamageApplicationType ([def +0x268] or move +0x138 with move +0x1b8 bit 2; its +0x28) IsA 0x65f62a4b
  virtual bool DamageSynced() = 0;
  // The manager: a prius with anim class [move +0x98] +0x14, +0x20 = 1, +0x24 = 4, +0x28 = 0, +0x2c mode, +0x30
  // hasTarget; the guest 0x369cf80(prius, +0x13c, [move +0x98] +0x24, +0x158); the component 0x28a42c0(actor,
  // 0xb87e080, prius); 0x16ed1a0(it, [move +0x90] +0x34); 0xfb9900([cache +0x1f0], it, 0, 0); its +0xc08 = anchor; the
  // start 0x369cc80(it, clock id). Returns its handle (+0x1c).
  virtual uint32_t AddManager(uint32_t mode, bool hasTarget, const Mat4& anchor) = 0;
  // ---- the update
  virtual void BaseUpdate(float dt) = 0;       // 0x29ba030(state, 0xb23b2c0, 2, dt)
  virtual uint8_t* ManagerAnchor() = 0;        // 0x29bd7b0(+0x458) +0xc08 (0x40 bytes); null without the manager
  // ---- vf30
  virtual bool ManagerMotion(Vec3* disp, Vec3* face) = 0;  // 0x369f210(manager, clock id, disp, face, 0); false without
  virtual const uint8_t* ActorTransform() = 0;             // [[state +0x10]]: rows +0x00 .. +0x30, scales +0x70; null without
  // the graph's root motion record ([cache +0x50] +0x538): the frame's root rotation +0x53c and translation +0x54c
  virtual void GraphRoot(Quat* rot, Vec3* move) = 0;
  // ---- vf13 / vf20 / vf42
  virtual void BaseExit() = 0;                 // HeroStateMeleeBase vf13 0x12474f0
  virtual void BaseVf20() = 0;                 // HeroStateMeleeBase vf20 0x1247640
  virtual void BaseVf42() = 0;                 // HeroStateMeleeBase vf42 0x1248a60
  virtual void ReleaseManager() = 0;           // 0x29bd730(&+0x458)
  virtual void ManagerRelease(uint32_t target) = 0;  // 0x36a10e0(manager, target), with a manager
  virtual bool Manager() = 0;                  // 0x29bd7b0(+0x458) resolves
};

// 0x124d6a0(state): the point, the normal and the direction from the ground object's frame into the world.
void MeleeIntoCollisionWorld(uint8_t* s);
// vf11 0x124c280(state, data).
void MeleeIntoCollisionEnter(uint8_t* s, const MeleeIntoCollisionData& d, MeleeIntoCollisionEngine& e);
// vf25 0x124c4c0(state): the direction, the anchor, the manager.
void MeleeIntoCollisionVf25(uint8_t* s, MeleeIntoCollisionEngine& e);
// The update 0x124d8e0(state, dt) (the batch 0x124d140 inlines it per state whose +0x25 has bit 0 without bit 1).
void MeleeIntoCollisionUpdate(uint8_t* s, float dt, MeleeIntoCollisionEngine& e);
// vf30 0x124cc00(state, &disp, &face, &flag): the frame's motion; *flag is written (1) only with a manager.
void MeleeIntoCollisionVf30(const uint8_t* s, Vec3* disp, Vec3* face, uint8_t* flag, MeleeIntoCollisionEngine& e);
// vf13 0x124c480, vf20 0x124c4a0, vf42 0x124cfb0.
void MeleeIntoCollisionExit(uint8_t* s, MeleeIntoCollisionEngine& e);
void MeleeIntoCollisionVf20(uint8_t* s, MeleeIntoCollisionEngine& e);
void MeleeIntoCollisionVf42(uint8_t* s, MeleeIntoCollisionEngine& e);

// The whole state: this class's vtable (0x5449758) over the ported HeroStateMeleeBase. The base calls of
// MeleeIntoCollisionEngine and the base's slots are answered here; the engine's own calls stay with the subclass.
class MeleeIntoCollisionOnBase : public MeleeIntoCollisionEngine, private MeleeBaseSlots {
 public:
  // `state` is the 0x4f8-byte processor image; `base` answers HeroStateMeleeBase's calls on the same image.
  MeleeIntoCollisionOnBase(uint8_t* state, MeleeSyncedEngine& base, const MeleeSyncedGlobals& g) : s_(state), base_(base), g_(g) {}
  MeleeBase& Base() { return *reinterpret_cast<MeleeBase*>(s_); }
  void Reset() { MeleeBaseReset(Base(), base_); }                                // vf10 0x124c270 (a jump to 0x1247060)
  void Enter(const MeleeIntoCollisionData& d) { MeleeIntoCollisionEnter(s_, d, *this); }  // vf11 0x124c280
  void FrameA() { MeleeBaseFrameA(Base(), base_, *this); }                        // batch 0 0x124d060 (0x1249490)
  void Update(float dt) { MeleeIntoCollisionUpdate(s_, dt, *this); }              // batch 2 0x124d140
  void FrameB() { MeleeBaseFrameB(Base(), base_); }                               // batch 3 0x124d0d0 (0x12497f0)
  void Exit() { MeleeIntoCollisionExit(s_, *this); }                              // vf13 0x124c480
  void GravityOff(bool ignored, bool enterFlag) { MeleeBaseGravityOff(Base(), ignored, enterFlag, base_); }  // vf40 0x1248940
  void GravityOn(bool ignored) { MeleeBaseGravityOn(Base(), ignored, base_); }    // vf41 0x12489d0

  void BaseEnter(const MeleeIntoCollisionData& d) final { MeleeBaseEnter(Base(), d.melee, g_, base_, *this); }
  void Vf29() final { MeleeBaseVf29(Base(), g_, base_, *this); }
  void BaseVf25() final { MeleeBaseVf25(Base(), base_); }
  void BaseUpdate(float) final { MeleeBaseFrameC(Base(), base_); }  // the base's batch 2 0x1248cd0: vf35
  void BaseExit() final { MeleeBaseExit(Base(), base_); }
  void BaseVf42() final { base_.BaseVf42(); }

 private:
  void Vf21() final { MeleeBaseVf21(Base(), base_); }
  void Vf25() final { MeleeIntoCollisionVf25(s_, *this); }
  void Vf26() final { MeleeBaseVf26(Base(), base_); }
  void Vf30(Vec3* disp, Vec3* face, bool* flag) final {
    uint8_t f = *flag;
    MeleeIntoCollisionVf30(s_, disp, face, &f, *this);
    *flag = f != 0;
  }
  void Vf32() final { MeleeBaseVf32(Base(), base_); }
  void Vf42() final { MeleeIntoCollisionVf42(s_, *this); }

  uint8_t* s_;
  MeleeSyncedEngine& base_;
  const MeleeSyncedGlobals& g_;
};

}  // namespace msm2::state
