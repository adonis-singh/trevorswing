// MSM2 HeroStateWallRunAnimToWallRun, the jump from a wall run up onto the wall the jump hunt found
// (TransitionAnimToWallRun 0x112b2b0, HTM vf198, from the wall run's CheckTransitions). The processor
// Hero::HeroStateWallRunAnimToWallRun (ClassInfo 0xb25d4a0, 0x340 bytes, vtable 0x546bd68, base
// HeroStateWallRunScaledAnimToPoint) plays the clip and moves the hero toward the target point by its root
// motion, shoots a web line at the rope probe's hit and probes the wall ahead with three rays. The driver
// Hero::HeroStateWallRunAnimToWallRunLocal (ClassInfo 0xb25d5a0, 0x330 bytes, vtable 0x546bea8, base
// HeroStateWallRunScaledAnimToPointLocal) moves the camera along a curve to the target and picks the exit.
// RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/ledge.h"
#include "msm2/math.h"
#include "msm2/wallprobe.h"
#include "msm2/wallrun_layout.h"
#include "msm2/wallrun_reentry.h"

namespace msm2::wallrun {

// The wall frame (to_world / to_local) is the request wall entity's matrix with its scale removed; the target
// frame (target_m / target_inv) the same for the target entity. l_ fields are in a frame, the others in world.
struct WallRunAnimTo {  // 0x340 bytes, ctor 0x1412b30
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
  uint64_t target_ref;  // +0x188 target entity (request +0x44)
  Mat4 target_m;  // +0x190 target frame -> world (0x142ad80)
  Mat4 target_inv;  // +0x1d0 its inverse
  Vec3 target;  // +0x210 point to reach
  Vec3 l_target;  // +0x21c target frame (request +0x4c)
  Vec3 dir;  // +0x228 facing at the target
  Vec3 l_dir;  // +0x234 target frame (request +0x58)
  Vec3 pos;  // +0x240 OnEnter: the actor position
  Vec3 l_pos;  // +0x24c wall frame; converted both ways without the translation after OnEnter
  Vec3 normal;  // +0x258 wall normal
  Vec3 l_normal;  // +0x264 wall frame (request +0x38)
  Vec3 fwd;  // +0x270 facing of the side step basis
  Vec3 l_fwd;  // +0x27c wall frame: the actor's forward, or from the ray directions
  Vec3 l_vel;  // +0x288 wall frame (request +0x64); its world value only goes to WallInfo
  Mat4 bone_inv;  // +0x294 inverse of the clip's bone 0xbc899af4 at the start time (identity without)
  float start;  // +0x2d4 the clip's event 0x2bb08463 (-1 without a playing clip)
  float end;  // +0x2d8 the clip's event 0xafea2dde (the clip length without), at least start
  uint8_t done;  // +0x2dc the clip time reached end
  uint8_t side_step;  // +0x2dd ray velocity y below 0.9: the motion splits along fwd and its side
  uint8_t pad_2de[0x2];
  uint32_t line_comp;  // +0x2e0 web line system id ([cache+0x2e8] +0x1c, 0 without)
  uint32_t lines[2];  // +0x2e4 web line handles of hand 0 and 1
  uint8_t grab;  // +0x2ec event 0xc2b52c3b's byte +0x138; 0xff none
  uint8_t release;  // +0x2ed event 0x430d2232's byte +0x138; 0xff none
  uint8_t pad_2ee[0x2];
  uint32_t ray[3];  // +0x2f0 ray handles (OnEnter: the first 0xffff)
  Vec3 l_ray_vel;  // +0x2fc wall frame (request +0x88)
  Vec3 ray_vel;  // +0x308
  Vec3 l_ray_n;  // +0x314 wall frame (request +0x7c)
  Vec3 ray_n;  // +0x320
  Vec3 hit;  // +0x32c rope probe point, then the first ray hit; the web line's end
  uint8_t rays_done;  // +0x338
  uint8_t pad_339[0x7];
};

// The target frame (target_m / target_inv) is the target entity's matrix with its scale removed; l_ fields are in
// the target frame, except l_normal, l_ray_n and l_ray_vel in the wall frame.
#pragma pack(push, 4)
struct WallRunAnimToLocal {  // 0x330 bytes, ctor 0x1413330
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10 component actor (transform at [+0])
  float time_scale;  // +0x18
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 batch B 0x14132c0 skips the driver unless bit 0 is set and bit 1 clear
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
  Vec3 base_stick_dir;  // +0x1c4 vf20 0x1414470
  float base_stick_mag;  // +0x1d0 vf20
  uint8_t base_held;  // +0x1d4 vf20
  uint8_t pad_1d5[0x3];
  uint32_t proc_id;  // +0x1d8 the actor's HeroStateWallRunScaledAnimToPoint component (0xb25f0c0) +0x1c
  uint64_t target_ref;  // +0x1dc request +0x44
  Mat4 enter_inv;  // +0x1e4 target_inv at OnEnter
  Mat4 target_m;  // +0x224 target frame -> world (vf19 0x142d490)
  Mat4 target_inv;  // +0x264 its inverse
  Vec3 target;  // +0x2a4
  Vec3 l_target;  // +0x2b0 request +0x4c
  Vec3 dir;  // +0x2bc
  Vec3 l_dir;  // +0x2c8 request +0x58
  Vec3 normal;  // +0x2d4
  Vec3 l_normal;  // +0x2e0 wall frame (request +0x38)
  uint32_t curve;  // +0x2ec camera curve handle (0x2ce58f0), live while the high byte is nonzero
  Vec3 l_cam;  // +0x2f0 target frame, as a direction (no translation)
  Vec3 cam;  // +0x2fc OnEnter with camera: camera manager +0x1f0 - +0x130, the curve's start
  uint8_t camera;  // +0x308 request +0x79: the camera follows the curve
  uint8_t keep_height;  // +0x309 0 at OnEnter; else the curve's top is the target's height
  uint8_t pad_30a[0x2];
  uint32_t anim;  // +0x30c request +0x70
  uint32_t anim2;  // +0x310 request +0x94
  Vec3 l_ray_n;  // +0x314 wall frame (request +0x7c)
  Vec3 l_ray_vel;  // +0x320 wall frame (request +0x88)
  float speed;  // +0x32c request +0x74
};
#pragma pack(pop)

#pragma pack(push, 1)
struct WallRunAnimToRequest {  // 0x98 bytes, ctor 0x1412ae0 on 0x142b280 on 0x1413b30
  uint32_t type;  // +0x00 u32 global 0xb25d51c
  uint8_t size;  // +0x04 0x98
  uint8_t base05[0x1c];  // TransitionData_InitBase 0x3674cd0 leaves +0x1d..+0x20 as they were
  uint8_t f21;  // +0x21
  uint8_t pad_22[0x2];  // +0x23 left as it was
  uint64_t wall_ref;  // +0x24 0x14140a0: EntityHandle_FromEntity of the wall entity
  Vec3 point;  // +0x2c wall entity frame (0x35361d0)
  Vec3 normal;  // +0x38 wall entity frame (0x3535ac0); (0, 0, 1) from the ctor
  uint64_t target_ref;  // +0x44 0x142c6a0
  Vec3 l_target;  // +0x4c target frame (0x3535fd0)
  Vec3 l_dir;  // +0x58 target frame (0x3535910); (0, 0, 1) from the ctor
  Vec3 l_vel;  // +0x64 wall frame (0x142c670)
  uint32_t anim;  // +0x70
  float speed;  // +0x74
  uint8_t rate_by_speed;  // +0x78 the anim rate from the speed and the clip (1 otherwise)
  uint8_t camera;  // +0x79 1 from the ctor
  uint8_t fwd_from_rays;  // +0x7a
  uint8_t pad_7b;  // left as it was
  Vec3 l_ray_n;  // +0x7c wall frame (0x1412bc0); (0, 0, 1) from the ctor
  Vec3 l_ray_vel;  // +0x88 wall frame; (0, 1, 0) from the ctor
  uint32_t anim2;  // +0x94
};
#pragma pack(pop)

// 0x28cbd60(graph, &out, from, to): layer 0's root motion between two clip times.
struct WallRunAnimToRoot {
  uint32_t f0;
  Quat q;  // +0x04
  Vec3 t;  // +0x14
};

// The engine side of TransitionAnimToWallRun 0x112b2b0.
struct WallRunAnimToTransitionCalls {
  // 0xf50970([[tm+0x658]+0x290]): the collect-all 0xf4fd90, then the probe's jump hunt (W+0x1974; the exe returns
  // its +0x48, W+0x19bc).
  virtual const wallprobe::JumpHunt& Hunt() = 0;
  // 0x28a8970(&key) then EntityHandle_FromEntity 0x34d2ea0(&ref, entity) (each setter resolves the key again).
  virtual uint64_t EntityRef(uint32_t key) = 0;
  virtual Vec3 PointToEntity(const Vec3& p, uint32_t key) = 0;  // 0x28a8970(&key), 0x35361d0(&out, &p, entity)
  virtual Vec3 DirToEntity(const Vec3& v, uint32_t key) = 0;  // 0x28a8970(&key), 0x3535ac0(&out, &v, entity)
  virtual Vec3 PointToRef(const Vec3& p, uint64_t ref) = 0;  // 0x3535fd0(&out, &p, &ref)
  virtual Vec3 DirToRef(const Vec3& v, uint64_t ref) = 0;  // 0x3535910(&out, &v, &ref)
  virtual bool Request(const WallRunAnimToRequest& q) = 0;  // [tm+0x50] vf+0x50(ClassInfo 0xb25d4a0, &q)
};

// The engine side of the processor. graph = [cache+0x50]; skel = [actor], null when its byte +0x5f is set.
struct WallRunAnimToCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  // 0x28a8970(&handle): [e] and the scale at [e]+0x70; false without the entity or its transform.
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;
  virtual bool RefTransform(uint64_t ref, Mat4* m, Vec3* scale) = 0;  // EntityHandle_Resolve 0x34d2d20(&ref): the same
  virtual void MoverWallAttach(uint32_t handle) = 0;  // 0x119f190(this, &out, handle)
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor)
  virtual void BaseExit() = 0;  // StateProcessorBase vf13 0x3674a80
  virtual void ExitA8() = 0;  // [cache+0xa8] vf+0x58(o, 4); nothing without
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual void MoverFlagsClear() = 0;  // 0x119e210(actor)
  // [cache+0xf8] +0x154 bit 0 (OnEnter and the motion do not check for a null mover, OnExit skips it).
  virtual void MoverAnimDriven(bool on) = 0;
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760(this)
  virtual const Mat4* ActorMatrix() = 0;  // [actor]; null: the identity 0x14a019980
  virtual void WallInfo(const Vec3& normal, const Vec3& vel) = 0;  // 0xf331d0(actor, &normal, &vel, null)
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, -1.0f, 0)
  virtual void AnimRate(float rate) = 0;  // 0x28ce590(graph, rate, 0)
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cb150(graph, 0), then 0x28cebc0(graph, hash, v)
  virtual float AnimTime() = 0;  // 0x28cc750(graph, 0)
  virtual float AnimSpeed() = 0;  // 0x28cc700(graph, 0)
  virtual float AnimLength() = 0;  // 0x28cc330(graph, 0)
  virtual WallRunAnimToRoot RootMotion(float from, float to) = 0;
  virtual Vec3 FrameDelta() = 0;  // graph +0x54c
  // 0x28c8f30(graph, facing, &{dir, 100000.0, 0, 1e30, u16 0x100, 1}).
  virtual bool Facing(Vec3* facing, const Vec3& dir) = 0;
  // 0x28ce180(graph, &id, anim, 0), EntityRegistry_Lookup 0x28b6720(0xba9da60, id); null without.
  virtual const void* ClipFind(uint32_t anim) = 0;
  virtual float ClipLength(const void* clip) = 0;  // +0x400
  virtual float ConfigRange(const void* clip, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  virtual Vec3 ClipTranslation(const void* clip, float t) = 0;  // 0x28cbdd0(graph, clip, &out, 0, t): out +0x14
  virtual void ClipRelease() = 0;  // 0x28cc150(graph, id) of the last ClipFind, found or not
  // Handle_Get 0x28d2480(graph+0x70, &id, 0), EntityRegistry_Lookup(0xba9da60, id); null without.
  virtual const void* PlayingClip() = 0;
  virtual float ActorEvent(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
  // 0x28da300(clip, &m, skel, t, 0xbc899af4, 0x2af4760(actor)) on m = identity.
  virtual Mat4 BoneMatrix(const void* clip, float t) = 0;
  // 0x29b9ef0(this, &{0x142b8a0, 0, 0, [type], 0, 0x10101}) for the types [0xba461d0] and [0xba461e8].
  virtual void RegisterEvents() = 0;
  virtual const void* LineCache() = 0;  // [cache+0x2e8]
  virtual uint32_t LineComponentId(const void* lines) = 0;  // +0x1c
  virtual void LinePrepare(const void* lines) = 0;  // 0x10ebfb0(lines)
  virtual const void* LineById(uint32_t id) = 0;  // 0x29bd7b0(&id)
  virtual void LineStart(const void* lines, uint32_t* h, bool hand) = 0;  // 0xaac7a0(lines, h, 3, hand, 0, 0, 0)
  virtual void LineTarget(const void* lines, uint32_t h, const Vec3& p) = 0;  // 0xab51d0(lines, h, &p)
  virtual void LineRelease(const void* lines, uint32_t* h) = 0;  // 0xab25e0(lines, h, 0, 0)
  // Mat4_Mul(Anim_JointMatrix 0x2b15fe0(skel, joint), skel) translation y.
  virtual float JointHeight(uint32_t joint) = 0;
  virtual bool RaysDone(const uint32_t* h) = 0;  // 0x2beead0(h): all three finished
  virtual const void* RayResult(uint32_t* h) = 0;  // Coll_GetResult 0x2beea10(h); null without a hit; *h = 0xffff
  virtual Vec3 RayHit(const void* result) = 0;  // CollResult_HitPosition 0x2bf1a40(result, 0)
  // Query 0x2bcdee0(&q, 3), 0x2bd6cd0(&q, 0x2be4170(actor)), 0x2bd6bc0(&q, actor), q+0x14 bit 0 cleared; each
  // Coll_IssueRay 0x2c006d0([0x9f57530], &h, &q, &from, &to, 0, 2, "UpdateRopeProbe"); then 0x2bd6b90(&q).
  virtual void IssueRays(const Vec3& from, const Vec3 (&to)[3], uint32_t (&h)[3]) = 0;
  virtual const WallRunProbe& Probe() = 0;  // [cache+0x290], not null-checked
  // MoverStandard_Move 0x35145b0([cache+0xf8], &disp, &facing, flag, 0).
  virtual void Move(const Vec3& disp, const Vec3& facing, bool flag) = 0;
};

// The engine side of the driver. cam = HeroCameraManager [cache+0x108], not null-checked before OnExit.
struct WallRunAnimToLocalCalls : WallRunReentryCalls {
  // Base OnEnter 0x1414180, input vf20 0x1414470 and the wall frame 0x14142d0, as in WallRunIdleLocalCalls.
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
  // EntityHandle_Resolve 0x34d2d20(&ref): [e] and the scale at [e]+0x70; false without the entity or its transform.
  virtual bool RefTransform(uint64_t ref, Mat4* m, Vec3* scale) = 0;
  virtual uint32_t ProcessorId() = 0;  // the actor's component 0xb25f0c0 (not null-checked) +0x1c
  virtual void CameraEnter() = 0;  // cam +0xd0 |= 0xa0, 0xf74590(cam+0xc98, 0), 0xf745a0(cam+0xc98, 40)
  virtual Vec3 CameraPosition() = 0;  // cam +0x1f0
  virtual Vec3 CameraPivot() = 0;  // cam +0x130
  virtual void CameraFollow(const Vec3& p) = 0;  // cam +0x80 = 3, +0x84 = 2, 0x1061090(cam, 0, &p, 0x18)
  virtual void CameraHold() = 0;  // cam +0x80 = 1, +0x84 = 2
  // 0x29b9ef0(this, &{0x142e150 -> vf27, 0, 0, [0xba5b4d0], 0, 0x10101}).
  virtual void RegisterEvent() = 0;
  virtual void CameraBack(const Vec3& back) = 0;  // cam +0x13c = back, u16 +0x148 = 1
  // With cam: +0xd0 &= 0x5f, 0xf74590(cam+0xc98, 1), 0xf73960(cam+0xc98), +0x13c..+0x147 = 0.
  virtual void CameraExit() = 0;
  virtual bool AnimNearEnd(float t) = 0;  // 0x28cb900([cache+0x50], t, 0)
  virtual const WallRunAnimTo& Remote() = 0;  // 0x119f3f0(this)
  virtual const WallRunAnimTo& ProcessorById(uint32_t id) = 0;  // 0x29bd7b0(&id), not null-checked
  virtual Vec3 Position() = 0;  // Driver_ActorPosition 0x29ba760
  virtual bool TryJump(const Vec3& vel_dir, const Vec3& normal, bool a, bool b) = 0;  // tm +0x2c0 0x1111680
  virtual bool CameraCurveLive(uint32_t h) = 0;  // 0x2cf5d60(&h, h & 0xffffff) found it
  // 0x2ce58f0(0xc0bd340, &h, 0), then 0x29e86d0(0x2cf5f70(&h), pts, n, 0,
  // "void __cdecl Hero::HeroStateWallRunScaledAnimToPointLocal::UpdateCameraMotion(float)"); the new handle.
  virtual uint32_t CameraCurveNew(const Vec3* pts, uint32_t n) = 0;
  virtual const ledge::CurveXform* CameraCurve(uint32_t h) = 0;  // 0x2cf5f70(&h), null when gone
  // 0x28cc1a0([cache+0x50], anim): the layer instance's +0x400 and phase +0x3f4; false without the instance.
  virtual bool ClipLayer(uint32_t anim, float* length, float* phase) = 0;
  virtual void CameraMove(const Vec3& pos) = 0;  // 0x1061090(cam, 0, &pos, 0), 0x105f0e0(cam, -1, 0)
};

// The ctor 0x1412ae0: type, size 0x98, normal and l_dir (0, 0, 1), camera 1, l_ray_n (0, 0, 1), l_ray_vel
// (0, 1, 0), the rest zero.
WallRunAnimToRequest NewAnimToRequest(uint32_t type_id);
// TransitionAnimToWallRun 0x112b2b0(tm, &normal, &vel_dir, handle, speed, time) with tm_pos = tm +0x710 (time is
// not read): on a jump hunt within reach, to the ledge point (anim 0x8f3b38a1) or, past 2.66 m of ladder, to
// the last ladder hit (0x8c9a5be7).
bool TransitionAnimToWallRun(const Vec3& tm_pos, const Vec3& normal, const Vec3& vel_dir, uint32_t handle,
                             float speed, uint32_t type_id, WallRunAnimToTransitionCalls& c);

// vf21 0x142ad30: BasisFromDirPos(target, dir, (0, 1, 0)).
Mat4 AnimToBasis(const WallRunAnimTo& p);
// 0x142bc30: the frame values to world, then WallInfo(normal, l_vel in world).
void AnimToWorld(WallRunAnimTo& p, WallRunAnimToCalls& c);
// 0x142b910: the world values back into the frames.
void AnimToLocal(WallRunAnimTo& p);
// vf20 0x14127b0: the wall frame, the target frame (0x142ad80), AnimToWorld, the ray directions to world.
void AnimToFrames(WallRunAnimTo& p, WallRunAnimToCalls& c);
// 0x142b2f0: the anim rate that covers the distance to the target in the clip's time at speed (0.33..1.25),
// or from the clip's own travel (0.5..1) when speed is at most 1e-4; 1 without the clip.
float AnimToRate(const WallRunAnimTo& p, uint32_t anim, float speed, WallRunAnimToCalls& c);
// 0x142b630: start and end from the clip events, the start bone's inverse, the web line system.
void AnimToClip(WallRunAnimTo& p, WallRunAnimToCalls& c);
// vf23 0x1412910: graph var 0x4c4ff823 = the yaw of ray_vel about ray_n, -90..90 deg to 0..1.
void AnimToGraphVar(const WallRunAnimTo& p, WallRunAnimToCalls& c);
// vf11 0x14125e0 with the base 0x142aa10 and its base 0x1413870.
void AnimToOnEnter(WallRunAnimTo& p, const WallRunAnimToRequest& q, WallRunAnimToCalls& c);
// 0x142c910(this, dt): the move toward the target (0x142bfe0, or 0x142c2a0 with side_step) until end, then the
// clip's remaining root motion held against the probe wall.
void AnimToMotion(WallRunAnimTo& p, float dt, WallRunAnimToCalls& c);
// 0x142c730(this, dt): AnimToWorld, the motion, the web line, AnimToLocal.
void AnimToStep(WallRunAnimTo& p, float dt, WallRunAnimToCalls& c);
// 0x1412c50: the three rays ahead of the target (from 1.66 up) until the first result.
void AnimToRays(WallRunAnimTo& p, WallRunAnimToCalls& c);
// One processor of batch 1 0x14129e0: the step with dt * time_scale, then the rays.
void AnimToUpdate(WallRunAnimTo& p, float dt, WallRunAnimToCalls& c);
// One processor of batch 2 0x1412a70: the frames.
void AnimToRefresh(WallRunAnimTo& p, WallRunAnimToCalls& c);
// vf13 0x1412750.
void AnimToOnExit(WallRunAnimTo& p, WallRunAnimToCalls& c);
// 0x142b8a0: the clip event hash and its byte +0x138.
void AnimToEvent(WallRunAnimTo& p, uint32_t hash, uint8_t value);

// vf19 0x142d490: the wall frame 0x14142d0, the target frame, then 0x142e400 the frame values to world.
void AnimToDriverFrames(WallRunAnimToLocal& d, WallRunAnimToLocalCalls& c);
// vf11 0x1412fc0 on 0x142d010: the base OnEnter, the request, the frames, the camera on the curve (with camera)
// pushed back 0.3 along the wall normal (vf28 0x142e070).
void AnimToDriverOnEnter(WallRunAnimToLocal& d, const WallRunAnimToRequest& q, WallRunAnimToLocalCalls& c);
// vf13 0x142d3b0: the base OnExit and the camera's.
void AnimToDriverOnExit(WallRunAnimToLocalCalls& c);
// vf27 0x142d640 (the event callback 0x142e150; the event value is not read): the camera curve from cam over the
// wall to the processor's basis (4 points when cam is over 0.2 out from the wall, else 3), followed by the clip's
// time over the processor's end; the actor position once there.
void AnimToDriverCamera(WallRunAnimToLocal& d, WallRunAnimToLocalCalls& c);
// vf12 0x1413030: once the clip is within 0.025 of its end (or the processor is done with anim2 unset or the same
// clip), back into the wall run on the processor's basis plane (0x14133a0, vf22 0x1414610), else the jump.
bool AnimToDriverCheckTransitions(WallRunAnimToLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                                  WallRunAnimToLocalCalls& c);
// One driver of batch B 0x14132c0: the frames.
void AnimToDriverUpdate(WallRunAnimToLocal& d, WallRunAnimToLocalCalls& c);

static_assert(offsetof(WallRunAnimTo, batch_flags) == 0x25);
static_assert(offsetof(WallRunAnimTo, state_flags) == 0xe8);
static_assert(offsetof(WallRunAnimTo, cache) == 0xf0);
static_assert(offsetof(WallRunAnimTo, wall_handle) == 0x100);
static_assert(offsetof(WallRunAnimTo, to_local) == 0x144);
static_assert(offsetof(WallRunAnimTo, target_ref) == 0x188);
static_assert(offsetof(WallRunAnimTo, target_inv) == 0x1d0);
static_assert(offsetof(WallRunAnimTo, target) == 0x210);
static_assert(offsetof(WallRunAnimTo, pos) == 0x240);
static_assert(offsetof(WallRunAnimTo, l_vel) == 0x288);
static_assert(offsetof(WallRunAnimTo, bone_inv) == 0x294);
static_assert(offsetof(WallRunAnimTo, start) == 0x2d4);
static_assert(offsetof(WallRunAnimTo, done) == 0x2dc);
static_assert(offsetof(WallRunAnimTo, line_comp) == 0x2e0);
static_assert(offsetof(WallRunAnimTo, grab) == 0x2ec);
static_assert(offsetof(WallRunAnimTo, ray) == 0x2f0);
static_assert(offsetof(WallRunAnimTo, ray_n) == 0x320);
static_assert(offsetof(WallRunAnimTo, rays_done) == 0x338);
static_assert(sizeof(WallRunAnimTo) == 0x340);
static_assert(offsetof(WallRunAnimToLocal, tm) == 0x110);
static_assert(offsetof(WallRunAnimToLocal, cache) == 0x128);
static_assert(offsetof(WallRunAnimToLocal, wall_handle) == 0x140);
static_assert(offsetof(WallRunAnimToLocal, base_held) == 0x1d4);
static_assert(offsetof(WallRunAnimToLocal, target_ref) == 0x1dc);
static_assert(offsetof(WallRunAnimToLocal, target_m) == 0x224);
static_assert(offsetof(WallRunAnimToLocal, target) == 0x2a4);
static_assert(offsetof(WallRunAnimToLocal, curve) == 0x2ec);
static_assert(offsetof(WallRunAnimToLocal, camera) == 0x308);
static_assert(offsetof(WallRunAnimToLocal, anim) == 0x30c);
static_assert(offsetof(WallRunAnimToLocal, speed) == 0x32c);
static_assert(sizeof(WallRunAnimToLocal) == 0x330);
static_assert(offsetof(WallRunAnimToRequest, wall_ref) == 0x24);
static_assert(offsetof(WallRunAnimToRequest, target_ref) == 0x44);
static_assert(offsetof(WallRunAnimToRequest, anim) == 0x70);
static_assert(offsetof(WallRunAnimToRequest, l_ray_n) == 0x7c);
static_assert(sizeof(WallRunAnimToRequest) == 0x98);

}  // namespace msm2::wallrun
