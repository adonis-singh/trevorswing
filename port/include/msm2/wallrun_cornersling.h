// MSM2 HeroStateWallRunCornerSling, the swing around an outside corner from a wall run: TransitionWallRunCornerSling
// (HTM +0x5d8 0x1128820, the wall run's CheckTransitions step 7) requests it with the run's vel_dir, the wall run's
// mean direction and the sling direction. The processor Hero::HeroStateWallRunCornerSling (ClassInfo 0xb24c040,
// 0x200 bytes, vtable 0x545b9a8) plays clip 0xc492023 and moves along the clip's root velocity projected on vel_dir
// and dir, the arm angle following the point it swings around; the driver Hero::HeroStateWallRunCornerSlingLocal
// (ClassInfo 0xb24c140, 0x210 bytes, vtable 0x545ba90) hints the camera and at the clip's end goes back into a wall
// run or jumps (type 0x14) along the sling direction. RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_fall_enter.h"
#include "msm2/wallrun.h"
#include "msm2/wallrun_cornerhook.h"

namespace msm2::wallrun {

struct WallRunCornerSling {  // 0x200 bytes, ctor 0x1341fc0
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18 the batch passes dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the batches skip the processor unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter 0x3673ab0 sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x6];
  uint64_t cache;  // +0xf0 HeroPointerCache
  uint8_t pad_f8[0x8];
  uint32_t wall_handle;  // +0x100 request +0x24
  Mat4 to_world;  // +0x104 the wall entity's matrix, rows over its scale (0x13423b0)
  Mat4 to_local;  // +0x144 Inverse(to_world)
  uint32_t line;  // +0x184 web line handle ([cache+0x2e8]), 0 without
  Vec3 vel_dir;  // +0x188 to_world l_vel_dir (0x1342550)
  Vec3 l_vel_dir;  // +0x194 request +0x2c
  Vec3 dir;  // +0x1a0
  Vec3 l_dir;  // +0x1ac request +0x38
  Vec3 sling;  // +0x1b8
  Vec3 l_sling;  // +0x1c4 request +0x44, -l_dir when it is zero
  Vec3 point;  // +0x1d0 the point the arm aims at: the actor + 2.5 up - dir - vel_dir / 2 at the entry
  Vec3 l_point;  // +0x1dc
  float anim_end;  // +0x1e8 clip range 0x3bff28c9 (1e30 below 0)
  float gain_vel;  // +0x1ec min(5 / |root velocity . vel_dir|, 5)
  float gain_dir;  // +0x1f0 min(5 / |root velocity . dir|, 5)
  float line_from;  // +0x1f4 clip range 0xc2b52c3b (below 0: clip length 0.2)
  float line_to;  // +0x1f8 clip range 0x430d2232 (below 0: clip length 0.8)
  uint8_t pad_1fc[0x4];
};

struct WallRunCornerSlingLocal {  // 0x210 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  uint8_t pad_18[0xd];
  uint8_t batch_flags;  // +0x25
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x16];
  uint8_t drv_100;  // +0x100 StateDriverBase::OnEnter 0x3678b70: request +0x21
  uint8_t pad_101[0xf];
  uint64_t tm;  // +0x110 HeroTransitionManager
  uint8_t pad_118[0x10];
  uint64_t cache;  // +0x128 HeroPointerCache
  uint8_t pad_130[0x10];
  uint32_t wall_handle;  // +0x140 request +0x24
  Mat4 to_world;  // +0x144 (0x13439b0)
  Mat4 to_local;  // +0x184
  Vec3 vel_dir;  // +0x1c4 to_world's rotation of l_vel_dir (0x1343b50)
  Vec3 l_vel_dir;  // +0x1d0 request +0x2c
  Vec3 dir;  // +0x1dc
  Vec3 l_dir;  // +0x1e8 request +0x38
  Vec3 sling;  // +0x1f4
  Vec3 l_sling;  // +0x200 request +0x44, -l_dir when it is zero
  float speed;  // +0x20c the mover velocity's horizontal length at the entry
};

#pragma pack(push, 1)
struct WallRunCornerSlingData {  // 0x50 bytes, ctor 0x1341f30 on 0x119e0f0
  uint32_t type;  // +0x00 u32 global 0xb24c0bc
  uint8_t size;  // +0x04 0x50
  uint8_t base05[0x1c];
  uint8_t f21;  // +0x21 State::OnEnter: -> state_e9
  uint8_t pad_22[0x2];
  uint64_t wall_ref;  // +0x24 EntityHandle
  Vec3 vel_dir;  // +0x2c in the wall entity's space
  Vec3 dir;  // +0x38 in the wall entity's space
  Vec3 sling;  // +0x44 in the wall entity's space
};
#pragma pack(pop)

// HeroWallRunConfig (0x107dd60([cache+0x80])) CornerSlingData, WallRunCornerData at +0x138.
struct WallRunCornerSlingJump {
  float out_boost;  // +0x140 OutBoost
  float out_boost_cap;  // +0x144 OutBoostCap
  float out_floor;  // +0x148 OutFloor
  float time_to_peak;  // +0x14c TimeToPeak
  float jump_height;  // +0x150 JumpHeight
};

// The engine side of TransitionWallRunCornerSling 0x1128820.
struct WallRunCornerSlingTransitionCalls {
  virtual bool Blocked() = 0;  // tm +0x7c0 bit 25
  virtual Vec3 Stick() = 0;  // tm +0x760
  // [tm+0x48]+0x50 input: 0x29e1050 for action 0x5f911068, Input_AnalogAbove 0x29df9b0(o, e, 0); false without.
  virtual bool JumpAnalog() = 0;
  virtual bool JumpPressed() = 0;  // HeroButtonCache_Pressed 0x1056720([tm+0x60], 0x5f911068, 0.3, 0, 0)
  virtual uint32_t WallHandle() = 0;  // the entity of [[tm+0x658]+0x100]+0x88 (0x28a8970) as a handle, 0 without
  // EntityHandle_FromEntity 0x34d2ea0 of that handle's entity.
  virtual uint64_t WallRef(uint32_t handle) = 0;
  // 0x3535ac0: v into the space of the entity of handle (0x28a8970).
  virtual Vec3 ToEntity(const Vec3& v, uint32_t handle) = 0;
  virtual Vec3 ToEntityRef(const Vec3& v, uint64_t ref) = 0;  // the same for the request's EntityHandle_Resolve
  virtual bool Request(const WallRunCornerSlingData& q) = 0;  // [tm+0x50] vf+0x50(0xb24c040, &q)
  virtual bool TmE38() = 0;  // [tm+0x50] +0xe38
  virtual void ConsumeJump() = 0;  // HeroButtonCache_Consume 0x1056b90([tm+0x60], 0x5f911068, 0, 0, 0)
};

// The engine side of the processor.
struct WallRunCornerSlingCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;  // 0x28a8970 entity: [e] +0, +0x70
  virtual void MoverWallAttach(uint32_t handle) = 0;  // 0x119f190(this, &out, handle)
  virtual void ArmAngle(float a) = 0;  // 0x28cebc0(graph, 0x307b620("Arm_Angle", 0xedb88320), a)
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0f, 0)
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] vf+0x80(mover, &v, 1)
  virtual void AnimRate(float rate) = 0;  // 0x28ce590(graph, rate, 0)
  virtual void A8Enter() = 0;  // [cache+0xa8] vf+0x50(o, 4), not null-checked
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor)
  virtual bool HasCamera180() = 0;  // [cache+0x180]
  virtual float CameraFov() = 0;  // GetHeroTraversalConfig 0x107e070([cache+0x80]) +0x1fb4
  // 0x10ece70([cache+0x180], -fov, 0x1a, "Wall Run Corner").
  virtual void CameraCorner(float fov) = 0;
  virtual void SoundEvent(uint32_t hash) = 0;  // 0x2a3eea0(0xbb51c20, hash, 0x29ba730(this) actor id, ...)
  // The clip playing on layer 0: graph +0x70 handle through EntityRegistry_Lookup 0x28b6720(0xba9da60, id); null
  // without.
  virtual const void* PlayingClip() = 0;
  virtual float ClipLength(const void* clip) = 0;  // +0x400
  virtual float ConfigRange(const void* clip, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  virtual bool AnimNearEnd(float t) = 0;  // 0x3673e50(this, t, 0): layer 0's clip within t of its end
  virtual Vec3 ClipRoot() = 0;  // 0x28ccad0(graph, &out) translation (+0x14..+0x1c)
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760(this)
  virtual bool HasGraph() = 0;  // [cache+0x50]
  virtual float LayerTime() = 0;  // 0x28cc750([cache+0x50], 0)
  virtual bool HasWebLines() = 0;  // [cache+0x2e8]
  virtual bool HasCache80() = 0;  // [cache+0x80]
  // GetHeroSwingConfig 0x107dd00, then 0xaac7a0(lines, id, 1, right, &config +0x7d8, 0, 0).
  virtual void LineStart(uint32_t* id, bool right) = 0;
  virtual void LineTarget(uint32_t id, uint32_t handle, const Vec3& p) = 0;  // 0xab5290(lines, id, handle, &p, 0)
  virtual void LineRelease(uint32_t* id) = 0;  // 0xab25e0(lines, id, 0, 0)
  virtual const Mat4* ActorMatrix() = 0;  // [actor]; null: the identity 0x14a019980
  virtual Vec3 GraphVelocity() = 0;  // [cache+0x50] +0x54c: the clip's root velocity, actor space
  // 0x28c8f30(graph, facing, &r): turns *facing toward r.dir; r is {sling, 100000, 0, 1e30, 1, 1, 1}.
  virtual uint8_t Facing(Vec3* facing, const FacingRequest& r) = 0;
  // MoverStandard_Move 0x35145b0([cache+0xf8], &vel, &facing, turned, 0).
  virtual void Move(const Vec3& vel, const Vec3& facing, uint8_t turned) = 0;
  virtual void BaseExit() = 0;  // StateProcessorBase vf13 0x3674a80
  virtual void A8Exit() = 0;  // [cache+0xa8] vf+0x58(o, 4); nothing without
  virtual void MoverFlagsClear() = 0;  // 0x119e210(actor)
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual float TimeInPhase() = 0;  // State_TimeInPhase 0x3673d20(this, 0)
};

// The engine side of the driver.
struct WallRunCornerSlingLocalCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;
  virtual void CameraCorner(bool on) = 0;  // [cache+0x108] +0xe64 = on (OnEnter: not null-checked)
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] vf+0x80(mover, &v, 1)
  virtual bool TryWallRun() = 0;  // tm +0x5c8 (TransitionWallRun)(0, 0, 0, 0.0f)
  virtual WallRunCornerSlingJump CornerJump() = 0;
  virtual float HeroGravity() = 0;  // 0xf2fcf0(actor)
  virtual bool PlatformVelocity(Vec3* v) = 0;  // 0xf3b8b0's lookup, as WallRunJumpCalls
  virtual bool RequestJump(const state::FallData& d) = 0;  // HeroState_RequestTransition 0x119fac0(this, 0xb245e90, &d)
  virtual void BaseLocalExit() = 0;  // HeroStateBaseLocal_OnExit 0x119f330
  virtual void SoundEvent(uint32_t hash) = 0;  // 0x2a3eea0(0xbb51c20, hash, actor id, ...)
  virtual float TimeInState() = 0;  // State_TimeInState 0x3673d70(this)
  virtual float LayerPhase() = 0;  // 0x28cc700([cache+0x50], 0)
  // 0x105fce0([cache+0x108], &out, 0, &h), h +0x38 the 'HeroStateWallRunCornerSlingLocal' name (.rdata 0x545bb28).
  virtual void CameraHint(const WallRunCornerCameraHint& h) = 0;
  virtual void Unschedule() = 0;  // 0x29ba130(this): out of the batch
};

// The ctor 0x1341f30.
WallRunCornerSlingData NewCornerSlingData(uint32_t type_id);
// 0x1128820(tm, &vel_dir, &dir, &w3bc, force): the stick against dir, the jump button or force; the request.
bool TransitionCornerSling(const Vec3& vel_dir, const Vec3& dir, const Vec3& w3bc, bool force, uint32_t type_id,
                           WallRunCornerSlingTransitionCalls& c);

// 0x13423b0 + 0x1342550 (0x1342e80 is both): the wall frame and the world vectors from the local ones.
void CornerSlingFrames(WallRunCornerSling& p, WallRunCornerSlingCalls& c);
// 0x1342550 alone.
void CornerSlingToWorld(WallRunCornerSling& p);
// 0x1342010: the clip ranges, the gains from the clip's root motion, the arm's point.
void CornerSlingSetup(WallRunCornerSling& p, WallRunCornerSlingCalls& c);
// 0x1341a70 (vf11).
void CornerSlingOnEnter(WallRunCornerSling& p, const WallRunCornerSlingData& q, WallRunCornerSlingCalls& c);
// 0x1341db0 (vf13).
void CornerSlingOnExit(WallRunCornerSling& p, WallRunCornerSlingCalls& c);
// 0x1342ea0(this, release): the web line while the layer time is in [line_from, line_to], the arm angle.
void CornerSlingArm(WallRunCornerSling& p, bool release, WallRunCornerSlingCalls& c);
// 0x1342a50(this, dt): the move along the clip's root velocity.
void CornerSlingMotion(WallRunCornerSling& p, WallRunCornerSlingCalls& c);
// One processor of the batches 0x1341e40 (motion) and 0x1341eb0 (frames).
void CornerSlingUpdate(WallRunCornerSling& p, WallRunCornerSlingCalls& c);
void CornerSlingRefresh(WallRunCornerSling& p, WallRunCornerSlingCalls& c);
// 0x13423a0: 0x3673e50(this, 1/45, 0).
bool CornerSlingClipDone(WallRunCornerSlingCalls& c);
// 0x1341f90: anim_end <= the time in phase.
bool CornerSlingTimeUp(const WallRunCornerSling& p, WallRunCornerSlingCalls& c);

// 0x13431b0 (vf11).
void CornerSlingLocalOnEnter(WallRunCornerSlingLocal& d, const WallRunCornerSlingData& q,
                             WallRunCornerSlingLocalCalls& c);
// 0x1343370 (vf12, p = 0x119f3f0(driver)): the wall run when done or the time is up, else the jump when done.
bool CornerSlingCheckTransitions(const WallRunCornerSlingLocal& d, const WallRunCornerSling& p, uint32_t jump_type_id,
                                 WallRunCornerSlingCalls& pc, WallRunCornerSlingLocalCalls& c);
// 0x1343610 (vf13).
void CornerSlingLocalOnExit(WallRunCornerSlingLocalCalls& c);
// One driver of the batch 0x13436e0: the camera hint once the state is 0.05 s old.
void CornerSlingCamera(WallRunCornerSlingLocal& d, WallRunCornerSlingLocalCalls& c);

static_assert(offsetof(WallRunCornerSling, batch_flags) == 0x25);
static_assert(offsetof(WallRunCornerSling, state_flags) == 0xe8);
static_assert(offsetof(WallRunCornerSling, cache) == 0xf0);
static_assert(offsetof(WallRunCornerSling, wall_handle) == 0x100);
static_assert(offsetof(WallRunCornerSling, to_world) == 0x104);
static_assert(offsetof(WallRunCornerSling, to_local) == 0x144);
static_assert(offsetof(WallRunCornerSling, line) == 0x184);
static_assert(offsetof(WallRunCornerSling, vel_dir) == 0x188);
static_assert(offsetof(WallRunCornerSling, l_sling) == 0x1c4);
static_assert(offsetof(WallRunCornerSling, point) == 0x1d0);
static_assert(offsetof(WallRunCornerSling, anim_end) == 0x1e8);
static_assert(offsetof(WallRunCornerSling, line_to) == 0x1f8);
static_assert(sizeof(WallRunCornerSling) == 0x200);
static_assert(offsetof(WallRunCornerSlingLocal, drv_100) == 0x100);
static_assert(offsetof(WallRunCornerSlingLocal, tm) == 0x110);
static_assert(offsetof(WallRunCornerSlingLocal, cache) == 0x128);
static_assert(offsetof(WallRunCornerSlingLocal, wall_handle) == 0x140);
static_assert(offsetof(WallRunCornerSlingLocal, to_world) == 0x144);
static_assert(offsetof(WallRunCornerSlingLocal, to_local) == 0x184);
static_assert(offsetof(WallRunCornerSlingLocal, vel_dir) == 0x1c4);
static_assert(offsetof(WallRunCornerSlingLocal, l_sling) == 0x200);
static_assert(offsetof(WallRunCornerSlingLocal, speed) == 0x20c);
static_assert(sizeof(WallRunCornerSlingLocal) == 0x210);
static_assert(offsetof(WallRunCornerSlingData, wall_ref) == 0x24);
static_assert(offsetof(WallRunCornerSlingData, vel_dir) == 0x2c);
static_assert(offsetof(WallRunCornerSlingData, sling) == 0x44);
static_assert(sizeof(WallRunCornerSlingData) == 0x50);

}  // namespace msm2::wallrun
