// MSM2 HeroStateWallRunJump, the hop from a wall run toward the ledge above (requested by TransitionWallRunJump
// 0x1129240): the driver Hero::HeroStateWallRunJumpLocal (0x218 bytes, vtable 0x546c7f8) flies a ballistic arc
// whose gravity points into the wall (minus the request normal), in the wall entity's frame; the processor
// Hero::HeroStateWallRunJump (0xb25e260, 0x480 bytes, vtable 0x546c6f0) moves the mover and predicts the landing.
// RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/landing_predictor.h"
#include "msm2/math.h"
#include "msm2/wallrun_layout.h"
#include "msm2/wallrun_reentry.h"

namespace msm2::wallrun {

struct WallRunJumpLocal {  // 0x218 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10 component actor (transform at [+0])
  float time_scale;  // +0x18 batch 0x141b790: the motion gets dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 batch 0x141b790 updates the driver when bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter 0x3673ab0 sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x6];
  uint64_t update_desc;  // +0xf0 OnEnter: 0x3505f00("HeroStateWallRunJumpUpdate")
  uint64_t msgdesc;  // +0xf8 OnEnter: 0x3505f00("HeroStateWallRunJumpAction"), sent by the batch 0x141b790
  uint8_t driver_f100;  // +0x100 StateDriverBase::OnEnter 0x3678b70: request +0x21
  uint8_t pad_101[0xf];
  uint64_t tm;  // +0x110 HeroTransitionManager
  uint8_t pad_118[0x10];
  uint64_t cache;  // +0x128 HeroPointerCache
  uint8_t pad_130[0x10];
  uint32_t wall_handle;  // +0x140 base OnEnter 0x1414180: the request's wall entity
  Mat4 to_world;  // +0x144 wall frame -> world (0x14142d0)
  Mat4 to_local;  // +0x184 world -> wall frame rotation rows (+0x184/+0x194/+0x1a4)
  Vec3 base_stick_dir;  // +0x1c4 0x1414470: StickWorldDirection without the angle
  float base_stick_mag;  // +0x1d0 0x1414470
  uint8_t base_held;  // +0x1d4 0x1414470: kWallRun 0x74465ea1 held (input object [[cache+0xa0]+0x50])
  uint8_t pad_1d5[0x3];
  uint32_t f1d8;  // +0x1d8 request +0x48
  Vec3 vel;  // +0x1dc world velocity
  Vec3 l_vel;  // +0x1e8 velocity in the wall frame (request +0x4c)
  Vec3 grav_dir;  // +0x1f4 world gravity direction
  Vec3 l_grav_dir;  // +0x200 gravity direction in the wall frame (minus the request normal)
  float grav;  // +0x20c gravity (request +0x58)
  float grav_down;  // +0x210 gravity once the velocity points along grav_dir (request +0x5c)
  float fall_time;  // +0x214 batch 0x141b790: time with 0x3673dc0(this, 0) true, else 0
};

// The processor; its base is HeroStateWallRunBase (OnEnter 0x1413870, OnExit 0x14138d0, vf20 0x1413920).
struct WallRunJumpRemote {  // 0x480 bytes, ctor 0x141a370
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10
  float time_scale;  // +0x18 the batches pass dt * time_scale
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
  predict::TrajectoryResult pred;  // +0x188 landing prediction (phase A 0x141a8b0)
  uint32_t anim;  // +0x430 request +0x44; 0 when the clip is not found
  Vec3 grav_dir;  // +0x434 world gravity direction
  Vec3 l_grav_dir;  // +0x440 gravity direction in the wall frame (minus the request normal)
  Vec3 vel;  // +0x44c world velocity (receiver: disp / dt)
  Vec3 l_vel;  // +0x458 velocity in the wall frame (request +0x4c)
  float fall_speed;  // +0x464 receiver: speed against grav_dir minus dt * grav / 2
  float grav;  // +0x468 request +0x58, then the message's 0x5bf7469f
  float clip_land;  // +0x46c clip range 0x4ca735f3 (0.15; half the clip length when not >= 0)
  float clip_end;  // +0x470 clip range 0x85074850 (-1)
  uint32_t fx_a;  // +0x474 landing effect handles
  uint32_t fx_b;  // +0x478
  uint8_t ev_land;  // +0x47c event 0xc2b52c3b value (0xff none): 1 starts fx_a, 2 fx_b, others both
  uint8_t ev_stop;  // +0x47d event 0x430d2232 value (0xff none): stops both
  uint8_t pad_47e[0x2];
};

// The action message of the batch 0x141b790 (StateDriver_SendMessageA to the processor's vf15).
struct WallRunJumpMessage {
  Vec3 disp;  // 0xcb86ef8f
  Vec3 forward;  // 0xb37847ee
  float grav;  // 0x5bf7469f
};

#pragma pack(push, 1)
struct WallRunJumpEnterRequest {  // 0x60 bytes, ctor 0x141a320 (TransitionWallRunJump 0x1129240)
  uint8_t pad_0[0x21];
  uint8_t f21;  // +0x21
  uint8_t pad_22[0x2];
  uint64_t wall_ref;  // +0x24 wall entity reference
  Vec3 point;  // +0x2c wall entity frame (0x35361d0)
  Vec3 normal;  // +0x38 wall entity frame (0x3535ac0)
  uint32_t anim;  // +0x44
  uint32_t f48;  // +0x48 -> f1d8
  Vec3 vel;  // +0x4c wall entity frame (0x141a690)
  float grav;  // +0x58 20 by default
  float grav_down;  // +0x5c 20 by default
};
#pragma pack(pop)

struct WallRunJumpLocalCalls : WallRunReentryCalls {
  virtual const WallRunJumpRemote& Remote() = 0;  // 0x119f3f0(this) = 0x3674340([this+0x48])
  // Component 0xb25e260 of actor a = [this+0x10]: u16 a+0x88 ? Actor_FindComponent(a+0x80) : 0x29bea20(a+0x58).
  virtual const WallRunJumpRemote& RemoteComponent() = 0;
  virtual Vec3 Position() = 0;  // Driver_ActorPosition 0x29ba760(this)
  // 0x28a8970(&handle) -> entity -> [entity]: matrix at +0, scale at +0x70. False without entity or transform.
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;
  virtual const Mat4* ActorMatrix() = 0;  // **(this+0x10); null: the identity 0x14a019980
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] vf+0x80(m, &v, 0)
  virtual float FrameRate() = 0;  // 0x2c82a80(0xc0b28b0): the frame rate of mode +0x2c (30 for mode 0)
  virtual bool InPhase() = 0;  // 0x3673dc0(this, 0)
  virtual bool Fall() = 0;  // [this+0x110] vf+0xb0 (TransitionFall 0x1103dc0)(tm, &zero3, 1, 0)
  // Base OnEnter 0x1414180 and input 0x1414470, as in WallRunWorld.
  virtual float TimeInState() = 0;  // 0x3673d70(this)
  virtual bool CacheActionHeld(uint32_t hash) = 0;
  virtual Vec3 StickWorld(float* mag, float* angle) = 0;
  virtual void AbilityLock() = 0;
  virtual void CameraEnterFlags() = 0;
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;
  virtual void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) = 0;
  virtual void Cache2d8Enter() = 0;
  // HeroCameraManager [cache+0x108]: 0xf74590(cam+0xc98, 0), then +0x13c = 0x105cee0(cam), u16 +0x148 = 1.
  virtual void CameraJumpEnter() = 0;
  virtual uint64_t MessageDesc(const char* name) = 0;  // 0x3505f00(name)
  // Base OnExit 0x1414280, as in WallRunExitCalls.
  virtual void BaseExit() = 0;
  virtual void AbilityUnlock() = 0;
  virtual void Cache2d8Exit() = 0;
  virtual void CameraJumpExit() = 0;  // HeroCameraManager: 0xf74590(cam+0xc98, 1), +0x13c..+0x147 = 0
  // StateDriver_SendMessageA 0x3678bf0 on [this+0xf8] with 0xcb86ef8f disp, 0xb37847ee forward, 0x5bf7469f grav.
  virtual void SendJumpAction(const Vec3& disp, const Vec3& forward, float grav) = 0;
};

// The engine side of the processor.
struct WallRunJumpRemoteCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;  // as WallRunJumpLocalCalls
  // 0x119f190(this, &out, handle): with the wall entity's record (0x35357e0) and a mover [cache+0xf8],
  // 0x3534390(0x35139d0(), handle, 1, 0).
  virtual void MoverWallAttach(uint32_t handle) = 0;
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor): MoverStandard (0xc22b320) +0x77c |= 0xa0
  virtual void MoverFlagsClear() = 0;  // MoverStandard +0x77c &= ~0xa0
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual void ExitA8() = 0;  // [cache+0xa8] ? vf+0x58(o, 4)
  virtual void WallInfo(const Vec3& normal, const Vec3& vel_dir) = 0;  // 0xf331d0(actor, &normal, &vel_dir, null)
  // Animation graph [cache+0x50]: 0x28ce180(g, &h, anim, 1), EntityRegistry_Lookup(0x14ba9da60, h), released by
  // 0x28cc150(g, h) after the ranges are read. 0: no clip.
  virtual uint64_t ClipLookup(uint32_t anim) = 0;
  virtual float ClipRange(uint64_t clip, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, clip, hash)
  virtual float ClipLength(uint64_t clip) = 0;  // clip +0x400
  virtual void AnimRequest(uint32_t anim) = 0;  // AnimGraph_Request(g, &h, anim, 0, -1.0f, 0)
  virtual float AnimTime() = 0;  // 0x28cc750(g, 0)
  virtual float AnimRate() = 0;  // 0x28cc700(g, 0)
  virtual float AnimLength() = 0;  // 0x28cc330(g, 0)
  virtual void SetAnimRate(float rate) = 0;  // 0x28ce590(g, rate, 0)
  // Two 0x29b9ef0(this, &desc) registrations of the event callback 0x141a560 (JumpEvent) for the event types
  // [0x14ba461d0] and [0x14ba461e8].
  virtual void RegisterEvents() = 0;
  virtual void Move(const Vec3& disp, const Vec3& forward) = 0;  // MoverStandard_Move([cache+0xf8], .., 0, 0)
  virtual float Dt() = 0;  // State_Dt 0x29ba820(this)
  virtual float LandOffset() = 0;  // 0x107dd60(actor component 0xb220220) +0xb0
  virtual Vec3 ActorPosition() = 0;  // [actor] +0x30; (-1048576, -1048576, -1048576) without a transform
  virtual void Predict(predict::TrajectoryResult& r, const predict::PredictArgs& a) = 0;  // 0x1455380(actor, ..)
  // Effect manager [cache+0x2e8]: 0xab25e0(fx, h, 0, 0) stop, 0xaac7a0(fx, h, 3, variant, 0, 0, 0) start,
  // 0xab5290(fx, h, entity, &p, 0) place.
  virtual bool HasEffects() = 0;
  virtual void StopEffect(uint32_t* h) = 0;
  virtual void StartEffect(uint32_t* h, uint8_t variant) = 0;
  virtual void PlaceEffect(uint32_t h, uint32_t entity, const Vec3& p) = 0;
};

// 0x141ba30(this, &out, dt): one step of the arc; returns the displacement. Past the apex (velocity along
// grav_dir) gravity becomes grav_down; when the remote predicts a landing, the displacement along grav_dir stops
// at the landing plane. Also calls 0x107dd60([cache+0x80]) and drops the result.
Vec3 JumpMotion(WallRunJumpLocal& d, float dt, WallRunJumpLocalCalls& c);
// 0x141b0d0 (vf12): landed (0x141bf00) on a valid probe wall: back to the wall run (vf22 0x1414610) at the
// actor's foot on the wall plane plus the mover velocity along the wall (at least 8, divided by the time scale);
// landed without a wall, or 0.12 s of InPhase: Fall. W = [cache+0x290], tm = [this+0x110].
bool JumpCheckTransitions(WallRunJumpLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                          WallRunJumpLocalCalls& c);
// 0x141b5f0 (vf19): the wall frame 0x14142d0, then vel and grav_dir from the wall frame values.
void JumpFrame(WallRunJumpLocal& d, WallRunJumpLocalCalls& c);
// 0x141afb0 (vf11): the base OnEnter, the arc from the request, vf19 again, the camera and the descriptors.
void JumpOnEnter(WallRunJumpLocal& d, const WallRunJumpEnterRequest& q, WallRunJumpLocalCalls& c);
// 0x141b5a0 (vf13): the base OnExit and the camera.
void JumpOnExit(WallRunJumpLocalCalls& c);
// One driver of the batch 0x141b790 (skipped unless batch_flags bit 0 is set and bit 1 clear): the motion step
// with dt * time_scale, the action message, and fall_time.
void JumpUpdate(WallRunJumpLocal& d, float dt, WallRunJumpLocalCalls& c);
// One driver of the batch 0x141b990: vf19 (0x1415710 with dt * time_scale, which vf19 ignores) under the same
// flags.
void JumpRefresh(WallRunJumpLocal& d, WallRunJumpLocalCalls& c);

// 0x1419aa0 (vf11): the base OnEnter (State::OnEnter, the wall handle, vf20, MoverWallAttach, MoverFlagsSet),
// the arc from the request, the clip's ranges, vf20 again, the anim, the predictor reset, the events.
void JumpProcEnter(WallRunJumpRemote& p, const WallRunJumpEnterRequest& q, WallRunJumpRemoteCalls& c);
// 0x1419f10 (vf13): the base OnExit 0x14138d0 (its vf18 is empty here) and the effects stopped.
void JumpProcExit(WallRunJumpRemote& p, WallRunJumpRemoteCalls& c);
// 0x1419ce0 (vf15): moves the mover by the message's displacement; vel = disp / dt.
void JumpProcReceive(WallRunJumpRemote& p, const WallRunJumpMessage& m, WallRunJumpRemoteCalls& c);
// 0x1419f70 (vf20, the batch 0x141a2b0): the wall frame 0x1413920, grav_dir and vel from the wall frame values,
// WallInfo(-grav_dir, vel along the wall).
void JumpProcFrame(WallRunJumpRemote& p, WallRunJumpRemoteCalls& c);
// 0x141a8b0 (the batch 0x141a240; its dt * time_scale goes unused): the landing prediction from the actor, the
// anim rate 0x141a6e0, the landing effects.
void JumpProcPredict(WallRunJumpRemote& p, WallRunJumpRemoteCalls& c);
// 0x141a4a0: the wall probe's up while this state is current (0xf56fe0; its normal is -grav_dir): the velocity
// along the wall, Norm(vel - grav_dir * (grav_dir . vel)).
Vec3 JumpProbeUp(const WallRunJumpRemote& p);
// 0x141a560: the event callback.
void JumpEvent(WallRunJumpRemote& p, uint32_t type, uint8_t value);

static_assert(offsetof(WallRunJumpLocal, actor) == 0x10);
static_assert(offsetof(WallRunJumpLocal, time_scale) == 0x18);
static_assert(offsetof(WallRunJumpLocal, batch_flags) == 0x25);
static_assert(offsetof(WallRunJumpLocal, state_flags) == 0xe8);
static_assert(offsetof(WallRunJumpLocal, state_e9) == 0xe9);
static_assert(offsetof(WallRunJumpLocal, update_desc) == 0xf0);
static_assert(offsetof(WallRunJumpLocal, msgdesc) == 0xf8);
static_assert(offsetof(WallRunJumpLocal, driver_f100) == 0x100);
static_assert(offsetof(WallRunJumpLocal, tm) == 0x110);
static_assert(offsetof(WallRunJumpLocal, cache) == 0x128);
static_assert(offsetof(WallRunJumpLocal, wall_handle) == 0x140);
static_assert(offsetof(WallRunJumpLocal, to_world) == 0x144);
static_assert(offsetof(WallRunJumpLocal, to_local) == 0x184);
static_assert(offsetof(WallRunJumpLocal, base_stick_dir) == 0x1c4);
static_assert(offsetof(WallRunJumpLocal, base_stick_mag) == 0x1d0);
static_assert(offsetof(WallRunJumpLocal, base_held) == 0x1d4);
static_assert(offsetof(WallRunJumpLocal, f1d8) == 0x1d8);
static_assert(offsetof(WallRunJumpLocal, vel) == 0x1dc);
static_assert(offsetof(WallRunJumpLocal, l_vel) == 0x1e8);
static_assert(offsetof(WallRunJumpLocal, grav_dir) == 0x1f4);
static_assert(offsetof(WallRunJumpLocal, l_grav_dir) == 0x200);
static_assert(offsetof(WallRunJumpLocal, grav) == 0x20c);
static_assert(offsetof(WallRunJumpLocal, grav_down) == 0x210);
static_assert(offsetof(WallRunJumpLocal, fall_time) == 0x214);
static_assert(sizeof(WallRunJumpLocal) == 0x218);
static_assert(offsetof(WallRunJumpEnterRequest, wall_ref) == 0x24);
static_assert(offsetof(WallRunJumpEnterRequest, vel) == 0x4c);
static_assert(sizeof(WallRunJumpEnterRequest) == 0x60);
static_assert(offsetof(WallRunJumpRemote, actor) == 0x10);
static_assert(offsetof(WallRunJumpRemote, time_scale) == 0x18);
static_assert(offsetof(WallRunJumpRemote, batch_flags) == 0x25);
static_assert(offsetof(WallRunJumpRemote, state_flags) == 0xe8);
static_assert(offsetof(WallRunJumpRemote, cache) == 0xf0);
static_assert(offsetof(WallRunJumpRemote, wall_handle) == 0x100);
static_assert(offsetof(WallRunJumpRemote, to_world) == 0x104);
static_assert(offsetof(WallRunJumpRemote, to_local) == 0x144);
static_assert(offsetof(WallRunJumpRemote, pred) == 0x188);
static_assert(offsetof(WallRunJumpRemote, pred.land) == 0x3d4);
static_assert(offsetof(WallRunJumpRemote, pred.timeToLand) == 0x424);
static_assert(offsetof(WallRunJumpRemote, pred.hit) == 0x42c);
static_assert(offsetof(WallRunJumpRemote, anim) == 0x430);
static_assert(offsetof(WallRunJumpRemote, grav_dir) == 0x434);
static_assert(offsetof(WallRunJumpRemote, l_grav_dir) == 0x440);
static_assert(offsetof(WallRunJumpRemote, vel) == 0x44c);
static_assert(offsetof(WallRunJumpRemote, l_vel) == 0x458);
static_assert(offsetof(WallRunJumpRemote, fall_speed) == 0x464);
static_assert(offsetof(WallRunJumpRemote, grav) == 0x468);
static_assert(offsetof(WallRunJumpRemote, clip_land) == 0x46c);
static_assert(offsetof(WallRunJumpRemote, clip_end) == 0x470);
static_assert(offsetof(WallRunJumpRemote, fx_a) == 0x474);
static_assert(offsetof(WallRunJumpRemote, ev_land) == 0x47c);
static_assert(offsetof(WallRunJumpRemote, ev_stop) == 0x47d);
static_assert(sizeof(WallRunJumpRemote) == 0x480);

}  // namespace msm2::wallrun
