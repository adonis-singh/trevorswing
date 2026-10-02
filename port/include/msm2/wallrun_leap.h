// MSM2 HeroStateWallRunLeap, the jump from a wall run across to the wall the probe found (TransitionWallRunLeap
// 0x1128640, HTM vf186 / TM +0x5d0, from the wall run's CheckTransitions). The processor
// Hero::HeroStateWallRunLeap (ClassInfo 0xb24c240, 0x2f0 bytes, vtable 0x545bb60) flies the hero on a ballistic arc
// from the wall left to the target point, plays the leap clips and places the web lines at the target; the driver
// Hero::HeroStateWallRunLeapLocal (ClassInfo 0xb24c340, 0x140 bytes, vtable 0x545bc20) faces the hero along the
// target normal and ends in the wall run (or a fall) one frame before the flight time is up. RE notes:
// docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wallrun {

// Frame A is the hero entity's world matrix (0x3967b0) at each batch, frame B the target wall entity's.
struct WallRunLeap {  // 0x2f0 bytes, ctor 0x13449e0
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18 batch A passes dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the batches skip the processor unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter 0x3673ab0 sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x6];
  uint64_t cache;  // +0xf0 HeroPointerCache
  uint32_t proc_flags;  // +0xf8 HeroState_SetProcFlags 0x119e120 ors bits in
  uint8_t pad_fc[0x4];
  uint32_t hero_handle;  // +0x100 frame A entity (request +0x24)
  Mat4 hero_to_world;  // +0x104
  Mat4 hero_to_local;  // +0x144 its inverse (Mat4_Inverse 0x3118560)
  uint32_t wall_handle;  // +0x184 frame B entity (request +0x38)
  Mat4 wall_to_world;  // +0x188
  Mat4 wall_to_local;  // +0x1c8
  Vec3 vel;  // +0x208 world velocity
  Vec3 l_vel;  // +0x214 frame B rotation
  float decel;  // +0x220 horizontal deceleration along from_normal (phase 0: of the horizontal speed)
  float fall;  // +0x224 vertical deceleration
  float launch_len;  // +0x228 2/3 of clip 0x370fd02e (0.05 without the clip)
  float flight_len;  // +0x22c clip 0x8fa5cff3 (0.05)
  float land_len;  // +0x230 clip 0x6f4eda9f (0.05)
  Vec3 pos;  // +0x234 from l_pos; never read
  Vec3 l_pos;  // +0x240 OnEnter: from the stale from_normal (see LeapOnEnter)
  Vec3 from_normal;  // +0x24c world normal of the wall left
  Vec3 l_from_normal;  // +0x258 frame A (request +0x2c)
  Vec3 target;  // +0x264 world target point
  Vec3 l_target;  // +0x270 frame B: request point + 0.5 normal
  Vec3 normal;  // +0x27c world target wall normal
  Vec3 l_normal;  // +0x288 frame B (request +0x4c)
  Vec3 f294;  // +0x294 converted with frame B both ways, never set
  Vec3 l_f294;  // +0x2a0
  Vec3 offset;  // +0x2ac world position correction, decayed by the motion
  Vec3 l_offset;  // +0x2b8 frame B
  float flight_time;  // +0x2c4 OnEnter 1; phase 0: the ballistic time to the target height
  float elapsed;  // +0x2c8 time since phase 0 ended
  uint8_t pad_2cc[0x8];
  float grab_time;  // +0x2d4 phase 0: hands placed after this (wingsuit entry 0xc2b52c3b of the launch clip, 0.25)
  float release_time;  // +0x2d8 phase 1: hands kept until this (EntityConfig_Range 0x430d2232, 0.25)
  uint8_t hands;  // +0x2dc bit 0 left (line 0), bit 1 right (line 1)
  uint8_t pad_2dd[0x3];
  uint32_t lines[2];  // +0x2e0 web line handles
  uint8_t phase;  // +0x2e8 0 launch, 1 flight, 2 landing ready, 3 landing
  uint8_t line_set;  // +0x2e9 the web lines are shot
  uint8_t pad_2ea[0x6];
};

struct WallRunLeapLocal {  // 0x140 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  uint8_t pad_18[0xd];
  uint8_t batch_flags;  // +0x25
  uint8_t pad_26[0xea];
  uint64_t tm;  // +0x110 HeroTransitionManager
  uint8_t pad_118[0x28];
};

#pragma pack(push, 1)
struct WallRunLeapRequest {  // 0x58 bytes, ctor 0x1344650 on 0x119e0f0
  uint32_t type;  // +0x00 u32 global 0xb24c2bc
  uint8_t size;  // +0x04 0x58
  uint8_t base05[0x1c];
  uint8_t f21;  // +0x21 State::OnEnter: -> state_e9
  uint8_t pad_22[0x2];
  uint64_t hero_ref;  // +0x24 0x1345710: EntityHandle_FromEntity 0x34d2ea0
  Vec3 l_from_normal;  // +0x2c hero frame (0x3535ac0); (0, 0, 1) from the ctor
  uint64_t wall_ref;  // +0x38 0x1345770
  Vec3 l_point;  // +0x40 wall frame (0x35361d0)
  Vec3 l_normal;  // +0x4c wall frame (0x3535ac0); (0, 0, 1) from the ctor
};
#pragma pack(pop)

// The TM fields TransitionWallRunLeap reads.
struct WallRunLeapTm {
  uint32_t f7c0;  // +0x7c0 bit 23 blocks the leap
  Vec3 stick;  // +0x760 world stick direction
  float stick_mag;  // +0x7d4
};

// 0xf508b0([cache+0x290]): the probe's leap contact.
struct WallRunLeapContact {
  uint8_t pad_0[0x30];
  uint8_t active;  // +0x30
  uint8_t done;  // +0x31 an active contact that is not done blocks the leap
};

// The engine side of TransitionWallRunLeap 0x1128640.
struct WallRunLeapTransitionCalls {
  // HeroButtonCache_Pressed 0x1056720([tm+0x60], 0xd69724b0, 0.2, 0, 0).
  virtual bool LeapPressed() = 0;
  virtual Vec3 WallNormal() = 0;  // 0xf30780(&v, [tm+0x10]): actor component 0xb1f3990 +0x104, (0, 0, 1) without
  // 0xf50c70(W = [[tm+0x658]+0x290], &point, &normal, &handle) with handle 0 before the call.
  virtual bool ProbeTarget(Vec3* point, Vec3* normal, uint32_t* handle) = 0;
  virtual const WallRunLeapContact* Contact() = 0;  // 0xf508b0(W)
  // The hero's handle [[tm+0x658]+0x100] +0x88 through 0x28a8970: ((gen & 0x7ff) << 20) | (index & 0xfffff) of
  // the slot (u16 +8, u32 +0xc), 0 without a slot.
  virtual uint32_t HeroKey() = 0;
  // 0x28a8970(&key) then EntityHandle_FromEntity 0x34d2ea0(&ref, entity) (each setter resolves the key again).
  virtual uint64_t EntityRef(uint32_t key) = 0;
  virtual Vec3 DirToEntity(const Vec3& v, uint32_t key) = 0;  // 0x28a8970(&key), 0x3535ac0(&out, &v, entity)
  virtual Vec3 PointToEntity(const Vec3& p, uint32_t key) = 0;  // 0x28a8970(&key), 0x35361d0(&out, &p, entity)
  virtual bool Request(const WallRunLeapRequest& q) = 0;  // [tm+0x50] vf+0x50(ClassInfo 0xb24c240, &q)
  virtual bool SsmE38() = 0;  // [tm+0x50] +0xe38
  // HeroButtonCache_Consume 0x1056b90([tm+0x60], 0xd69724b0, 0.0, 0, 0).
  virtual void LeapConsume() = 0;
};

// The engine side of the processor.
struct WallRunLeapCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760(this)
  virtual bool EntityMatrix(uint32_t handle, Mat4* m) = 0;  // 0x28a8970(&handle), 0x3967b0(e, m); false without
  virtual void MoverWallAttach(uint32_t handle) = 0;  // 0x119f190(this, &out, handle)
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor)
  virtual void MoverFlagsClear() = 0;  // 0x119e210(actor)
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual void ProbeLeap(bool on) = 0;  // [cache+0x290] +0x88 = on; nothing without the probe
  virtual void A8Enter() = 0;  // [cache+0xa8] vf+0x50(o, 4), not null-checked
  virtual void A8Exit() = 0;  // [cache+0xa8] vf+0x58(o, 4); nothing without
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080([cache+0x50], &h, anim, 0, -1.0f, 0)
  virtual void AnimRate(float rate) = 0;  // 0x28ce590(graph, rate, 0)
  virtual bool AnimReady() = 0;  // graph +0xa0 bit 0 clear, or +0xa8 bit 0 set
  // Clip lookup: 0x28ce180(graph, &id, anim, 0), EntityRegistry_Lookup 0x28b6720(0xba9da60, id); release
  // 0x28cc150(graph, id) after each lookup, found or not.
  virtual const void* ClipFind(uint32_t anim) = 0;
  virtual float ClipLength(const void* clip) = 0;  // +0x400
  virtual void ClipRelease() = 0;
  // EntityConfig_FindWingsuit 0x3256dd0(actor, clip, hash); null without.
  virtual const void* FindWingsuit(const void* clip, uint32_t hash) = 0;
  virtual uint32_t WingsuitTime(const void* entry) = 0;  // u32 +8, bits of a float
  // The StartWebLineEvent DDL (0x20defa0, 0x20f51e0, 0x309fe10, 0x30a47d0, 0x30a38f0 with 0x9c7e920, 0x20ed710,
  // 0x20dfc10) decoded from the entry's payload ([entry] with bit 0 set: (p & ~1) + 8): the hand field +0x138;
  // 0 without a payload.
  virtual int32_t WingsuitHand(const void* entry) = 0;
  virtual float ConfigRange(const void* clip, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] vf+0x80(m, &v, 0)
  // 0x29ba730(this, &h); 0x2a3eea0(0x14bb51c20, 0x60517c29, h, 0, 0, 0, 0, 0, 1, 0.0f, 0.0f, 0, 0).
  virtual void EnterSound() = 0;
  virtual void BaseExit() = 0;  // StateProcessorBase vf13 0x3674a80
  // Actor component 0xb24c340 (the driver) through 0x1346690: the "Wall Run Leap Launch" rumble; nothing without.
  virtual void LaunchRumble() = 0;
  virtual void Move(const Vec3& disp, const Vec3& facing) = 0;  // MoverStandard_Move 0x35145b0([cache+0xf8], .., 0, 0)
  // HeroMoverManager [cache+0xf0]: 0x350d190(m, &v, 1, 0, 1, 0), 0x350d2f0(m, &v, 1, 0, 1), 0x350d030(m, &v, 1, 0, 1).
  virtual void Feet(const Vec3& v) = 0;
  virtual float TimeInPhase() = 0;  // State_TimeInPhase 0x3673d20(this, 0)
  virtual float HandReach() = 0;  // 0x1414080(cache)
  virtual bool HasWebLines() = 0;  // [cache+0x2e8]
  virtual bool LineStart(uint32_t* id, uint32_t hand) = 0;  // 0xaac7a0(lines, id, 3, hand, 0, 0, 0)
  virtual void LineTarget(uint32_t id, uint32_t entity, const Vec3& p) = 0;  // 0xab5290(lines, id, entity, &p, 0)
  virtual void LineRelease(uint32_t* id) = 0;  // 0xab25e0(lines, id, 0, 0)
  virtual float FrameRate() = 0;  // 0x2c82a80(0xc0b28b0): the frame rate of mode +0x2c (30 for mode 0)
};

// The engine side of the driver.
struct WallRunLeapLocalCalls {
  virtual bool TryWallRun() = 0;  // tm +0x5c8 (TransitionWallRun)(0x4043, 0, 0xf0be60c6, 0.0f)
  virtual bool Fall(const Vec3& vel) = 0;  // tm +0xb0 (TransitionFall)(&vel, 1, 0)
  virtual void WallInfo(const Vec3& normal, const Vec3& vel_dir) = 0;  // 0xf331d0(actor, &normal, &vel_dir, null)
};

// TransitionWallRunLeap 0x1128640: on the leap button with the stick into the wall (-(normal . stick) >= 0.5, the
// tracker normal pointing out of the wall) or idle (magnitude at most 0.02), toward the probe's target unless its
// contact is active and not done.
bool TransitionWallRunLeap(const WallRunLeapTm& tm, uint32_t type_id, WallRunLeapTransitionCalls& c);
// The ctor 0x1344650: type, size 0x58, both normals (0, 0, 1), the rest zero.
WallRunLeapRequest NewLeapRequest(uint32_t type_id);

// 0x1344d50: both frames from the entities (the identity 0x14a019980 without) and their inverses.
void LeapFrames(WallRunLeap& p, WallRunLeapCalls& c);
// 0x13452c0: the frame values to world.
void LeapToWorld(WallRunLeap& p);
// 0x1344e70: the world values back into the frames.
void LeapToLocal(WallRunLeap& p);
// 0x1344a30: the clip lengths, the hand times and the hands.
void LeapClips(WallRunLeap& p, WallRunLeapCalls& c);
// 0x1343e90 (vf11): the request into the frames, the launch anim at rate 1.5, the clips, the launch velocity
// toward the target, the enter sound. Keeps MSM2's use of the stale from_normal for l_pos and the frame B
// translation in l_offset.
void LeapOnEnter(WallRunLeap& p, const WallRunLeapRequest& q, WallRunLeapCalls& c);
// 0x1344460 (vf13).
void LeapOnExit(WallRunLeap& p, WallRunLeapCalls& c);
// 0x1345860: the clip phases (the ballistic arc at the end of the launch clip).
void LeapPhases(WallRunLeap& p, WallRunLeapCalls& c);
// 0x13460a0: the web lines at the target while in the hand window.
void LeapHands(WallRunLeap& p, WallRunLeapCalls& c);
// 0x1345ae0(this, dt): velocity, the correction, the move, the feet, the phases, the hands, back to the frames.
void LeapMotion(WallRunLeap& p, float dt, WallRunLeapCalls& c);
// One processor of batch A 0x1344560: the motion with dt * time_scale.
void LeapUpdate(WallRunLeap& p, float dt, WallRunLeapCalls& c);
// One processor of batch B 0x13445d0: the frames and the world values.
void LeapRefresh(WallRunLeap& p, WallRunLeapCalls& c);
// 0x1344d10: less than one frame (1 / FrameRate) of flight left.
bool LeapLanding(const WallRunLeap& p, WallRunLeapCalls& c);
// The driver's CheckTransitions 0x1346430 (p = 0x119f3f0(driver)).
bool LeapCheckTransitions(const WallRunLeap& p, WallRunLeapCalls& pc, WallRunLeapLocalCalls& c);
// One driver of the batch 0x1346520 (flags as the processor's): WallInfo(p.normal, (0, 1, 0)).
void LeapFace(const WallRunLeapLocal& d, const WallRunLeap& p, WallRunLeapLocalCalls& c);

static_assert(offsetof(WallRunLeap, actor) == 0x10);
static_assert(offsetof(WallRunLeap, batch_flags) == 0x25);
static_assert(offsetof(WallRunLeap, state_flags) == 0xe8);
static_assert(offsetof(WallRunLeap, cache) == 0xf0);
static_assert(offsetof(WallRunLeap, proc_flags) == 0xf8);
static_assert(offsetof(WallRunLeap, hero_handle) == 0x100);
static_assert(offsetof(WallRunLeap, hero_to_local) == 0x144);
static_assert(offsetof(WallRunLeap, wall_handle) == 0x184);
static_assert(offsetof(WallRunLeap, wall_to_world) == 0x188);
static_assert(offsetof(WallRunLeap, wall_to_local) == 0x1c8);
static_assert(offsetof(WallRunLeap, vel) == 0x208);
static_assert(offsetof(WallRunLeap, decel) == 0x220);
static_assert(offsetof(WallRunLeap, pos) == 0x234);
static_assert(offsetof(WallRunLeap, from_normal) == 0x24c);
static_assert(offsetof(WallRunLeap, target) == 0x264);
static_assert(offsetof(WallRunLeap, normal) == 0x27c);
static_assert(offsetof(WallRunLeap, offset) == 0x2ac);
static_assert(offsetof(WallRunLeap, flight_time) == 0x2c4);
static_assert(offsetof(WallRunLeap, grab_time) == 0x2d4);
static_assert(offsetof(WallRunLeap, hands) == 0x2dc);
static_assert(offsetof(WallRunLeap, lines) == 0x2e0);
static_assert(offsetof(WallRunLeap, phase) == 0x2e8);
static_assert(sizeof(WallRunLeap) == 0x2f0);
static_assert(offsetof(WallRunLeapLocal, batch_flags) == 0x25);
static_assert(offsetof(WallRunLeapLocal, tm) == 0x110);
static_assert(sizeof(WallRunLeapLocal) == 0x140);
static_assert(offsetof(WallRunLeapRequest, hero_ref) == 0x24);
static_assert(offsetof(WallRunLeapRequest, wall_ref) == 0x38);
static_assert(offsetof(WallRunLeapRequest, l_normal) == 0x4c);
static_assert(sizeof(WallRunLeapRequest) == 0x58);

}  // namespace msm2::wallrun
