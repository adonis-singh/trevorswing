// MSM2 HeroStateWallCrawlToWallRun: the anim-driven move from a wall crawl into a wall run, requested by
// TransitionWallRun 0x1127070 (HTM +0x5c8) when it comes from a crawl (msm2/wallrun_entry.h). Both halves derive
// from the wall run base (msm2/wallrun_base.h). The shared state (0xb25cda0, 0x260 bytes, vtable 0x546b2a0) turns
// the hero from its crawl pose to face TurnAway(up, flat normal) until the clip's blend point while the wall probe
// keeps it off the wall, then moves it along the wall's up at the clip's root speed. The driver (0xb25cea0, 0x220
// bytes, vtable 0x546b448) follows the probe's wall and picks the exit. Vectors are kept in the wall entity's frame
// between frames. RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/math.h"
#include "msm2/wallrun_layout.h"
#include "msm2/wallrun_reentry.h"

namespace msm2::wallcrawl {

// The processor on HeroStateWallRunBase (OnEnter 0x1413870, OnExit 0x14138d0, vf20 0x1413920).
struct ToWallRunShared {  // 0x260 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the batches skip the state unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter 0x3673ab0 sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x6];
  uint64_t cache;  // +0xf0 HeroPointerCache
  uint8_t pad_f8[0x8];
  uint32_t wall_handle;  // +0x100 base OnEnter: the request's wall entity
  Mat4 to_world;  // +0x104 wall frame -> world (0x1413920)
  Mat4 to_local;  // +0x144 its inverse
  uint8_t pad_184[0x4];
  Vec3 feet, l_feet;  // +0x188 / +0x194 HeroMoverManager feet offset (l_feet stays zero)
  Vec3 up, l_up;  // +0x1a0 / +0x1ac request +0x44
  Vec3 point, l_point;  // +0x1b8 / +0x1c4 request +0x2c
  Vec3 normal, l_normal;  // +0x1d0 / +0x1dc request +0x38; the probe's normal while it has a wall
  Vec3 flat, l_flat;  // +0x1e8 / +0x1f4 the normal's XZ part, normalized
  Mat3 rot, l_rot;  // +0x200 / +0x224 actor rotation (scale divided out) at OnEnter
  float lift;  // +0x248 1e30 at OnEnter; feet height, set at the first motion step from the actor's up
  float blend;  // +0x24c clip event 0xafea2dde (half the clip when not >= 0): end of the turn
  float window;  // +0x250 clip event 0x3bff28c9 (1e30 when negative): the exits open
  float f254;  // +0x254 0 at OnEnter
  float side;  // +0x258 1 at OnEnter, then twice the hover: scales the root motion across the wall
  uint8_t pad_25c[0x4];
};

// The driver on HeroStateWallRunBaseLocal (OnEnter 0x1414180, OnExit 0x1414280, vf19 0x14142d0, vf20 0x1414470).
struct ToWallRunLocal {  // 0x220 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8
  uint8_t state_e9;  // +0xe9
  uint8_t pad_ea[0x16];
  uint8_t driver_f100;  // +0x100 StateDriverBase::OnEnter 0x3678b70: request +0x21
  uint8_t pad_101[0xf];
  uint64_t tm;  // +0x110 HeroTransitionManager
  uint8_t pad_118[0x10];
  uint64_t cache;  // +0x128
  uint8_t pad_130[0x10];
  uint32_t wall_handle;  // +0x140
  Mat4 to_world;  // +0x144 (0x14142d0)
  Mat4 to_local;  // +0x184
  Vec3 base_stick_dir;  // +0x1c4 0x1414470
  float base_stick_mag;  // +0x1d0
  uint8_t base_held;  // +0x1d4
  uint8_t pad_1d5[0x3];
  Vec3 up, l_up;  // +0x1d8 / +0x1e4 request +0x44
  Vec3 normal, l_normal;  // +0x1f0 / +0x1fc request +0x38, then the probe's wall normal
  Vec3 point, l_point;  // +0x208 / +0x214 request +0x2c, then the probe's wall point
};

#pragma pack(push, 1)
struct ToWallRunRequest {  // 0x50 bytes, ctor 0x140bef0 on 0x1413b30
  uint32_t type;  // +0x00 u32 global 0xb25ce1c
  uint8_t size;  // +0x04 0x50
  uint8_t base05[0x1c];
  uint8_t f21;  // +0x21
  uint8_t pad_22[0x2];
  uint64_t wall_ref;  // +0x24
  Vec3 point;  // +0x2c wall frame (0x14140a0)
  Vec3 normal;  // +0x38 wall frame
  Vec3 up;  // +0x44 wall frame, (0, 1, 0) from the ctor (0x140cf70)
};
#pragma pack(pop)

// Engine calls of both halves. cache = [state+0xf0] / [driver+0x128], graph = [cache+0x50], mover = [cache+0xf8],
// HMM = [cache+0xf0], W = [cache+0x290], tm = [driver+0x110]. Not null-tested unless noted.
struct ToWallRunCalls : wallrun::WallRunReentryCalls {
  // ---- wall run base
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;  // 0x28a8970 entity: [e] +0, +0x70
  virtual void MoverWallAttach(uint32_t handle) = 0;  // 0x119f190(this, &out, handle)
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor)
  virtual void ExitA8() = 0;  // [cache+0xa8] ? vf+0x58(o, 4)
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual void MoverFlagsClear() = 0;  // 0x119e210(actor)
  virtual float TimeInState() = 0;  // State_TimeInState 0x3673d70 (driver)
  virtual bool CacheActionHeld(uint32_t hash) = 0;
  virtual Vec3 StickWorld(float* mag, float* angle) = 0;  // 0x144e060
  virtual void AbilityLock() = 0;  // [cache+0x60] vf+0x50(1, 3, 0.0)
  virtual void AbilityUnlock() = 0;  // [cache+0x60] ? vf+0x58(1, 3)
  virtual void CameraEnterFlags() = 0;  // camera [cache+0x108]: +0xd0 |= 0x80, +0x80 = 1, +0x84 = 2
  virtual void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) = 0;  // W ? 0xf55f30(W, .., 0)
  virtual void Cache2d8Enter() = 0;  // [cache+0x2d8] ? 0xf1ec40
  virtual void BaseExit() = 0;  // 0x119f330(this, next)
  virtual void Cache2d8Exit() = 0;  // [cache+0x2d8] ? 0xf20c50
  // ---- shared state
  virtual bool ActorTransform(Mat4* m, Vec3* scale) = 0;  // [actor] +0, +0x70; false without
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760
  virtual void SetActorPosition(const Vec3& p) = 0;  // [actor] ? 0x2cf6a30([actor], &p)
  virtual void WallInfo(const Vec3& normal, const Vec3& dir) = 0;  // 0xf331d0(actor, &normal, &dir, null)
  virtual void GraphRestart() = 0;  // 0x28cb150(graph, 0)
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0, 0)
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cebc0(graph, hash, v)
  virtual void HmmCrawlExit() = 0;  // 0x10ba850(HMM); 0x350cf90(HMM) returns an object, its +0x154 |= 0x4000000
  virtual const WallRunProbe* ProbeComponent() = 0;  // W (the hover: component 0xb1f48c0 of the actor); null without
  virtual void ProbeSetWallTimed(const Vec3& point, const Vec3& normal, const Vec3& disp) = 0;  // 0xf55f30(W, .., 1)
  virtual uint64_t CurrentClip() = 0;  // EntityRegistry_Lookup(0x14ba9da60, Handle_Get(graph +0x70)), not tested
  virtual float ClipRange(uint64_t clip, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  virtual float ClipDuration(uint64_t clip) = 0;  // clip +0x400
  virtual float ClipPhase(uint64_t clip) = 0;  // clip +0x3f0 fraction played
  virtual float AnimTime() = 0;  // 0x28cc750(graph, 0)
  virtual launch::RootDelta ClipRootDelta() = 0;  // 0x28cbcf0(graph, &out)
  virtual launch::RootDelta Root(uint64_t clip, float t0, float t1) = 0;  // 0x28cbdd0(graph, clip, &out, t0, t1)
  virtual Vec3 GraphVelocity() = 0;  // graph +0x54c
  virtual Quat GraphRotation() = 0;  // graph +0x5b4
  virtual void HeroMove(const Vec3& disp, const Vec3& facing) = 0;  // HeroState_Move 0x119e880(this, &d, &f, 0)
  virtual bool HasMover() = 0;
  virtual void MoverF104(const Vec3& v) = 0;  // mover +0x104
  virtual void MoverUp(const Vec3& up) = 0;  // 0x3509be0(mover+0x5f4, &up)
  virtual void MoverMode(int32_t m628) = 0;  // mover +0x628
  virtual void MoverPose(const Vec3& disp, const Mat3& rot) = 0;  // +0x77c |= 4, 0x3514690(mover, &disp, &rot)
  virtual bool HasHmm() = 0;
  // HMM 0x350c8e0(m, v), 0x350cab0(m, v), 0x350c7e0(m, v).
  virtual void HmmSpeed(float v) = 0;
  // HMM 0x350d190(m, &v, 1, 0, 1, 0), 0x350d2f0(m, &v, 1, 0, 1), 0x350d030(m, &v, 1, 0, 1).
  virtual void Feet(const Vec3& v) = 0;
  virtual float TimeInPhase() = 0;  // State_TimeInPhase 0x3673d20(shared state, 0)
  // The hover 0x1413e00 (wallrun::Hover): 0x107dd60(component 0xb220220 of the actor) +0xb0; false without either.
  virtual bool HeroConfigB0(float* v) = 0;
  // ---- driver
  virtual ToWallRunShared& Remote() = 0;  // component 0xb25cda0 of the actor
  virtual void CameraFromCrawl() = 0;  // 0xf7e220([cache+0x108]+0x3a8, 0)
  virtual bool Try7a0(const Vec3& v) = 0;  // tm +0x7a0 0x11319b0(1, &v)
  virtual bool TryTopMount(const Vec3& normal, const Vec3& dir, float speed, bool low) = 0;  // tm +0x5f0
  virtual bool TryToLedge(const Vec3& normal, const Vec3& dir) = 0;  // tm +0x5f8
  virtual bool TryAnimToWallRun(const Vec3& normal, const Vec3& dir, uint32_t handle, float speed,
                                float time) = 0;  // tm +0x630
  virtual bool Fall() = 0;  // tm +0xb0(tm, &zero3, 1, 0)
  virtual const wallrun::WallRunReentryTm& ReentryTm() = 0;
};

// 0x140c1e0: one of 17 clips from the angles between the actor's forward and up, and of up and forward across the
// flat normal from (0, 1, 0).
uint32_t ToWallRunClip(const ToWallRunShared& s, ToWallRunCalls& c);
// vf11 0x140b630: the base OnEnter (its vf20 rebuilds the world vectors from the old local ones), the request
// vectors, flat normal and rotation, the clip with its yaw graph variable, the probe's wall, the input lock and the
// clip events.
void ToWallRunOnEnter(ToWallRunShared& s, const ToWallRunRequest& q, ToWallRunCalls& c);
// vf13 0x140bbf0: the base OnExit, the mover up (0, 1, 0), the HMM speed 5 |feet|, the input unlock.
void ToWallRunOnExit(ToWallRunShared& s, ToWallRunCalls& c);
// One state of batch A 0x140bde0: the world vectors 0x140cae0, then the motion 0x140d560 (its dt is unused).
void ToWallRunFrame(ToWallRunShared& s, ToWallRunCalls& c);
// One state of batch B 0x140be80: vf20 0x140bd80, the base wall frame 0x1413920 and the world vectors 0x140cae0.
void ToWallRunFrameB(ToWallRunShared& s, ToWallRunCalls& c);

// vf20 0x140bd80: the base wall frame 0x1413920, then the world vectors 0x140cae0 (with WallInfo). Also run by the
// wall probe's phase 3 (0xf56fe0) before it reads the offset.
void ToWallRunVf20(ToWallRunShared& s, ToWallRunCalls& c);
// 0x140c060: the actor's offset from the wall point along the flat normal, less half the normal times `side` (the
// probe's offset in phase 3).
Vec3 ToWallRunOffset(const ToWallRunShared& s, ToWallRunCalls& c);

// vf19 0x140deb0: the base wall frame 0x14142d0, then the world vectors 0x140e2c0. Also run by the wall probe's
// phase 3 (0xf56fe0) before it reads up (+0x1d8) and the normal (+0x1f0).
void ToWallRunLocalVf19(ToWallRunLocal& d, ToWallRunCalls& c);
// vf11 0x140dc10: the base OnEnter, the request vectors, the camera.
void ToWallRunLocalOnEnter(ToWallRunLocal& d, const ToWallRunRequest& q, ToWallRunCalls& c);
// vf12 0x140dca0: TM +0x7a0, +0x5f0, +0x5f8, +0x630 once the window opens; the wall run again (vf22) and Fall
// once the turn is done.
bool ToWallRunLocalCheckTransitions(ToWallRunLocal& d, ToWallRunCalls& c);
// vf13 is the base OnExit 0x1414280.
void ToWallRunLocalOnExit(ToWallRunCalls& c);
// One driver of batch A 0x140df10: the probe's wall point and normal after 1e-4 s in the state, then the local
// vectors 0x140e0c0.
void ToWallRunLocalFrame(ToWallRunLocal& d, ToWallRunCalls& c);
// One driver of batch B 0x140e000: vf19 0x140deb0, the base wall frame 0x14142d0 and the world vectors 0x140e2c0.
void ToWallRunLocalFrameB(ToWallRunLocal& d, ToWallRunCalls& c);

static_assert(offsetof(ToWallRunShared, cache) == 0xf0);
static_assert(offsetof(ToWallRunShared, wall_handle) == 0x100);
static_assert(offsetof(ToWallRunShared, to_local) == 0x144);
static_assert(offsetof(ToWallRunShared, feet) == 0x188);
static_assert(offsetof(ToWallRunShared, l_up) == 0x1ac);
static_assert(offsetof(ToWallRunShared, l_flat) == 0x1f4);
static_assert(offsetof(ToWallRunShared, rot) == 0x200);
static_assert(offsetof(ToWallRunShared, l_rot) == 0x224);
static_assert(offsetof(ToWallRunShared, lift) == 0x248);
static_assert(offsetof(ToWallRunShared, side) == 0x258);
static_assert(sizeof(ToWallRunShared) == 0x260);
static_assert(offsetof(ToWallRunLocal, driver_f100) == 0x100);
static_assert(offsetof(ToWallRunLocal, tm) == 0x110);
static_assert(offsetof(ToWallRunLocal, cache) == 0x128);
static_assert(offsetof(ToWallRunLocal, wall_handle) == 0x140);
static_assert(offsetof(ToWallRunLocal, base_held) == 0x1d4);
static_assert(offsetof(ToWallRunLocal, up) == 0x1d8);
static_assert(offsetof(ToWallRunLocal, normal) == 0x1f0);
static_assert(offsetof(ToWallRunLocal, l_point) == 0x214);
static_assert(sizeof(ToWallRunLocal) == 0x220);
static_assert(offsetof(ToWallRunRequest, wall_ref) == 0x24);
static_assert(offsetof(ToWallRunRequest, up) == 0x44);
static_assert(sizeof(ToWallRunRequest) == 0x50);

}  // namespace msm2::wallcrawl
