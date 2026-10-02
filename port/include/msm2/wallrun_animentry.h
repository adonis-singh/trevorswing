// MSM2 HeroStateWallRunAnimEntry, the climb from the top of a ToLedge onto the wall its rays found above the
// overhang, back into the wall run (HeroStateWallRunToLedgeLocal CheckTransitions 0x1432800 requests it). The
// processor Hero::HeroStateWallRunAnimEntry (ClassInfo 0xb25d0a0, 0x1e0 bytes, vtable 0x546b6a0, base
// HeroStateWallRunBase) plays the clip and moves the hero to the wall point by the clip's root motion; the driver
// Hero::HeroStateWallRunAnimEntryLocal (ClassInfo 0xb25d1a0, 0x230 bytes, vtable 0x546b770, base
// HeroStateWallRunBaseLocal) moves the camera hint and re-enters the wall run on the probe's wall at the clip's end.
// RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/math.h"
#include "msm2/wallrun_layout.h"
#include "msm2/wallrun_reentry.h"

namespace msm2::wallrun {

// The wall frame (to_world / to_local) is the request wall entity's matrix with its scale removed; l_ fields are
// in that frame, the others in world.
struct WallRunAnimEntry {  // 0x1e0 bytes, ctor 0x140ee30
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10 component actor (transform at [+0])
  float time_scale;  // +0x18 batch 1 passes dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the batches skip the processor unless bit 0 is set and bit 1 clear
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
  uint32_t anim;  // +0x188 request +0x44
  float start;  // +0x18c the first motion: actor event 0x3425fd39, at least 0
  float end;  // +0x190 the first motion: actor event 0xafea2dde (the clip length when negative)
  uint8_t first;  // +0x194 1 at OnEnter, 0 after the first motion
  uint8_t pad_195[0x3];
  Vec3 l_point;  // +0x198 request +0x2c
  Vec3 point;  // +0x1a4
  Vec3 l_normal;  // +0x1b0 request +0x38
  Vec3 normal;  // +0x1bc
  Vec3 l_dir;  // +0x1c8
  Vec3 dir;  // +0x1d4 the re-entry's velocity direction: up, or the actor's flat forward with mode 1
};

#pragma pack(push, 4)
struct WallRunAnimEntryLocal {  // 0x230 bytes, ctor 0x14100a0
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10 component actor (transform at [+0])
  float time_scale;  // +0x18
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 batch 1 0x140fd90 skips the driver unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter 0x3673ab0 sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x16];
  uint8_t driver_f100;  // +0x100 StateDriverBase::OnEnter 0x3678b70: request +0x21
  uint8_t pad_101[0xf];
  uint64_t tm;  // +0x110 HeroTransitionManager
  uint8_t pad_118[0x10];
  uint64_t cache;  // +0x128 HeroPointerCache
  uint8_t pad_130[0x10];
  uint32_t wall_handle;  // +0x140 base OnEnter 0x1414180: the request's wall entity
  Mat4 to_world;  // +0x144 wall frame -> world (0x14142d0)
  Mat4 to_local;  // +0x184 its inverse
  Vec3 base_stick_dir;  // +0x1c4 0x1414470
  float base_stick_mag;  // +0x1d0 0x1414470
  uint8_t base_held;  // +0x1d4 0x1414470
  uint8_t pad_1d5[0x3];
  uint32_t reenter_handle;  // +0x1d8 wall_handle at OnEnter, then the probe's wall (W +0x11ac)
  float window_end;  // +0x1dc 1e30 at OnEnter; batch 1 sets the actor event 0xafea2dde (clip length when negative)
  Vec3 point;  // +0x1e0 the re-entry point
  Vec3 l_point;  // +0x1ec request +0x2c, then the probe's wall point
  Vec3 normal;  // +0x1f8 the re-entry normal
  Vec3 l_normal;  // +0x204 request +0x38, then the probe's wall normal
  Vec3 cam;  // +0x210 camera hint target
  Vec3 l_cam;  // +0x21c
  uint8_t reenter;  // +0x228 batch 1: the probe has a wall (W +0x11fc)
  uint8_t pad_229[0x7];
};
#pragma pack(pop)

#pragma pack(push, 1)
struct WallRunAnimEntryRequest {  // 0x4c bytes, ctor 0x140ee00 on 0x1413b30
  uint32_t type;  // +0x00 u32 global 0xb25d11c
  uint8_t size;  // +0x04 0x4c
  uint8_t base05[0x1c];  // TransitionData_InitBase 0x3674cd0 leaves +0x1d..+0x20 as they were
  uint8_t f21;  // +0x21
  uint8_t pad_22[0x2];  // +0x23 left as it was
  uint64_t wall_ref;  // +0x24 0x14140a0: EntityHandle_FromEntity of the wall entity
  Vec3 point;  // +0x2c wall entity frame
  Vec3 normal;  // +0x38 wall entity frame; (0, 0, 1) from the ctor
  uint32_t anim;  // +0x44 ToLedge: 0x2b2ad57
  uint32_t mode;  // +0x48 0: re-enter upward; 1: along the actor's flat forward (ToLedge leaves 0)
};
#pragma pack(pop)

// The engine side of the processor. graph = [cache+0x50].
struct WallRunAnimEntryCalls {
  // Base OnEnter 0x1413870 and base vf20 0x1413920.
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;  // 0x28a8970 entity: [e] +0, +0x70
  virtual void MoverWallAttach(uint32_t handle) = 0;  // 0x119f190(this, &out, handle)
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor)
  // Base OnExit 0x14138d0.
  virtual void ExitA8() = 0;  // [cache+0xa8] ? vf+0x58(o, 4)
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual void MoverFlagsClear() = 0;  // 0x119e210(actor)
  virtual const Mat4* ActorMatrix() = 0;  // [actor]; null: the identity 0x14a019980
  virtual float ActorScaleZ() = 0;  // [actor] +0x78, read only with a matrix
  virtual void WallInfo(const Vec3& normal, const Vec3& dir) = 0;  // 0xf331d0(actor, &normal, &dir, null)
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0f, 0)
  virtual float AnimLength() = 0;  // 0x28cc330(graph, 0)
  virtual float AnimTime() = 0;  // 0x28cc750(graph, 0)
  virtual float ActorEvent(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
  virtual launch::RootDelta FrameRoot() = 0;  // graph +0x53c rotation, +0x54c translation: this frame's root step
  virtual float HandReach() = 0;  // 0x1414080(cache): the wall run config's +0xb0
  // Handle_Get(graph +0x70), EntityRegistry_Lookup(0xba9da60): +0x400 and +0x3f0 (not null-checked).
  virtual void PlayingClip(float* length, float* phase) = 0;
  virtual launch::RootDelta Root(float t0, float t1) = 0;  // 0x28cbd60(graph, &out, t0, t1)
  virtual void Move(const Vec3& disp, const Vec3& facing) = 0;  // HeroState_Move 0x119e880(this, &disp, &facing, 0)
};

// The engine side of the driver. cam = HeroCameraManager [cache+0x108], not null-checked before OnExit.
struct WallRunAnimEntryLocalCalls : WallRunReentryCalls {
  // Base OnEnter 0x1414180, input vf20 0x1414470 and the wall frame vf19 0x14142d0, as in WallRunIdleLocalCalls.
  virtual float TimeInState() = 0;
  virtual bool CacheActionHeld(uint32_t hash) = 0;
  virtual Vec3 StickWorld(float* mag, float* angle) = 0;
  virtual void AbilityLock() = 0;
  virtual void CameraEnterFlags() = 0;
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;
  virtual void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) = 0;
  virtual void Cache2d8Enter() = 0;
  // Base OnExit 0x1414280.
  virtual void BaseExit() = 0;
  virtual void AbilityUnlock() = 0;
  virtual void Cache2d8Exit() = 0;
  virtual Vec3 CameraPoint() = 0;  // cam vf+0x120(cam, &tmp, 0) -> +0x30
  virtual void CameraBack(const Vec3& back) = 0;  // cam +0x13c = back, u16 +0x148 = 0
  virtual float Clearance() = 0;  // 0x1414020(cache)
  // HeroMoverManager [cache+0xf0]: 0x350d190(m, &v, 1, 0, 1, 0), 0x350d2f0(m, &v, 1, 0, 1), 0x350d030(m, &v, 1, 0, 1).
  virtual void Feet(const Vec3& v) = 0;
  virtual void RegisterEvent() = 0;  // 0x29b9ef0 of the callback 0x14100f0 (type [0x14ba5b4d0], flags 0x10101)
  virtual void CameraHintClear() = 0;  // with a camera manager: +0x13c..+0x147 = 0
  virtual void ManagerExit(float t) = 0;  // 0x14156a0: HeroMoverManager [cache+0xf0] vf+0x70(m, t)
  virtual float AnimLength() = 0;  // 0x28cc330(graph, 0)
  virtual float AnimTime() = 0;  // 0x28cc750(graph, 0)
  virtual float ActorEvent(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
  virtual float HandReach() = 0;  // 0x1414080(cache)
  virtual const Mat4* ActorMatrix() = 0;  // [actor]; null: the identity 0x14a019980
  virtual void CameraMove(const Vec3& target) = 0;  // 0x1061090(cam, 0, &target, 0)
  // The actor's HeroStateWallRunAnimEntry component (0xb25d0a0; u16 actor+0x88 ? Actor_FindComponent(+0x80) :
  // 0x29bea20(+0x58)), not null-checked.
  virtual const WallRunAnimEntry& Remote() = 0;
  virtual float RemoteTimeInPhase() = 0;  // State_TimeInPhase 0x3673d20(that component, 0)
  virtual float TmF7d4() = 0;  // 0x1136cb0(tm): tm +0x7d4
  virtual bool Fall() = 0;  // tm +0xb0 (TransitionFall 0x1103dc0)(tm, &zero3, 1, 0)
};

// The ctor 0x140ee00: type, size 0x4c, normal (0, 0, 1), the rest zero.
WallRunAnimEntryRequest NewAnimEntryRequest(uint32_t type_id);

// vf20 0x140eac0: the base wall frame 0x1413920, point, normal and dir to world, WallInfo(normal, dir).
void AnimEntryFrames(WallRunAnimEntry& p, WallRunAnimEntryCalls& c);
// vf11 0x140e870: the base OnEnter 0x1413870, the request, the base frame, dir (up; mode 1: the actor's flat
// forward) into the wall frame, vf20, the clip.
void AnimEntryOnEnter(WallRunAnimEntry& p, const WallRunAnimEntryRequest& q, WallRunAnimEntryCalls& c);
// vf13 0x14138d0 (the base OnExit).
void AnimEntryOnExit(WallRunAnimEntryCalls& c);
// 0x140f110(this, dt): start and end once; inside (start, end) the move to point + HandReach * normal by this
// frame's share of the root motion left to end (horizontal and vertical apart), facing the actor's forward;
// outside it the frame's root step length straight up, facing the forward turned by the step.
void AnimEntryMotion(WallRunAnimEntry& p, float dt, WallRunAnimEntryCalls& c);
// One processor of batch 1 0x140ed20: the motion with dt * time_scale.
void AnimEntryUpdate(WallRunAnimEntry& p, float dt, WallRunAnimEntryCalls& c);
// One processor of batch 2 0x140ed90 (0x1414140): vf20.
void AnimEntryRefresh(WallRunAnimEntry& p, WallRunAnimEntryCalls& c);

// vf19 0x140fb20: the base wall frame 0x14142d0, then point, normal and cam to world.
void AnimEntryDriverFrames(WallRunAnimEntryLocal& d, WallRunAnimEntryLocalCalls& c);
// vf11 0x140f740: the base OnEnter, the request, vf19, the camera point, the camera back 0.3 along the normal,
// the feet 0x14155f0 along the normal, the event callback.
void AnimEntryDriverOnEnter(WallRunAnimEntryLocal& d, const WallRunAnimEntryRequest& q,
                            WallRunAnimEntryLocalCalls& c);
// vf12 0x140f960: once the processor's phase time reaches its end (0x140f0e0), back into the wall run on the
// probe's wall (vf22 0x1414610, forward -normal, the processor's dir, min speed 8 tm +0x7d4) when batch 1 saw
// it, else Fall.
bool AnimEntryDriverCheckTransitions(WallRunAnimEntryLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                                     WallRunAnimEntryLocalCalls& c);
// vf13 0x140fad0: the base OnExit, the camera hint cleared, ManagerExit(4).
void AnimEntryDriverOnExit(WallRunAnimEntryLocalCalls& c);
// 0x14100f0 -> 0x1410100(this, value): the camera hint toward point + (HandReach + 0.3) normal, or the actor once
// past min(window_end, length) + 0.07, by value / time left.
void AnimEntryDriverEvent(WallRunAnimEntryLocal& d, float value, WallRunAnimEntryLocalCalls& c);
// One driver of batch 1 0x140fd90: window_end once, then the probe's wall as the re-entry target.
void AnimEntryDriverUpdate(WallRunAnimEntryLocal& d, const WallRunProbe& W, WallRunAnimEntryLocalCalls& c);
// One driver of batch 2 0x1410030 (0x1415710): vf19.
void AnimEntryDriverRefresh(WallRunAnimEntryLocal& d, WallRunAnimEntryLocalCalls& c);

static_assert(offsetof(WallRunAnimEntry, batch_flags) == 0x25);
static_assert(offsetof(WallRunAnimEntry, state_flags) == 0xe8);
static_assert(offsetof(WallRunAnimEntry, cache) == 0xf0);
static_assert(offsetof(WallRunAnimEntry, wall_handle) == 0x100);
static_assert(offsetof(WallRunAnimEntry, to_local) == 0x144);
static_assert(offsetof(WallRunAnimEntry, anim) == 0x188);
static_assert(offsetof(WallRunAnimEntry, first) == 0x194);
static_assert(offsetof(WallRunAnimEntry, l_point) == 0x198);
static_assert(offsetof(WallRunAnimEntry, normal) == 0x1bc);
static_assert(offsetof(WallRunAnimEntry, dir) == 0x1d4);
static_assert(sizeof(WallRunAnimEntry) == 0x1e0);
static_assert(offsetof(WallRunAnimEntryLocal, tm) == 0x110);
static_assert(offsetof(WallRunAnimEntryLocal, cache) == 0x128);
static_assert(offsetof(WallRunAnimEntryLocal, wall_handle) == 0x140);
static_assert(offsetof(WallRunAnimEntryLocal, base_held) == 0x1d4);
static_assert(offsetof(WallRunAnimEntryLocal, reenter_handle) == 0x1d8);
static_assert(offsetof(WallRunAnimEntryLocal, point) == 0x1e0);
static_assert(offsetof(WallRunAnimEntryLocal, l_normal) == 0x204);
static_assert(offsetof(WallRunAnimEntryLocal, l_cam) == 0x21c);
static_assert(offsetof(WallRunAnimEntryLocal, reenter) == 0x228);
static_assert(sizeof(WallRunAnimEntryLocal) == 0x230);
static_assert(offsetof(WallRunAnimEntryRequest, wall_ref) == 0x24);
static_assert(offsetof(WallRunAnimEntryRequest, anim) == 0x44);
static_assert(sizeof(WallRunAnimEntryRequest) == 0x4c);

}  // namespace msm2::wallrun
