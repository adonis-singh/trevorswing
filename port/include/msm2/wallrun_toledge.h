// MSM2 HeroStateWallRunToLedge, the climb from a wall run onto the ledge above it (requested by
// TransitionWallRunToLedge 0x1129840, HTM +0x5f8): the hero moves by the clip's root motion; the processor
// Hero::HeroStateWallRunToLedge (0xb25f6c0, 0x1d8 bytes, vtable 0x546d7c8) aligns the clip to the ledge and sets
// its rate, the driver Hero::HeroStateWallRunToLedgeLocal (0x240 bytes, vtable 0x546d898) keeps the camera on the
// predicted end pose and picks the exit. RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/ledge.h"
#include "msm2/math.h"
#include "msm2/wallprobe_contour.h"

namespace msm2::wallrun {

struct WallRunToLedgeLocal {  // 0x240 bytes, ctor 0x1432e30
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10 component actor (transform at [+0])
  float time_scale;  // +0x18
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the update 0x1432ac0 skips the driver unless bit 0 is set and bit 1 clear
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
  Mat4 to_local;  // +0x184 world -> wall frame rotation rows (+0x184/+0x194/+0x1a4)
  Vec3 base_stick_dir;  // +0x1c4 0x1414470
  float base_stick_mag;  // +0x1d0 0x1414470
  uint8_t base_held;  // +0x1d4 0x1414470
  uint8_t pad_1d5[0x3];
  uint32_t fx[5];  // +0x1d8 0xffff from the ctor
  uint8_t entry;  // +0x1ec the update's rays found a wall for HeroStateWallRunAnimEntry
  uint8_t pad_1ed[0x3];
  uint32_t entry_handle;  // +0x1f0 that wall's entity
  Vec3 entry_point;  // +0x1f4
  Vec3 entry_normal;  // +0x200
  uint32_t ledge_handle;  // +0x20c request +0x48
  Vec3 cam_point;  // +0x210 camera hint target (world)
  Vec3 l_cam_point;  // +0x21c the same in the wall frame
  float ledge_t;  // +0x228 request +0x50
  uint8_t ledge_flag;  // +0x22c request +0x54
  uint8_t pad_22d[0x3];
  float window_end;  // +0x230 1e30 at OnEnter; the update sets the clip event 0x3bff28c9 (100 when negative)
  uint32_t alt_handle;  // +0x234 the update's ledge query result, used by JumpOverLedge once alt_found
  float alt_t;  // +0x238
  uint8_t alt_flag;  // +0x23c
  uint8_t alt_found;  // +0x23d
  uint8_t f23e;  // +0x23e 1 at OnEnter
  uint8_t pad_23f;
};

// The processor; its base is HeroStateWallRunBase (OnEnter 0x1413870, OnExit 0x14138d0, vf20 0x1413920).
struct WallRunToLedgeRemote {  // 0x1d8 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25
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
  uint32_t ledge_handle;  // +0x188 request +0x48
  float ledge_t;  // +0x18c request +0x50
  uint8_t ledge_flag;  // +0x190 request +0x54: the ledge tangent is reversed
  uint8_t pad_191[0x3];
  float land;  // +0x194 clip range 0xafea2dde (0.15 when negative)
  Mat4 align;  // +0x198 InverseRigid(bone at land) * L * Inverse(L), L the ledge frame at OnEnter
};

#pragma pack(push, 1)
struct WallRunToLedgeRequest {  // 0x58 bytes, ctor 0x1431860
  uint32_t type;  // +0x00 u32 global 0xb25f73c
  uint8_t size;  // +0x04 0x58
  uint8_t base05[0x1c];  // +0x05 TransitionData base 0x3674cd0: zero, except +0x1d..+0x20 not written
  uint8_t f21;  // +0x21
  uint8_t pad_22[0x2];  // +0x22 zero, +0x23 not written
  uint64_t wall_ref;  // +0x24 wall entity reference (0 from the ctor; TransitionWallRunToLedge leaves it)
  Vec3 point;  // +0x2c
  Vec3 normal;  // +0x38 the wall run's normal ((0, 0, 1) from the ctor)
  uint32_t anim;  // +0x44 0xd26af11c
  uint64_t ledge_ref;  // +0x48 the probe's ledge entity
  float ledge_t;  // +0x50
  uint8_t ledge_flag;  // +0x54
  uint8_t pad_55[0x3];
};
#pragma pack(pop)

// The ledge frame 0x1431c60 and the pose 0x1431b00 on the processor, called by both sides.
struct WallRunToLedgeFrameCalls {
  virtual uint64_t LedgeEntity(uint32_t handle) = 0;  // 0x28a8970(&handle); 0 without
  // Component LedgePath (0xb1f8b70): u16 e+0x88 ? Actor_FindComponent(e+0x80) : 0x29bea20(e+0x58).
  virtual bool LedgePathComponent(uint64_t entity) = 0;
  virtual const ledge::CurveXform* EntityXform(uint64_t entity) = 0;  // [entity]; null without
  virtual const Mat4* ActorMatrix() = 0;  // [actor]; null: the identity 0x14a019980
  virtual launch::RootDelta GraphRoot(float t0, float t1) = 0;  // 0x28cbd60([cache+0x50], &out, t0, t1)
};

// The engine side of the processor.
struct WallRunToLedgeRemoteCalls : WallRunToLedgeFrameCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;  // 0x28a8970 entity: [e] +0, +0x70
  virtual void MoverWallAttach(uint32_t handle) = 0;  // 0x119f190(this, &out, handle)
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor): MoverStandard +0x77c |= 0xa0
  virtual void MoverFlagsClear() = 0;  // MoverStandard +0x77c &= ~0xa0
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual void ExitA8() = 0;  // [cache+0xa8] ? vf+0x58(o, 4)
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request(g, &h, anim, 0, -1.0f, 0)
  virtual void WallInfo(const Vec3& normal, const Vec3& vel_dir) = 0;  // 0xf331d0(actor, &normal, &vel_dir, null)
  virtual void MoverAnimFlag(bool on) = 0;  // [cache+0xf8] +0x154 bit 0 (cleared only with a mover)
  virtual uint64_t CurrentClip() = 0;  // EntityRegistry_Lookup(0x14ba9da60, Handle_Get(graph +0x70))
  virtual float ClipRange(uint64_t clip, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  // 0x28da300(clip, &out, [actor] when its +0x5f is 0 else null, t, bone 0xbc899af4, 0x2af4760()).
  virtual Mat4 SampleBone(uint64_t clip, float t) = 0;
  virtual launch::RootDelta Root(uint64_t clip, float t0, float t1) = 0;  // 0x28cbdd0(graph, clip, &out, t0, t1)
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760
  virtual void SetAnimRate(float rate) = 0;  // 0x28ce590(g, rate, 0)
};

// The engine side of the driver.
struct WallRunToLedgeLocalCalls : WallRunToLedgeFrameCalls {
  virtual WallRunToLedgeRemote& Remote() = 0;  // 0x119f3f0(this)
  virtual WallRunToLedgeRemote& RemoteComponent() = 0;  // component 0xb25f6c0 of the actor
  virtual Vec3 Position() = 0;  // Driver_ActorPosition 0x29ba760
  // Base OnEnter 0x1414180, input 0x1414470 and vf19 0x14142d0, as in WallRunWorld.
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
  virtual Vec3 CameraPoint() = 0;  // HeroCameraManager [cache+0x108] vf+0x120(cam) -> +0x30
  virtual float Clearance() = 0;  // 0x1414020(cache)
  // HeroMoverManager [cache+0xf0]: 0x350d190(m, &v, 1, 0, 1, 0), 0x350d2f0(m, &v, 1, 0, 1), 0x350d030(m, &v, 1, 0, 1).
  virtual void Feet(const Vec3& v) = 0;
  virtual void RegisterEvent() = 0;  // 0x29b9ef0 of the callback 0x1432ec0 (type [0x14ba5b4d0], flags 0x10101)
  virtual bool ClipPlaying() = 0;  // graph [cache+0x50]: +0xa0 bit 0 set and +0xa8 bit 0 clear
  virtual float AnimTime() = 0;  // 0x28cc750(g, 0)
  virtual float AnimLength() = 0;  // 0x28cc330(g, 0)
  virtual bool TryAnimToVaultable(const Vec3& point, const Vec3& dir, const uint32_t& handle,
                                  const Vec3& up) = 0;  // tm +0x618 0x112a780
  // HeroStateWallRunAnimEntry (0xb25d0a0) through HeroState_RequestTransition 0x119fac0: ctor 0x140ee00,
  // 0x14140a0(&q, &point, &normal, handle), q +0x44 = 0x2b2ad57.
  virtual bool RequestAnimEntry(const Vec3& point, const Vec3& normal, uint32_t handle) = 0;
  virtual bool TryJumpOverLedge(float speed, uint32_t handle, float t, uint8_t flag, uint32_t anim) = 0;  // tm +0x600
  virtual bool Fall() = 0;  // tm +0xb0 (TransitionFall 0x1103dc0)(tm, &zero3, 1, 0)
  // HeroCameraManager [cache+0x108]: 0x1061090(cam, 0, &target, 0), +0x13c = back, u16 +0x148 = 0.
  virtual void CameraHint(const Vec3& target, const Vec3& back) = 0;
  virtual void CameraHintClear() = 0;  // with a camera manager: +0x13c..+0x147 = 0
  virtual void ManagerExit(float t) = 0;  // 0x14156a0: HeroMoverManager [cache+0xf0] vf+0x70(m, t)
  // The update 0x1432ac0.
  virtual float ActorEvent(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
  virtual const void* CollResult(const uint32_t* handle) = 0;  // Coll_GetResult 0x2beea10; null without
  virtual bool CollHit(const void* res) = 0;  // CollResult_HitFlags 0x2bf1880(res, 0) bit 7
  virtual Vec3 CollPosition(const void* res) = 0;  // CollResult_HitPosition 0x2bf1a40(res, 0)
  virtual Vec3 CollNormal(const void* res) = 0;  // 0x2bf1960(res, 0)
  virtual uint32_t CollEntity(const void* res) = 0;  // CollResult_HitEntityId 0x2bf17e0(res, &out, 0)
  // Coll_IssueRay([0x149f57530], &out, &query, &from, &to, 0, 2, "...UpdateCollision(void)") with the query
  // 0x2bcdee0(&q, 3), 0x2bd6cd0(&q, 0), 0x2bd6bc0(&q, actor), q +0x14 bit 0 cleared; the new handle.
  virtual uint32_t IssueRay(const Vec3& from, const Vec3& to) = 0;
  virtual bool HasHunter() = 0;  // LedgePathHunter [cache+0x270]
  // 0xf9ede0(hunter, 6, &q, &out, null, 0) (wallprobe::query on list 6).
  virtual bool LedgeQuery(const wallprobe::LedgeQuery& q, wallprobe::LedgeHit* out) = 0;
  virtual uint32_t EntityHandle(uint64_t entity) = 0;  // (u16 [e+8] & 0x7ff) << 20 | (u32 [e+0xc] & 0xfffff)
};

// 0x1431c60: the ledge frame. Ledge entity with a LedgePath and a curve transform: the curve point at ledge_t,
// facing the horizontal normal of its tangent (reversed with ledge_flag), up (0, 1, 0). Else the entity's
// matrix (identity without one); without the entity the actor's.
Mat4 ToLedgeFrame(const WallRunToLedgeRemote& p, WallRunToLedgeFrameCalls& c);
// 0x1431b00: the hero's pose at clip time t, align * L applied to the root motion from land to t.
Mat4 ToLedgePose(const WallRunToLedgeRemote& p, float t, WallRunToLedgeFrameCalls& c);
// 0x1431470 (vf11): the base OnEnter, the ledge, the clip, WallInfo(normal, up), the anim flag, align, and the
// rate clamp(root rise over [0, land] / rise to the aligned bone, 0.8, 1.5).
void ToLedgeProcEnter(WallRunToLedgeRemote& p, const WallRunToLedgeRequest& q, WallRunToLedgeRemoteCalls& c);
// 0x1431710 (vf13): the base OnExit 0x14138d0 and the anim flag.
void ToLedgeProcExit(WallRunToLedgeRemoteCalls& c);

// 0x14325b0 (vf11): the base OnEnter, the ledge, the camera point, the feet 0x14155f0 along the world normal,
// the event callback.
void ToLedgeOnEnter(WallRunToLedgeLocal& d, const WallRunToLedgeRequest& q, WallRunToLedgeLocalCalls& c);
// 0x1432800 (vf12): false while the clip plays before window_end; then AnimToVaultable, AnimEntry,
// JumpOverLedge (speed 15, anim 0xb0dc9441), Fall.
bool ToLedgeCheckTransitions(WallRunToLedgeLocal& d, WallRunToLedgeLocalCalls& c);
// 0x1432a30 (vf13): the base OnExit, the camera hint cleared, ManagerExit(4).
void ToLedgeOnExit(WallRunToLedgeLocalCalls& c);
// 0x1432ec0 -> 0x1432ed0: the camera hint moves toward the pose at min(window_end, length) + 0.07 by
// value / time left.
void ToLedgeEvent(WallRunToLedgeLocal& d, float value, WallRunToLedgeLocalCalls& c);
// 0x1433220 UpdateCollision: reads the 5 rays of the previous update (distance of each hit along the ledge
// frame's forward, ray 1's hit as the AnimEntry wall), sets entry (0 when the distances spread over 0.5 or
// nothing hit, else 1, or 2 beyond 0.2), and issues the next 5 from 0.75 behind the ledge at 2.2 + 0.7 i up,
// 5 forward.
void ToLedgeRays(WallRunToLedgeLocal& d, WallRunToLedgeLocalCalls& c);
// One driver of the update 0x1432ac0 (skipped unless batch_flags bit 0 is set and bit 1 clear): window_end from
// the clip event 0x3bff28c9 once, the rays, and until it finds one, the alternate ledge from a list 6 query 0.5
// behind and 0.35 above the ledge frame.
void ToLedgeUpdate(WallRunToLedgeLocal& d, WallRunToLedgeLocalCalls& c);

// TransitionWallRunToLedge 0x1129840 (HTM +0x5f8)(tm, &normal, &vel_dir), in call order.
struct WallRunToLedgeEntryCalls {
  // 0xf509a0([cache+0x290]): collect-all 0xf4fd90, then &W->contour[2].result (+0x1c3c).
  virtual const wallprobe::ContourResult& ProbeLedge() = 0;
  virtual uint64_t LedgeRef(uint32_t id) = 0;  // EntityHandle_FromEntity 0x34d2ea0(&out, 0x28a8970(&id))
  virtual bool Request(const WallRunToLedgeRequest& q) = 0;  // [tm+0x50] vf+0x50(0xb25f6c0, &q)
};
// 0x1431860 on 0x1413b30 on 0x119e0f0 on 0x3674cd0; unwritten bytes are zero here.
WallRunToLedgeRequest NewToLedgeRequest(uint32_t typeId);
// Needs contour 2's ledge (ok) and vel_dir.y >= 0.7 (NaN passes); requests ToLedge onto that ledge (t, flag)
// with anim 0xd26af11c. typeId = u32 global 0xb25f73c.
bool TransitionWallRunToLedge(const Vec3& normal, const Vec3& vel_dir, uint32_t typeId, WallRunToLedgeEntryCalls& c);

static_assert(offsetof(WallRunToLedgeLocal, actor) == 0x10);
static_assert(offsetof(WallRunToLedgeLocal, batch_flags) == 0x25);
static_assert(offsetof(WallRunToLedgeLocal, state_flags) == 0xe8);
static_assert(offsetof(WallRunToLedgeLocal, driver_f100) == 0x100);
static_assert(offsetof(WallRunToLedgeLocal, tm) == 0x110);
static_assert(offsetof(WallRunToLedgeLocal, cache) == 0x128);
static_assert(offsetof(WallRunToLedgeLocal, wall_handle) == 0x140);
static_assert(offsetof(WallRunToLedgeLocal, to_world) == 0x144);
static_assert(offsetof(WallRunToLedgeLocal, to_local) == 0x184);
static_assert(offsetof(WallRunToLedgeLocal, base_held) == 0x1d4);
static_assert(offsetof(WallRunToLedgeLocal, fx) == 0x1d8);
static_assert(offsetof(WallRunToLedgeLocal, entry) == 0x1ec);
static_assert(offsetof(WallRunToLedgeLocal, entry_handle) == 0x1f0);
static_assert(offsetof(WallRunToLedgeLocal, entry_point) == 0x1f4);
static_assert(offsetof(WallRunToLedgeLocal, entry_normal) == 0x200);
static_assert(offsetof(WallRunToLedgeLocal, ledge_handle) == 0x20c);
static_assert(offsetof(WallRunToLedgeLocal, cam_point) == 0x210);
static_assert(offsetof(WallRunToLedgeLocal, l_cam_point) == 0x21c);
static_assert(offsetof(WallRunToLedgeLocal, ledge_t) == 0x228);
static_assert(offsetof(WallRunToLedgeLocal, ledge_flag) == 0x22c);
static_assert(offsetof(WallRunToLedgeLocal, window_end) == 0x230);
static_assert(offsetof(WallRunToLedgeLocal, alt_handle) == 0x234);
static_assert(offsetof(WallRunToLedgeLocal, alt_found) == 0x23d);
static_assert(sizeof(WallRunToLedgeLocal) == 0x240);
static_assert(offsetof(WallRunToLedgeRemote, cache) == 0xf0);
static_assert(offsetof(WallRunToLedgeRemote, wall_handle) == 0x100);
static_assert(offsetof(WallRunToLedgeRemote, to_world) == 0x104);
static_assert(offsetof(WallRunToLedgeRemote, to_local) == 0x144);
static_assert(offsetof(WallRunToLedgeRemote, ledge_handle) == 0x188);
static_assert(offsetof(WallRunToLedgeRemote, land) == 0x194);
static_assert(offsetof(WallRunToLedgeRemote, align) == 0x198);
static_assert(sizeof(WallRunToLedgeRemote) == 0x1d8);
static_assert(offsetof(WallRunToLedgeRequest, normal) == 0x38);
static_assert(offsetof(WallRunToLedgeRequest, ledge_ref) == 0x48);
static_assert(offsetof(WallRunToLedgeRequest, ledge_flag) == 0x54);
static_assert(sizeof(WallRunToLedgeRequest) == 0x58);

}  // namespace msm2::wallrun
