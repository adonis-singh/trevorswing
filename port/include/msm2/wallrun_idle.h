// MSM2 HeroStateWallRunIdle, the stop at the top of a wall run (requested by the wall run's top exit in
// CheckTransitions 0x1422150, ctor 0x1417d70): the driver Hero::HeroStateWallRunIdleLocal (0x248 bytes, vtable
// 0x546c540) holds the hero against the wall at the hover distance and picks the exit; the processor
// Hero::HeroStateWallRunIdle (0xb25df00, 0x190 bytes, vtable 0x546c438) plays the idle anims and moves the mover
// by the driver's action message. RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallrun_layout.h"
#include "msm2/wallrun_reentry.h"

namespace msm2::wallrun {

struct WallRunIdleLocal {  // 0x248 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10 component actor (transform at [+0])
  float time_scale;  // +0x18 the batches pass dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 the batches skip the driver unless bit 0 is set and bit 1 clear
  uint8_t pad_26[0xc2];
  uint8_t state_flags;  // +0xe8 State::OnEnter 0x3673ab0 sets bit 2
  uint8_t state_e9;  // +0xe9 State::OnEnter: request +0x21
  uint8_t pad_ea[0x6];
  uint64_t update_desc;  // +0xf0 OnEnter: 0x3505f00("HeroStateWallRunIdleUpdate")
  uint64_t msgdesc;  // +0xf8 OnEnter: 0x3505f00("HeroStateWallRunIdleAction")
  uint8_t driver_f100;  // +0x100 StateDriverBase::OnEnter 0x3678b70: request +0x21
  uint8_t pad_101[0x7];
  float msg_time;  // +0x108 StateDriver: clock of the last message (0x3678e20), -1 none
  uint8_t pad_10c[0x4];
  uint64_t tm;  // +0x110 HeroTransitionManager
  uint8_t pad_118[0x10];
  uint64_t cache;  // +0x128 HeroPointerCache
  uint8_t pad_130[0x10];
  uint32_t wall_handle;  // +0x140 base OnEnter 0x1414180: the request's wall entity
  Mat4 to_world;  // +0x144 wall frame -> world (vf19 0x14142d0)
  Mat4 to_local;  // +0x184 world -> wall frame rotation rows (+0x184/+0x194/+0x1a4)
  Vec3 base_stick_dir;  // +0x1c4 vf20 0x1414470
  float base_stick_mag;  // +0x1d0 vf20
  uint8_t base_held;  // +0x1d4 vf20: kWallRun 0x74465ea1 held
  uint8_t pad_1d5[0x3];
  Vec3 point;  // +0x1d8 world wall point
  Vec3 l_point;  // +0x1e4 in the wall frame (request +0x2c)
  Vec3 normal;  // +0x1f0 world wall normal
  Vec3 l_normal;  // +0x1fc (request +0x38)
  Vec3 vel_dir;  // +0x208 world direction along the wall: horizontal, or (0, 1, 0) when it pointed up
  Vec3 l_vel_dir;  // +0x214
  Vec3 l_feet;  // +0x220 HeroMoverManager feet offset in the wall frame (direction, no translation)
  Vec3 feet;  // +0x22c world
  float hover;  // +0x238 hover distance from the wall (1e30 until the first motion step)
  float lock_time;  // +0x23c OnExit locks ability 0x16 for this long when above 1e-4 (0.25 at OnEnter)
  float stick_time;  // +0x240 time with the stick above 0.05
  uint8_t leave;  // +0x244 the motion's ground / contact / platform checks: jump off at the next check
  uint8_t exit_event;  // +0x245 OnExit posts the exit event 0x9d2744ef
  uint8_t pad_246[0x2];
};

// The processor; its base is HeroStateWallRunBase (OnEnter 0x1413870, OnExit 0x14138d0, vf20 0x1413920).
struct WallRunIdleRemote {  // 0x190 bytes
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
  uint32_t anim;  // +0x188 the anim playing
  uint32_t next_anim;  // +0x18c the anim after it
};

#pragma pack(push, 1)
struct WallRunIdleRequest {  // 0x50 bytes, ctor 0x1417d70 on 0x1413b30
  uint32_t type;  // +0x00 u32 global 0xb25df7c
  uint8_t size;  // +0x04 0x50
  uint8_t base05[0x1c];
  uint8_t f21;  // +0x21
  uint8_t pad_22[0x2];
  uint64_t wall_ref;  // +0x24 wall entity reference
  Vec3 point;  // +0x2c wall entity frame (0x14140a0)
  Vec3 normal;  // +0x38 wall entity frame ((0, 0, 1) from the ctor)
  Vec3 vel_dir;  // +0x44 wall entity frame (0x1417eb0; (0, 1, 0) from the ctor)
};
#pragma pack(pop)

// The action message of the motion 0x1419350 (StateDriver_SendMessageA to the processor's vf15).
struct WallRunIdleMessage {
  Vec3 disp;  // 0xcb86ef8f
  Vec3 facing;  // 0xb37847ee
};

// The engine side of the driver.
struct WallRunIdleLocalCalls : WallRunReentryCalls {
  // Base OnEnter 0x1414180, input vf20 0x1414470 and the wall frame vf19 0x14142d0, as in WallRunWorld.
  virtual float TimeInState() = 0;  // 0x3673d70(this)
  virtual bool CacheActionHeld(uint32_t hash) = 0;
  virtual Vec3 StickWorld(float* mag, float* angle) = 0;
  virtual void AbilityLock() = 0;
  virtual void CameraEnterFlags() = 0;
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;
  virtual void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) = 0;
  virtual void Cache2d8Enter() = 0;
  // HeroMoverManager [cache+0xf0]: 0x10ba910(m), then the feet offset +0xd24. False without a manager.
  virtual bool ManagerFeet(Vec3* v) = 0;
  virtual void WallInfo(const Vec3& normal, const Vec3& vel_dir) = 0;  // 0xf331d0(actor, &normal, &vel_dir, null)
  virtual uint64_t MessageDesc(const char* name) = 0;  // 0x3505f00(name)
  // CheckTransitions 0x14182d0; tm = [this+0x110].
  virtual bool AssistLocked() = 0;  // 0x1138980(tm)
  virtual uint32_t Tm7d0() = 0;  // tm u32 +0x7d0
  virtual bool JumpButton() = 0;  // 0x1138710(tm)
  virtual void JumpButtonConsume() = 0;  // 0x11396c0(tm, 0x1136bc0(), 0.0)
  virtual bool JumpPressed(float window) = 0;  // 0x11389d0(tm, 1, window): HeroButtonCache_Pressed jump
  virtual bool TryFallReact(const Vec3& point, const Vec3& normal) = 0;  // tm +0x638 0x112b5c0
  virtual bool TryJump(const Vec3& vel_dir, const Vec3& normal, bool a, bool b) = 0;  // tm +0x2c0 0x1111680
  virtual bool Try7a0(const Vec3& v) = 0;  // tm +0x7a0 0x11319b0(1, &v)
  virtual bool LedgePoint(Vec3* p) = 0;  // vf21 0x1414570: 0xf509c0([cache+0x290], p)
  // vf21: tm +0x520 0x1123280(tm, &point, &normal, handle, &vel_dir)
  virtual bool TransitionWallCrawl(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel_dir) = 0;
  virtual bool Fall(const Vec3& vel) = 0;  // tm +0xb0 (TransitionFall 0x1103dc0)(tm, &vel, 1, 0)
  virtual bool TryPointLaunch() = 0;  // tm +0x400 0x111cb10(0x4000, 0)
  virtual bool TryYankCollectible() = 0;  // tm +0x250 0x110c770
  // OnExit 0x14186a0: the base OnExit 0x1414280, as in WallRunExitCalls.
  virtual void BaseExit() = 0;
  virtual void AbilityUnlock() = 0;
  virtual void Cache2d8Exit() = 0;
  // HeroAbilityLock [cache+0x60] vf+0x50 (IndexLockComponent vf10)(0x16, 2, t); nothing without the lock.
  virtual void TimedLock(float t) = 0;
  // 0x29ba730(this, &h); 0x2a3eea0(0x14bb51c20, 0x9d2744ef, h, 0, 0, 0, 0, 0, 1, 0.0f, 0.0f, 0, 0).
  virtual void ExitSound() = 0;
  // The motion 0x1419350.
  virtual bool MoverOnGround() = 0;  // mover [cache+0xf8] +0x45d (the mover is not null-checked)
  virtual uint32_t MoverGroundEntity() = 0;  // mover +0x400
  virtual float MoverGroundDist() = 0;  // mover +0x440
  // CVCResolver (component 0xc22b880) contact list 0x351f060(comp, &n): n, 0 without the component or list.
  virtual int32_t ContactCount() = 0;
  // Component 0xc22cbe0 of the entity 0x28a8970(&handle); null without entity or component.
  virtual const void* Platform(uint32_t handle) = 0;
  virtual Vec3 PlatformVelocity(const void* platform) = 0;  // 0x352f760: RotateVector(+0x1b4 quat, +0x114)
  virtual float Clearance() = 0;  // 0x1414020(cache)
  // HeroMoverManager [cache+0xf0]: 0x350d190(m, &v, 1, 0, 1, 0), 0x350d2f0(m, &v, 1, 0, 1), 0x350d030(m, &v, 1, 0, 1).
  virtual void Feet(const Vec3& v) = 0;
  // The hover distance 0x1413e00(actor, &point, &normal, 0.65).
  virtual bool HeroConfigB0(float* v) = 0;  // 0x107dd60(actor component 0xb220220) +0xb0; false without
  virtual const WallRunProbe* ProbeComponent() = 0;  // actor component 0xb1f48c0; null without
  virtual const Mat4* ActorMatrix() = 0;  // [actor]; null: the identity 0x14a019980
  virtual void SendAction(const WallRunIdleMessage& m) = 0;  // StateDriver_SendMessageA 0x3678bf0 on [this+0xf8]
  // The batch 0x1418800.
  virtual double Now() = 0;  // img+0xc10e6e0
  // [this+0xf0] message: 0x3536d00(&msg, actor, 0), 0x3678d40(this, &msg, 0.05) sets 0xe3c752bb = since, then
  // 0x3678e20 sends it (and stamps msg_time with the clock).
  virtual void SendUpdate(float since) = 0;
};

// The engine side of the processor.
struct WallRunIdleRemoteCalls {
  virtual uint32_t ResolveHandle(uint64_t ref) = 0;  // 0x34d2e50(&ref, &out)
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;  // 0x28a8970 entity: [e] +0, +0x70
  virtual void MoverWallAttach(uint32_t handle) = 0;  // 0x119f190(this, &out, handle)
  virtual void MoverFlagsSet() = 0;  // 0x119e1c0(actor): MoverStandard +0x77c |= 0xa0
  virtual void MoverFlagsClear() = 0;  // MoverStandard +0x77c &= ~0xa0
  virtual void MoverWallDetach() = 0;  // 0x119e140(this, 1)
  virtual void ExitA8() = 0;  // [cache+0xa8] ? vf+0x58(o, 4)
  virtual void AnimRequest(uint32_t anim) = 0;  // 0x3673ad0(this, anim, -1.0f)
  // 0x3673e50(this, t, 0): the actor anim component's graph 0x28cb900(graph, t, 0), layer 0's clip within t of its
  // end (false while it loops); true without the component.
  virtual bool AnimNearEnd(float t) = 0;
  // 0x3674ba0(this, &msg, 0) with both fields: MoverStandard_Move 0x35145b0(mover, &disp, &facing, 0, 0).
  virtual void Move(const Vec3& disp, const Vec3& facing) = 0;
};

// The ctor 0x1417d70 (on 0x1413b30, 0x119e0f0, TransitionData_InitBase 0x3674cd0): type, size 0x50, normal
// (0, 0, 1), vel_dir (0, 1, 0), the rest zero. typeId = u32 global 0xb25df7c.
WallRunIdleRequest NewIdleRequest(uint32_t typeId);
// 0x1418f80: the wall frame values to world (feet as a direction, the point with the translation), then
// WallInfo(normal, vel_dir).
void IdleFrame(WallRunIdleLocal& d, WallRunIdleLocalCalls& c);
// 0x1418cf0: the world values back into the wall frame.
void IdleToLocal(WallRunIdleLocal& d);
// 0x1413e00(actor, &point, &normal, k) with k = 0.65: r - min(edge, k / tan(angle(up, normal)), 0.75 r), r the
// hero config's +0xb0 (0.5 without), edge the nearest of the probe's slots 1 and 2 along the flattened normal
// (0 when neither is valid; the slope limit 0 when normal.y <= 1e-4).
float IdleHover(const Vec3& point, const Vec3& normal, float k, WallRunIdleLocalCalls& c);
// 0x14189e0(this, &out, dt): the displacement toward the wall point plus the flattened normal times the hover
// distance, at most 2 dt long.
Vec3 IdlePull(const WallRunIdleLocal& d, float dt, WallRunIdleLocalCalls& c);
// 0x1419350(this, dt): the frame, vf20, the leave checks, hover toward Clearance at 10/s, the feet, the pull and
// the facing (vel_dir, or -normal when vel_dir.y > 0.5) in the action message, stick_time, the frame back.
void IdleMotion(WallRunIdleLocal& d, float dt, WallRunIdleLocalCalls& c);
// 0x1417f90 (vf11): the base OnEnter, the request's frame values, the feet from the HeroMoverManager, the frame,
// vel_dir along the wall (or up), the descriptors.
void IdleOnEnter(WallRunIdleLocal& d, const WallRunIdleRequest& q, WallRunIdleLocalCalls& c);
// 0x14182d0 (vf12): FallReact; unlocked, a jump straight up and slot 0x7a0; released, the wall crawl from 0.75 above
// the point; jump off (Fall with twice the normal) on the jump button or leave; PointLaunch, Yank; with the stick
// held hard or long, the wall run again along vel_dir (vf22); a jump press within 0.25 s, the wall jump.
// W = [cache+0x290], tm = [this+0x110] for vf22.
bool IdleCheckTransitions(WallRunIdleLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                          WallRunIdleLocalCalls& c);
// 0x14186a0 (vf13): the base OnExit, the timed lock, the exit event.
void IdleOnExit(const WallRunIdleLocal& d, WallRunIdleLocalCalls& c);
// One driver of the batch 0x1418790 (skipped unless batch_flags bit 0 is set and bit 1 clear): the motion with
// dt * time_scale.
void IdleUpdate(WallRunIdleLocal& d, float dt, WallRunIdleLocalCalls& c);
// One driver of the batch 0x1418800 under the same flags: vf19 (0x1415710), the frame, then after 0.005 s in the
// state the update message once 0.25 s passed since the last message (1e6 for msg_time -1).
void IdleRefresh(WallRunIdleLocal& d, WallRunIdleLocalCalls& c);

// 0x1417a10 (vf11): the base OnEnter, then the anims from vel_dir and the normal in world space: up (y >= 0.7)
// 0x2f0e6f14, else (NaN too) 0x8675ac51 / 0x36b38cfd by the side of vel_dir; next 0xbdac1ab7 when y > 0.7, else
// 0x43f683a. Requests anim.
void IdleProcEnter(WallRunIdleRemote& p, const WallRunIdleRequest& q, WallRunIdleRemoteCalls& c);
// 0x14138d0 (vf13; its vf18 is empty here).
void IdleProcExit(WallRunIdleRemoteCalls& c);
// 0x1417be0 (vf15).
void IdleProcReceive(const WallRunIdleMessage& m, WallRunIdleRemoteCalls& c);
// One processor of the batch 0x1417c30 (flags as the driver's): next_anim once the clip is within 0.05 s of its end.
void IdleProcAnim(WallRunIdleRemote& p, WallRunIdleRemoteCalls& c);
// One processor of the batch 0x1417d00: vf20 0x1413920, the wall frame.
void IdleProcFrame(WallRunIdleRemote& p, WallRunIdleRemoteCalls& c);

static_assert(offsetof(WallRunIdleLocal, actor) == 0x10);
static_assert(offsetof(WallRunIdleLocal, time_scale) == 0x18);
static_assert(offsetof(WallRunIdleLocal, batch_flags) == 0x25);
static_assert(offsetof(WallRunIdleLocal, state_flags) == 0xe8);
static_assert(offsetof(WallRunIdleLocal, update_desc) == 0xf0);
static_assert(offsetof(WallRunIdleLocal, msgdesc) == 0xf8);
static_assert(offsetof(WallRunIdleLocal, driver_f100) == 0x100);
static_assert(offsetof(WallRunIdleLocal, msg_time) == 0x108);
static_assert(offsetof(WallRunIdleLocal, tm) == 0x110);
static_assert(offsetof(WallRunIdleLocal, cache) == 0x128);
static_assert(offsetof(WallRunIdleLocal, wall_handle) == 0x140);
static_assert(offsetof(WallRunIdleLocal, to_world) == 0x144);
static_assert(offsetof(WallRunIdleLocal, to_local) == 0x184);
static_assert(offsetof(WallRunIdleLocal, base_stick_dir) == 0x1c4);
static_assert(offsetof(WallRunIdleLocal, base_stick_mag) == 0x1d0);
static_assert(offsetof(WallRunIdleLocal, base_held) == 0x1d4);
static_assert(offsetof(WallRunIdleLocal, point) == 0x1d8);
static_assert(offsetof(WallRunIdleLocal, l_point) == 0x1e4);
static_assert(offsetof(WallRunIdleLocal, normal) == 0x1f0);
static_assert(offsetof(WallRunIdleLocal, l_normal) == 0x1fc);
static_assert(offsetof(WallRunIdleLocal, vel_dir) == 0x208);
static_assert(offsetof(WallRunIdleLocal, l_vel_dir) == 0x214);
static_assert(offsetof(WallRunIdleLocal, l_feet) == 0x220);
static_assert(offsetof(WallRunIdleLocal, feet) == 0x22c);
static_assert(offsetof(WallRunIdleLocal, hover) == 0x238);
static_assert(offsetof(WallRunIdleLocal, lock_time) == 0x23c);
static_assert(offsetof(WallRunIdleLocal, stick_time) == 0x240);
static_assert(offsetof(WallRunIdleLocal, leave) == 0x244);
static_assert(offsetof(WallRunIdleLocal, exit_event) == 0x245);
static_assert(sizeof(WallRunIdleLocal) == 0x248);
static_assert(offsetof(WallRunIdleRemote, cache) == 0xf0);
static_assert(offsetof(WallRunIdleRemote, wall_handle) == 0x100);
static_assert(offsetof(WallRunIdleRemote, to_world) == 0x104);
static_assert(offsetof(WallRunIdleRemote, to_local) == 0x144);
static_assert(offsetof(WallRunIdleRemote, anim) == 0x188);
static_assert(offsetof(WallRunIdleRemote, next_anim) == 0x18c);
static_assert(sizeof(WallRunIdleRemote) == 0x190);
static_assert(offsetof(WallRunIdleRequest, wall_ref) == 0x24);
static_assert(offsetof(WallRunIdleRequest, vel_dir) == 0x44);
static_assert(sizeof(WallRunIdleRequest) == 0x50);

}  // namespace msm2::wallrun
