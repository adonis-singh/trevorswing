// MSM2 HeroStateWallRunTopMount, the climb over a low ledge at the top of a wall run onto the roof (requested by
// TryTopMount, HeroTransitionManager +0x5f0 0x11295d0, from the wall run's CheckTransitions). The processor
// Hero::HeroStateWallRunTopMount (ClassInfo 0xb25fac0, 0x1b8 bytes, vtable 0x546de38, parent HeroStateLedgePathBase)
// plays clip 0x37f21edf synced to a basis at the ledge point facing into the wall: the clip root between the clip
// times t_start and t_end is mapped so that bone 0xbc899af4 at t_start sits on the basis; before t_start the hero
// closes in on that pose, after t_end the clip moves it on the roof. A sweep down from above the basis finds the
// roof, and the vertical step follows it. The driver Hero::HeroStateWallRunTopMountLocal (ClassInfo 0xb25fbc0,
// 0x150 bytes, vtable 0x546df60) holds the camera mode and, at the clip's end, jumps, runs or idles.
// RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/math.h"
#include "msm2/state_air_crest.h"
#include "msm2/wallprobe.h"

namespace msm2::wallrun {

struct WallRunTopMount {  // 0x1b8 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18 the batches pass dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the batches skip the processor unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xca];
  uint64_t cache;  // +0xf0 HeroPointerCache
  uint8_t pad_f8[0x8];
  const state::LedgeRef* ledge;  // +0x100 HeroStateLedgePathBase OnEnter 0x12182b0 from the request's handle, t, flag
  uint8_t pad_108[0x10];
  uint32_t sweep;  // +0x118 ground sweep handle, 0xffff for none
  Mat4 basis;  // +0x11c BasisFromDirPos(ledge point, -ledge normal, (0, 1, 0)), every frame
  Vec3 ground;  // +0x15c the sweep's hit in the basis
  uint8_t ground_done;  // +0x168 the sweep came back
  uint8_t ground_hit;  // +0x169 ... with a hit
  uint8_t pad_16a[0x2];
  Mat4 bone_inv;  // +0x16c InverseRigid(bone 0xbc899af4 of the clip at t_start)
  float t_start;  // +0x1ac clip range 0x2bb08463 (0.15 when negative)
  float t_end;  // +0x1b0 clip range 0xafea2dde (the clip length when negative or NaN; 0.35 without the clip)
  uint8_t pad_1b4[0x4];
};

struct WallRunTopMountLocal {  // 0x150 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  uint8_t pad_18[0xf8];
  uint64_t tm;  // +0x110 HeroTransitionManager
  uint8_t pad_118[0x10];
  uint64_t cache;  // +0x128 HeroPointerCache
  uint8_t pad_130[0x18];
  float anim_end;  // +0x148 clip range 0x3bff28c9 (1e30 without the clip or below 0)
  uint8_t pad_14c[0x4];
};

#pragma pack(push, 1)
struct WallRunTopMountData {  // 0x3c bytes, ctor 0x1434e90 on the LedgePath base 0x1218770
  uint32_t type;  // +0x00 u32 global 0xb25fb3c
  uint8_t size;  // +0x04 0x3c
  uint8_t base05[0x1e];  // TransitionData_InitBase 0x3674cd0
  uint8_t handle[8];  // +0x23 0x1218970: EntityHandle_FromEntity of the ledge entity
  uint8_t offset[0xc];  // +0x2b 0 from the ctor
  float t;  // +0x37 the contour's t
  uint8_t flag;  // +0x3b the contour's flag != 0
};
#pragma pack(pop)

// The mount (HeroTransitionManager +0x300 0x1113130) TryTopMount asks for when the ledge is 0.6 or more above.
// Only these fields are written; called (tm, &data, 0, 0, 0).
struct WallRunMountData {
  uint32_t id;  // +0x00 contour id
  Vec3 side;  // +0x04 contour dir
  Vec3 point;  // +0x10 contour pos
  float t;  // +0x28 contour t
  uint8_t flag;  // +0x3c contour flag != 0
  // +0x44 u16 1, +0x46 0, +0x48 u32 0
};

// TryTopMount's engine side. tm is the HeroTransitionManager, W the wall probe [cache+0x290].
struct WallRunTopMountTryCalls {
  // 0xf508d0(W): the probe collection 0xf4fd90, then &W->contour[0].result (+0x1aac).
  virtual const wallprobe::ContourResult& ProbeLedge() = 0;
  virtual float TrackerF128() = 0;  // [[cache+0x250]+0x128], not null-checked
  virtual uint8_t Tm7ff() = 0;  // tm +0x7ff
  // [tm+0x48]+0x50 input: 0x29e1050 for action 0x5f911068, Input_AnalogAbove 0x29df9b0(o, e, 0); false without.
  virtual bool RollAnalog() = 0;
  virtual bool RollPressed() = 0;  // HeroButtonCache_Pressed 0x1056720([tm+0x60], 0x5f911068, 0.3, 0, 0)
  // tm +0x600 TransitionJumpOverLedge 0x1129910(speed, id, t, flag, anim).
  virtual bool JumpOverLedge(float speed, uint32_t id, float t, uint8_t flag, uint32_t anim) = 0;
  // 0x28a8970(&contour) resolves the contour's handle; 0x1218970 writes data +0x23 from it.
  virtual void LedgeHandle(WallRunTopMountData& d, const wallprobe::ContourResult& c) = 0;
  // [tm+0x50] vf+0x50(0xb25fac0, &d): HeroStateWallRunTopMount.
  virtual bool RequestTopMount(const WallRunTopMountData& d) = 0;
  virtual double Now() = 0;  // double global 0xc10e6e0
  virtual void SetTmA80(double v) = 0;  // tm +0xa80
  virtual bool Mount(const WallRunMountData& d) = 0;  // tm +0x300 0x1113130(&d, 0, 0, 0)
  virtual bool TmE38() = 0;  // [tm+0x50] +0xe38
  virtual void ConsumeGrab() = 0;  // HeroButtonCache_Consume 0x1056b90([tm+0x60], 0xd69724b0, 0, 0, 0)
};

// The engine side of the processor. The graph is [cache+0x50], the mover [cache+0xf8].
struct WallRunTopMountCalls {
  // HeroStateLedgePathBase OnEnter 0x12182b0: sets ledge (+0x100) and the base fields.
  virtual void LedgePathOnEnter(WallRunTopMount& p, const WallRunTopMountData& d) = 0;
  virtual void LedgePathOnExit() = 0;  // 0x12183f0
  virtual void A8Enter() = 0;  // [cache+0xa8] vf+0x50(o, 4), not null-checked
  virtual void A8Exit() = 0;  // [cache+0xa8] vf+0x58(o, 4); nothing without
  virtual void ProcFlags() = 0;  // HeroState_SetProcFlags 0x119e120(this, 1)
  // 0x28ce180(graph, &h, anim, 1), EntityRegistry_Lookup 0x28b6720(0xba9da60, h); null without. ClipDone
  // 0x28cc150(graph, h) follows either way.
  virtual const void* ClipFind(uint32_t anim) = 0;
  virtual void ClipDone() = 0;
  virtual float ClipLength(const void* clip) = 0;  // +0x400
  virtual float ConfigRange(const void* clip, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  // 0x28da300(clip, out, actor (null unless its +0x5f is 0), t, 0xbc899af4, 0x2af4760()).
  virtual Mat4 SampleBone(const void* clip, float t) = 0;
  virtual void GraphReset() = 0;  // 0x28cb150(graph, 0)
  virtual void GraphTag() = 0;  // 0x28ce990(graph, 0xe2e03384, 0x25270fc4)
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0f, 0)
  virtual void Advance(float dt) = 0;  // 0x29ba030(this, 0xb25fac0, 0, dt)
  // Ready 0x2beead0(&sweep). Coll_GetResult 0x2beea10(&sweep): the result, 0 without a hit; it consumes the
  // handle. CollResult_HitPosition 0x2bf1a40(result, 0).
  virtual bool SweepReady(uint32_t handle) = 0;
  virtual uint64_t SweepResult(uint32_t* handle) = 0;
  virtual Vec3 SweepHitPosition(uint64_t result) = 0;
  // Query 0x2bcdee0(6) on the actor (0x2bd6cd0(q, 0), 0x2bd6bc0(q, actor), q +0x14 bit 0 cleared), then
  // Coll_IssueSweep([0x9f57530], &out, &q, &from, &to, 0.2, 2, "UpdateGroundQuery"); returns out.
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to) = 0;
  virtual float LayerTime() = 0;  // 0x28cc750(graph, 0)
  virtual const Mat4* ActorMatrix() = 0;  // [actor]; null: the identity 0x14a019980
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760(this)
  virtual Vec3 RootStep() = 0;  // 0x425ee0(graph, &out): out +0x14, this frame's root translation
  virtual launch::RootDelta Root(float t0, float t1) = 0;  // 0x28cbd60(graph, &out, t0, t1): out +4
  virtual void MoverRelease() = 0;  // mover +0x77c &= 0xffffff5f, +0x154 &= ~1
  virtual void Move(const Vec3& step, const Vec3& facing) = 0;  // MoverStandard_Move 0x35145b0(mover, &step, &facing, 0, 0)
};

// The engine side of the driver.
struct WallRunTopMountLocalCalls {
  virtual void LedgePathOnEnter(const WallRunTopMountData& d) = 0;  // HeroStateLedgePathBaseLocal OnEnter 0x1218fe0
  virtual void LedgePathOnExit() = 0;  // 0x1219040
  virtual void CameraEnter() = 0;  // [cache+0x108]: +0xd0 |= 0xa0, +0x80 = 1, +0x84 = 2 (not null-checked)
  virtual void CameraExit() = 0;  // [cache+0x108] +0xd0 &= 0x5f; nothing without
  virtual const void* ClipFind(uint32_t anim) = 0;  // as WallRunTopMountCalls::ClipFind
  virtual void ClipDone() = 0;
  virtual float ConfigRange(const void* clip, uint32_t hash) = 0;
  virtual float LayerTime() = 0;  // 0x28cc750(graph, 0)
  virtual bool LayerPlaying() = 0;  // (graph +0xa0 & 1) && !(graph +0xa8 & 1)
  virtual bool GroundJump() = 0;  // tm +0x2a8 TransitionGroundJump 0x110f620(0, 0, 0, 0, 0.2)
  virtual bool Run() = 0;  // tm +0x70 0x1103340(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool Idle() = 0;  // tm +0x68 0x1103080(1, 0, 0, 1, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
};

// 0x11295d0 (tm, normal, &vel_dir, speed, low): JumpOverLedge onto the probed ledge when fast, else TopMount when
// it is less than 0.6 up, else the mount. normal is not read.
bool TryTopMount(const Vec3& vel_dir, float speed, bool low, uint32_t type_id, WallRunTopMountTryCalls& c);

// 0x1434e90 on 0x1218770 (the base's handle calls 0x34d2b30 / 0x34d2f80 leave it zero).
WallRunTopMountData NewTopMountData(uint32_t type_id);

// 0x1434d30 per processor: the basis from the ledge.
void TopMountBasis(WallRunTopMount& p);
// 0x1434970 (vf11).
void TopMountOnEnter(WallRunTopMount& p, const WallRunTopMountData& d, WallRunTopMountCalls& c);
// 0x1434c40 (vf13).
void TopMountOnExit(WallRunTopMount& p, WallRunTopMountCalls& c);
// 0x1435140(this, &out, t): the clip root at clip time t on the basis.
Mat4 TopMountRootAt(const WallRunTopMount& p, float t, WallRunTopMountCalls& c);
// 0x14352b0(this, dt): the ground sweep, the step and facing, the move.
void TopMountMotion(WallRunTopMount& p, float dt, WallRunTopMountCalls& c);
// One processor of the batch 0x1434cc0: the motion with dt * time_scale. Both batches skip inactive processors.
void TopMountUpdate(WallRunTopMount& p, float dt, WallRunTopMountCalls& c);
// One processor of the batch 0x1434d30.
void TopMountBasisUpdate(WallRunTopMount& p);

// 0x1435dd0 (vf11).
void TopMountLocalOnEnter(WallRunTopMountLocal& d, const WallRunTopMountData& q, WallRunTopMountLocalCalls& c);
// 0x1435ea0 (vf12): wait for the clip, then jump, run or idle.
bool TopMountCheckTransitions(const WallRunTopMountLocal& d, WallRunTopMountLocalCalls& c);
// 0x1436000 (vf13).
void TopMountLocalOnExit(WallRunTopMountLocal& d, WallRunTopMountLocalCalls& c);

static_assert(offsetof(WallRunTopMount, batch_flags) == 0x25);
static_assert(offsetof(WallRunTopMount, cache) == 0xf0);
static_assert(offsetof(WallRunTopMount, ledge) == 0x100);
static_assert(offsetof(WallRunTopMount, sweep) == 0x118);
static_assert(offsetof(WallRunTopMount, basis) == 0x11c);
static_assert(offsetof(WallRunTopMount, ground) == 0x15c);
static_assert(offsetof(WallRunTopMount, ground_done) == 0x168);
static_assert(offsetof(WallRunTopMount, bone_inv) == 0x16c);
static_assert(offsetof(WallRunTopMount, t_start) == 0x1ac);
static_assert(sizeof(WallRunTopMount) == 0x1b8);
static_assert(offsetof(WallRunTopMountLocal, tm) == 0x110);
static_assert(offsetof(WallRunTopMountLocal, cache) == 0x128);
static_assert(offsetof(WallRunTopMountLocal, anim_end) == 0x148);
static_assert(sizeof(WallRunTopMountLocal) == 0x150);
static_assert(offsetof(WallRunTopMountData, handle) == 0x23);
static_assert(offsetof(WallRunTopMountData, t) == 0x37);
static_assert(sizeof(WallRunTopMountData) == 0x3c);

}  // namespace msm2::wallrun
