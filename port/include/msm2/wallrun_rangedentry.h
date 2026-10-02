// MSM2 HeroStateWallRunRangedEntry, the jump from a ledge grab onto a wall below or above it: TransitionWallRunLedge
// (TM +0x610 0x112a1f0, called by TransitionLedgeGrab for a hunter ledge entry) sweeps the way to the ledge's wall
// and requests a WallRunMove when the wall is close and level, else this state with a clip pair by height and
// side. The processor Hero::HeroStateWallRunRangedEntry (ClassInfo 0xb24c440, 0x210 bytes) plays clip 1 warped
// (0x28c7f70) to a launch point beside the wall, then clip 2 along the line from there to the ledge, with two
// web lines on the clip's events; the driver Hero::HeroStateWallRunRangedEntryLocal (ClassInfo 0xb24c540) goes
// into a wall run when clip 2 has played to its AllowEarlyTransition time, else falls. RE notes:
// docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/anim_warp.h"
#include "msm2/ledge.h"
#include "msm2/math.h"
#include "msm2/wallrun_reentry.h"

namespace msm2::wallrun {

struct WallRunRangedEntry {  // 0x210 bytes, ctor 0x1346e70
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18 batch 1 passes dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the batches skip the processor unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter 0x3673ab0 sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x6];
  uint64_t cache;  // +0xf0 HeroPointerCache
  uint8_t pad_f8[0x8];
  uint32_t wall_handle;  // +0x100 request +0x2c
  Mat4 to_world;  // +0x104 the wall entity's matrix, rows over its scale (0x1347230)
  Mat4 to_local;  // +0x144 Inverse(to_world)
  Vec3 launch;  // +0x184 where clip 1 lands (0x1346fb0)
  Vec3 l_launch;  // +0x190
  Vec3 target;  // +0x19c the request's point, 0.5 out along the normal after the setup
  Vec3 l_target;  // +0x1a8 request +0x34
  Vec3 normal;  // +0x1b4
  Vec3 l_normal;  // +0x1c0 request +0x40
  uint8_t side;  // +0x1cc the target is in front of the actor along the normal
  uint8_t pad_1cd[0x3];
  uint32_t line[2];  // +0x1d0 web lines ([cache+0x2e8]) of hands 1 and 0, 0 without
  Vec3 line_target;  // +0x1d8 target + (0, 1, 0)
  Vec3 l_line_target;  // +0x1e4
  uint8_t event[2];  // +0x1f0 the clip events asking for lines 1 / 0
  uint8_t pad_1f2[0x2];
  uint32_t anim1;  // +0x1f4 request +0x24
  uint32_t anim2;  // +0x1f8 request +0x28
  uint32_t playing;  // +0x1fc
  float anim1_length;  // +0x200 0 without the clip
  float anim2_length;  // +0x204
  float end_time;  // +0x208 clip 2's AllowEarlyTransition (0x3bff28c9), its length below 0, 5 without the clip
  float rate;  // +0x20c clip 1's play rate
};

struct WallRunRangedEntryLocal {  // driver
  uint8_t pad_0[0x25];
  uint8_t batch_flags;  // +0x25 the batch skips the driver unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8
  uint8_t state_e9;  // +0xe9
  uint8_t pad_ea[0x16];
  uint8_t drv_100;  // +0x100 StateDriverBase::OnEnter 0x3678b70: request +0x21
  uint8_t pad_101[0x3f];
  uint32_t wall_handle;  // +0x140 request +0x2c
  Vec3 l_point;  // +0x144 request +0x34
  Vec3 l_normal;  // +0x150 request +0x40
  uint8_t f15c;  // +0x15c 0
  uint8_t b4;  // +0x15d request +0x4c
};

#pragma pack(push, 1)
struct WallRunRangedEntryData {  // 0x50 bytes, ctor 0x1346db0 on 0x119e0f0
  uint32_t type;  // +0x00 u32 global 0xb24c4bc
  uint8_t size;  // +0x04 0x50
  uint8_t base05[0x1c];
  uint8_t f21;  // +0x21 State::OnEnter: -> state_e9
  uint8_t pad_22[0x2];
  uint32_t anim1;  // +0x24
  uint32_t anim2;  // +0x28
  uint64_t wall_ref;  // +0x2c EntityHandle
  Vec3 point;  // +0x34 the ledge point + (0, 1, 0) in the wall entity's space
  Vec3 normal;  // +0x40 the ledge's outward normal in the wall entity's space
  uint8_t b4;  // +0x4c the ledge grab's flags bit 4
  uint8_t pad_4d[0x3];
};
#pragma pack(pop)

// The engine side of TransitionWallRunLedge 0x112a1f0.
struct WallRunLedgeTransitionCalls {
  virtual bool Blocked() = 0;  // tm +0x7c0 bit 22
  virtual Vec3 Hero() = 0;  // tm +0x710
  // sweepNow 0x2c00950([0x9f57530], &query, &from, &to, radius, "...TransitionWallRunLedge..."), the query
  // 0x2bcdee0(3) without the actor: 0 without a hit, else an id for HitFlags.
  virtual int Sweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual uint8_t HitFlags(int hit) = 0;  // CollResult_HitFlags 0x2bf1880(result, 0)
  // EntityHandle_Resolve 0x34d2d20(&e.handle) -> 0x35357e0 -> *0x29ba730: the ledge entity's handle, 0 without.
  virtual uint32_t LedgeHandle(uint64_t handle) = 0;
  virtual uint64_t WallRef(uint32_t handle) = 0;  // EntityHandle_FromEntity 0x34d2ea0(0x28a8970(handle))
  virtual Vec3 ToEntityPoint(const Vec3& p, uint32_t handle) = 0;  // 0x35361d0
  virtual Vec3 ToEntity(const Vec3& v, uint32_t handle) = 0;  // 0x3535ac0
  virtual bool TmF7d0Bit12() = 0;  // tm +0x7d0 bit 12
  // Ctor 0x14204d0, 0x14140a0, 0x14206e0, +0x68 / +0x6d / +0x70, [tm+0x50] vf+0x50(0xb25edc0, &q).
  virtual bool RequestWallRun(const WallRunReentry& q) = 0;
  virtual void WallRunTaken() = 0;  // [[tm+0x658]+0x60] vf+0x50(0x18, 2, 0.5)
  virtual bool Request(const WallRunRangedEntryData& q) = 0;  // [tm+0x50] vf+0x50(0xb24c440, &q)
};

// The engine side of the processor.
struct WallRunRangedEntryCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;  // 0x28a8970 entity: [e] +0, +0x70
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor)
  virtual void MoverFlagsClear() = 0;  // 0x119e210(actor)
  virtual void MoverWallAttach(uint32_t handle) = 0;  // 0x119f190(this, &out, handle)
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual void BaseExit() = 0;  // StateProcessorBase::vf13 0x3674a80
  // 0x28ce180(graph, &h, anim, 0) -> EntityRegistry_Lookup: the clip's length (+0x400); false without the clip.
  virtual bool ClipLength(uint32_t anim, float* length) = 0;
  virtual float ConfigRange(uint32_t anim, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0f, 0)
  virtual void AnimRate(float rate) = 0;  // 0x28ce590(graph, rate, 0)
  virtual void RegisterEvents() = 0;  // 0x29b9ef0 twice: 0x1347190 on [0xba461d0], 0x13471c0 on [0xba461e8]
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760
  virtual float LayerTime() = 0;  // 0x28cc750(graph, 0)
  virtual bool GraphA0Bit() = 0;  // graph +0xa0 bit 0
  virtual bool GraphA8Bit() = 0;  // graph +0xa8 bit 0
  virtual bool Warp(const anim::WarpRequest& r, Vec3* disp, Vec3* facing) = 0;  // 0x28c7f70(graph, .., 0, &r)
  virtual Vec3 LayerRoot(float t0, float t1) = 0;  // 0x28cbd60(graph, &out, t0, t1): out +0x14
  virtual Vec3 LayerRootPosition() = 0;  // graph +0x5c4
  virtual Vec3 FrameRootTranslation() = 0;  // graph +0x54c
  virtual void Move(const Vec3& disp, const Vec3& facing, bool warped) = 0;  // MoverStandard_Move 0x35145b0(.., 0)
  virtual bool WebLines() = 0;  // [cache+0x50] and [cache+0x2e8] are set
  virtual void StartLine(uint32_t* line, int hand) = 0;  // 0xaac7a0(web, line, 3, hand, 0, 0, 0)
  virtual void AimLine(uint32_t line, uint32_t entity, const Vec3& point) = 0;  // 0xab5290(web, line, entity, &p, 0)
  virtual void ReleaseLine(uint32_t* line) = 0;  // 0xab25e0(web, line, 0, 0), which sets *line = 0
};

// The engine side of the driver.
struct WallRunRangedEntryLocalCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual void CameraEnter() = 0;  // [cache+0x108] +0x80 = 1, +0x84 = 2 (not null-checked)
  virtual bool TryWallRun(uint32_t flags) = 0;  // tm +0x5c8 (TransitionWallRun)(flags, 0, 0, 0.0f)
  virtual bool TryFall() = 0;  // tm +0xb0(&(0, 0, 0), 1, 0)
  virtual void BaseLocalExit() = 0;  // HeroStateBaseLocal_OnExit 0x119f330
  virtual void CameraExit() = 0;  // [cache+0x108] +0x3a8 0xf7bfc0(1) when set
  virtual void HunterExit() = 0;  // WallHunter [cache+0x288] 0xf5dfe0 when set
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;  // 0x28a8970 entity: [e] +0, +0x70
  virtual void WallInfo(const Vec3& normal, const Vec3& up) = 0;  // 0xf331d0(actor, &normal, &up, null)
  virtual void HunterNormal(const Vec3& n) = 0;  // WallHunter [cache+0x288] 0xf640c0(hunter, &n) when set
};

// 0x112a1f0(tm, &e, radius, height, b4).
bool TransitionWallRunLedge(const ledge::Entry& e, float radius, float height, bool b4, uint32_t type_id,
                            WallRunLedgeTransitionCalls& c);
// The ctor 0x1346db0.
WallRunRangedEntryData NewRangedEntryData(uint32_t type_id);

// 0x1347690: the world vectors from the local ones.
void RangedEntryToWorld(WallRunRangedEntry& p);
// 0x13473d0: the local vectors from the world ones.
void RangedEntryToLocal(WallRunRangedEntry& p);
// 0x1346fb0: the target out along the normal, the side, the launch point and clip 1's rate.
void RangedEntrySetup(WallRunRangedEntry& p, WallRunRangedEntryCalls& c);
// 0x1346820 (vf11).
void RangedEntryOnEnter(WallRunRangedEntry& p, const WallRunRangedEntryData& q, WallRunRangedEntryCalls& c);
// 0x1346b90 (vf13).
void RangedEntryOnExit(WallRunRangedEntry& p, WallRunRangedEntryCalls& c);
// 0x1347ac0(this, dt).
void RangedEntryMotion(WallRunRangedEntry& p, WallRunRangedEntryCalls& c);
// 0x1347f40(this, dt, clear): the web lines from the event flags.
void RangedEntryLines(WallRunRangedEntry& p, bool clear, WallRunRangedEntryCalls& c);
// 0x1347190(this, ev) with ev +0x138, 0x13471c0.
void RangedEntryLineEvent(WallRunRangedEntry& p, int value);
void RangedEntryLineEventEnd(WallRunRangedEntry& p);
// One processor of batch 1 0x1346c10 (clip 2 once clip 1 has ended, the motion, the lines) and of batch 2
// 0x1346d30 (the frames).
void RangedEntryUpdate(WallRunRangedEntry& p, WallRunRangedEntryCalls& c);
void RangedEntryRefresh(WallRunRangedEntry& p, WallRunRangedEntryCalls& c);
// 0x13471e0: clip 2 playing and the layer time at least end_time.
bool RangedEntryDone(const WallRunRangedEntry& p, WallRunRangedEntryCalls& c);

// 0x1348100 (vf11).
void RangedEntryLocalOnEnter(WallRunRangedEntryLocal& d, const WallRunRangedEntryData& q,
                             WallRunRangedEntryLocalCalls& c);
// 0x13481a0 (vf12, p = 0x119f3f0(driver)).
bool RangedEntryCheckTransitions(const WallRunRangedEntryLocal& d, const WallRunRangedEntry& p,
                                 WallRunRangedEntryCalls& pc, WallRunRangedEntryLocalCalls& c);
// 0x1348260 (vf13).
void RangedEntryLocalOnExit(WallRunRangedEntryLocalCalls& c);
// One driver of the batch 0x1348300 (0x13483c0): the wall normal to world for the wall info and the hunter.
void RangedEntryDriverFrame(const WallRunRangedEntryLocal& d, WallRunRangedEntryLocalCalls& c);

static_assert(offsetof(WallRunRangedEntry, batch_flags) == 0x25);
static_assert(offsetof(WallRunRangedEntry, state_flags) == 0xe8);
static_assert(offsetof(WallRunRangedEntry, cache) == 0xf0);
static_assert(offsetof(WallRunRangedEntry, wall_handle) == 0x100);
static_assert(offsetof(WallRunRangedEntry, to_world) == 0x104);
static_assert(offsetof(WallRunRangedEntry, launch) == 0x184);
static_assert(offsetof(WallRunRangedEntry, l_normal) == 0x1c0);
static_assert(offsetof(WallRunRangedEntry, side) == 0x1cc);
static_assert(offsetof(WallRunRangedEntry, line) == 0x1d0);
static_assert(offsetof(WallRunRangedEntry, l_line_target) == 0x1e4);
static_assert(offsetof(WallRunRangedEntry, event) == 0x1f0);
static_assert(offsetof(WallRunRangedEntry, anim1) == 0x1f4);
static_assert(offsetof(WallRunRangedEntry, rate) == 0x20c);
static_assert(sizeof(WallRunRangedEntry) == 0x210);
static_assert(offsetof(WallRunRangedEntryLocal, batch_flags) == 0x25);
static_assert(offsetof(WallRunRangedEntryLocal, drv_100) == 0x100);
static_assert(offsetof(WallRunRangedEntryLocal, wall_handle) == 0x140);
static_assert(offsetof(WallRunRangedEntryLocal, b4) == 0x15d);
static_assert(offsetof(WallRunRangedEntryData, anim1) == 0x24);
static_assert(offsetof(WallRunRangedEntryData, wall_ref) == 0x2c);
static_assert(offsetof(WallRunRangedEntryData, normal) == 0x40);
static_assert(offsetof(WallRunRangedEntryData, b4) == 0x4c);
static_assert(sizeof(WallRunRangedEntryData) == 0x50);

}  // namespace msm2::wallrun
