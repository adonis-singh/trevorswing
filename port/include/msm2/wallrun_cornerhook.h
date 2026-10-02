// MSM2 HeroStateWallRunCornerHook, the turn around an outside corner from a wall run (requested by the wall run's
// CheckTransitions when it runs off the wall head on, see WallRunCornerHookRequest in msm2/wallrun.h). The processor
// Hero::HeroStateWallRunCornerHook (ClassInfo 0xb25d9a0, 0x170 bytes, vtable 0x546c018) turns the hero from the run
// direction to the camera's at the entry over a fixed time on clip 0xa46429be and shoots a web line at the
// corner; the driver Hero::HeroStateWallRunCornerHookLocal (ClassInfo 0xb25daa0, 0x158 bytes, vtable 0x546c0e0)
// hints the camera along the new direction and, at the end, goes back into a wall run or jumps (type 0x17) along
// it. RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_fall_enter.h"

namespace msm2::wallrun {

struct WallRunCornerHook {  // 0x170 bytes, ctor 0x1415ef0
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18 the batch passes dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the batch skips the processor unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter 0x3673ab0 sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x6];
  uint64_t cache;  // +0xf0 HeroPointerCache
  uint8_t pad_f8[0x8];
  Vec3 from_dir;  // +0x100 request vel_dir, flattened and normalized
  Vec3 to_dir;  // +0x10c request cam_dir, flattened and normalized
  Vec3 vel;  // +0x118 world velocity
  Vec3 facing;  // +0x124 actor matrix row 2 at the entry
  Vec3 point;  // +0x130 the wall run's point (request +0x24)
  Vec3 normal;  // +0x13c the wall normal (request +0x30)
  float speed_from;  // +0x148 15
  float speed_to;  // +0x14c request +0x54
  float lead;  // +0x150 0.03: the turn starts after this
  float turn;  // +0x154 0.13 + 0.1 clamp(angle(from_dir, to_dir) * 6 / pi - 1)
  float tail;  // +0x158 0.15 after the turn
  float anim_end;  // +0x15c clip range 0x3bff28c9 (1e30 without the clip or below 0)
  float line_from;  // +0x160 clip range 0xc2b52c3b: the web line from this clip time (1e30)
  float line_to;  // +0x164 clip range 0x430d2232: until this one (1e30)
  float rate;  // +0x168 clip length / (turn + lead + tail), 1 without the clip
  uint32_t line;  // +0x16c web line handle ([cache+0x2e8]), 0 without
};

struct WallRunCornerHookLocal {  // 0x158 bytes, ctor 0x1416b40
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
  Vec3 cam_dir;  // +0x140 request +0x48
  float speed;  // +0x14c request +0x54
  uint8_t hinted;  // +0x150 the camera hint went out
  uint8_t pad_151[0x7];
};

#pragma pack(push, 1)
struct WallRunCornerHookData {  // 0x58 bytes, ctor 0x1415c90 on 0x119e0f0
  uint32_t type;  // +0x00 u32 global 0xb25da1c
  uint8_t size;  // +0x04 0x58
  uint8_t base05[0x1c];
  uint8_t f21;  // +0x21 State::OnEnter: -> state_e9
  uint8_t pad_22[0x2];
  Vec3 point;  // +0x24
  Vec3 normal;  // +0x30
  Vec3 vel_dir;  // +0x3c (1, 0, 0) from the ctor
  Vec3 cam_dir;  // +0x48 (0, 0, 1) from the ctor
  float speed;  // +0x54 10 from the ctor
};
#pragma pack(pop)

// HeroWallRunConfig (0x107dd60([cache+0x80])) CornerSlingData, the reflected WallRunCornerData at +0x138 from its +8.
struct WallRunCornerData {
  float out_boost;  // +0x140 OutBoost
  float out_boost_cap;  // +0x144 OutBoostCap
  float out_floor;  // +0x148 OutFloor
  float time_to_peak;  // +0x14c TimeToPeak
  float jump_height;  // +0x150 JumpHeight
};

// The camera hint 0x105fce0 takes, without +0x38 (the 'HeroStateWallRunCornerHookLocal' name, .rdata 0x546c178).
struct WallRunCornerCameraHint {
  Vec3 dir;  // +0x00 FromYawNegPitch(yaw of cam_dir, the camera's pitch, 1)
  float f0c, f10, f14, f18;  // +0x0c 180, 90, 120, 3
  float f1c;  // +0x1c 0
  float f20[4];  // +0x20 0, 0, -1, -1
  float f30;  // +0x30 -1
  uint32_t f34;  // +0x34 0xc
  uint32_t f40;  // +0x40 0
};

// The engine side of the processor.
struct WallRunCornerHookCalls {
  virtual float TimeInState() = 0;  // State_TimeInState 0x3673d70(this)
  virtual const Mat4* ActorMatrix() = 0;  // [actor]; null: the identity 0x14a019980
  // 0x28ce180([cache+0x50], &id, anim, 1), EntityRegistry_Lookup 0x28b6720(0xba9da60, id); null without.
  virtual const void* ClipFind(uint32_t anim) = 0;
  virtual float ClipLength(const void* clip) = 0;  // +0x400
  virtual float ConfigRange(const void* clip, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080([cache+0x50], &h, anim, 0, -1.0f, 0)
  virtual void AnimRate(float rate) = 0;  // 0x28ce590(graph, rate, 0)
  virtual bool HasGraph() = 0;  // [cache+0x50]
  virtual float LayerTime() = 0;  // 0x28cc750([cache+0x50], 0)
  virtual void A8Enter() = 0;  // [cache+0xa8] vf+0x50(o, 4), not null-checked
  virtual void A8Exit() = 0;  // [cache+0xa8] vf+0x58(o, 4); nothing without
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor)
  virtual void MoverFlagsClear() = 0;  // 0x119e210(actor)
  virtual void BaseExit() = 0;  // StateProcessorBase vf13 0x3674a80
  virtual void Move(const Vec3& disp, const Vec3& facing) = 0;  // HeroState_Move 0x119e880(this, &disp, &facing, 0)
  virtual bool HasCache80() = 0;  // [cache+0x80]
  virtual bool HasWebLines() = 0;  // [cache+0x2e8]
  // GetHeroSwingConfig 0x107dd00, then 0xaac7a0(lines, id, 1, right, &config +0x7d8 WallRunCornerRopeConfig, 0, 0).
  virtual void LineStart(uint32_t* id, bool right) = 0;
  virtual void LineTarget(uint32_t id, const Vec3& p) = 0;  // 0xab51d0(lines, id, &p)
  virtual void LineRelease(uint32_t* id) = 0;  // 0xab25e0(lines, id, 0, 0)
};

// The engine side of the driver.
struct WallRunCornerHookLocalCalls {
  virtual float TimeInState() = 0;  // State_TimeInState 0x3673d70(this)
  virtual bool TryWallRun() = 0;  // tm +0x5c8 (TransitionWallRun)(0, 0, 0, 0.0f)
  virtual WallRunCornerData CornerJump() = 0;
  virtual float HeroGravity() = 0;  // 0xf2fcf0(actor)
  virtual bool RequestJump(const state::FallData& d) = 0;  // HeroState_RequestTransition 0x119fac0(this, 0xb245e90, &d)
  virtual void BaseLocalExit() = 0;  // HeroStateBaseLocal_OnExit 0x119f330
  virtual void CameraCorner(bool on) = 0;  // [cache+0x108] +0xe64 = on (OnExit: nothing without the camera)
  virtual Mat4 CameraMatrix() = 0;  // [cache+0x108] vf+0x80(cam, &m)
  virtual void CameraHint(const WallRunCornerCameraHint& h) = 0;  // 0x105fce0(cam, &out, 0, &h)
  virtual void Unschedule() = 0;  // 0x29ba130(this, 1): out of the batch
};

// The ctor 0x1415c90.
WallRunCornerHookData NewCornerHookData(uint32_t type_id);

// 0x1415d70: the timings and the start velocity from the directions.
void CornerHookSetup(WallRunCornerHook& p);
// 0x14158e0 (vf11): the request, the actor facing, the clip ranges and rate, clip 0xa46429be, the mover flags.
void CornerHookOnEnter(WallRunCornerHook& p, const WallRunCornerHookData& q, WallRunCornerHookCalls& c);
// 0x1415b40 (vf13).
void CornerHookOnExit(WallRunCornerHook& p, WallRunCornerHookCalls& c);
// 0x1416310(this, release): the web line at the corner while the layer time is in [line_from, line_to].
void CornerHookLine(WallRunCornerHook& p, bool release, WallRunCornerHookCalls& c);
// 0x14160a0(this, dt): the turn, the speed ramp, the facing, the move, the web line.
void CornerHookMotion(WallRunCornerHook& p, float dt, WallRunCornerHookCalls& c);
// One processor of the batch 0x1415c20: the motion with dt * time_scale.
void CornerHookUpdate(WallRunCornerHook& p, float dt, WallRunCornerHookCalls& c);
// 0x1416060: the time is up (lead + turn + tail).
bool CornerHookTimeUp(const WallRunCornerHook& p, WallRunCornerHookCalls& c);
// 0x1415ce0: the time is up or the layer time is past anim_end.
bool CornerHookAnimDone(const WallRunCornerHook& p, WallRunCornerHookCalls& c);

// 0x1416550 (vf11).
void CornerHookLocalOnEnter(WallRunCornerHookLocal& d, const WallRunCornerHookData& q, WallRunCornerHookLocalCalls& c);
// 0x14165b0 (vf12, p = 0x119f3f0(driver)): the wall run when done, else the jump when the time is up.
// jump_type_id: the jump data type id (global 0xb245f0c). The data's bytes +0x1d..+0x20, +0x23, +0x93, +0x9a bits
// 2..7 and +0x9b are not written by MSM2 (stack garbage); here they are 0.
bool CornerHookCheckTransitions(const WallRunCornerHookLocal& d, const WallRunCornerHook& p, uint32_t jump_type_id,
                                WallRunCornerHookCalls& pc, WallRunCornerHookLocalCalls& c);
// 0x14167f0 (vf13).
void CornerHookLocalOnExit(WallRunCornerHookLocal& d, WallRunCornerHookLocalCalls& c);
// One driver of the batch 0x1416860: the camera hint once the state is 0.02 s old.
void CornerHookCamera(WallRunCornerHookLocal& d, WallRunCornerHookLocalCalls& c);

static_assert(offsetof(WallRunCornerHook, batch_flags) == 0x25);
static_assert(offsetof(WallRunCornerHook, state_flags) == 0xe8);
static_assert(offsetof(WallRunCornerHook, cache) == 0xf0);
static_assert(offsetof(WallRunCornerHook, from_dir) == 0x100);
static_assert(offsetof(WallRunCornerHook, facing) == 0x124);
static_assert(offsetof(WallRunCornerHook, normal) == 0x13c);
static_assert(offsetof(WallRunCornerHook, lead) == 0x150);
static_assert(offsetof(WallRunCornerHook, line) == 0x16c);
static_assert(sizeof(WallRunCornerHook) == 0x170);
static_assert(offsetof(WallRunCornerHookLocal, drv_100) == 0x100);
static_assert(offsetof(WallRunCornerHookLocal, tm) == 0x110);
static_assert(offsetof(WallRunCornerHookLocal, cache) == 0x128);
static_assert(offsetof(WallRunCornerHookLocal, cam_dir) == 0x140);
static_assert(offsetof(WallRunCornerHookLocal, hinted) == 0x150);
static_assert(sizeof(WallRunCornerHookLocal) == 0x158);
static_assert(offsetof(WallRunCornerHookData, point) == 0x24);
static_assert(offsetof(WallRunCornerHookData, vel_dir) == 0x3c);
static_assert(offsetof(WallRunCornerHookData, speed) == 0x54);
static_assert(sizeof(WallRunCornerHookData) == 0x58);

}  // namespace msm2::wallrun
