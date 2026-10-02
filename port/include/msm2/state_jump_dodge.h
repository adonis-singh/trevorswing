// HeroStateJumpDodge (docs/re/abilities/dodge.md): the driver HeroStateJumpDodgeLocal (vtable 0x5456460, ClassInfo
// 0xb2467b0, 0x3e0 bytes); the motion overrides run as air_motion.cpp's `jd` branch. vf23 returns 0xd69724b0, vf63
// is empty like the base, vf70 (+0x230, a new slot) returns true.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_air.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_transition_jump.h"

namespace msm2::state {

// The driver after its HeroStateJumpLocal record (+0x3a0). Set by OnEnter 0x12e1ff0.
struct JumpDodgeTail {
  float animEnd;               // +0x3a0 actor value 0xf7b9026f (vf39): vf12 may leave and vf41 stops past this clip time
  Quat align;                  // +0x3a4 rotation from the clip's root motion to the stick direction (vf41, identity
                               // after use; to vf28)
  uint8_t alignOn;             // +0x3b4 vf41 aligns the facing each frame (never cleared by the driver)
  uint8_t pad3b5[3];
  const DodgeJumpEntry* data;  // +0x3b8 0x1086810([cache+0x168], request +0x91)
  uint8_t early;               // +0x3c0 request +0xa4 bit 0: vf25 holds the state for 0.35 s
  uint8_t f3c1;                // +0x3c1 request +0xa4 bit 1
  uint8_t f3c2;                // +0x3c2 request +0xa4 bit 2
  uint8_t pad3c3;
  uint32_t target;             // +0x3c4 request +0x9c: entity handle (OnExit releases its WAMTarget)
  Vec3 f3c8;                   // +0x3c8 0x1086c10([cache+0x168]) +0x128
  float lift;                  // +0x3d4 vf60 (1e30 at entry)
  float stickTime;             // +0x3d8 vf52: time the stick pushed along (> 0) or against (< 0) the motion
  uint8_t rootMotion;          // +0x3dc vf41 sends the clip's root motion until animEnd
  uint8_t f3dd;                // +0x3dd
  uint8_t f3de;                // +0x3de
  uint8_t f3df;                // +0x3df request +0xa4 bit 6
};
static_assert(sizeof(JumpDodgeTail) == 0x3e0 - 0x3a0 && offsetof(JumpDodgeTail, data) == 0x3b8 - 0x3a0 &&
              offsetof(JumpDodgeTail, target) == 0x3c4 - 0x3a0 && offsetof(JumpDodgeTail, rootMotion) == 0x3dc - 0x3a0);

struct JumpDodgeEnterCalls {
  virtual const DodgeJumpEntry* DataOf(uint8_t type) = 0;  // 0x1086810([cache+0x168], type)
  virtual void JumpOnEnter() = 0;                          // HeroStateJumpLocal OnEnter 0x12e82d0(this, request)
  virtual void AddCushion() = 0;                           // 0xafa480(actor): CeilingCushioner component
  virtual Vec3 Params128() = 0;                            // 0x1086c10([cache+0x168]) +0x128
  virtual Vec3 Forward() = 0;                              // actor transform row 2 (default 0xa019980)
  virtual void Cache1e8Enter() = 0;                        // 0xfb7150([cache+0x1e8])
  virtual void Cache208Enter() = 0;                        // 0xfc6630([cache+0x208], 1, 0, 0)
  virtual void Cache138Mark() = 0;                         // [cache+0x138] +0x1000c |= 1
};
// OnEnter 0x12e1ff0. request: the JumpDodge request (+0x34 direction, +0x91 dodge type, +0x9c target, +0xa4 bits).
void JumpDodgeOnEnter(AirMotionDriver& d, JumpDodgeTail& t, const uint8_t* request, JumpDodgeEnterCalls& c);

struct JumpDodgeExitCalls {
  virtual void Cache1e8Exit() = 0;               // 0xfb6360([cache+0x1e8]) when set
  virtual void Cache208Exit() = 0;               // 0xfc5da0([cache+0x208]) when set
  virtual void Cache138Unmark() = 0;             // [cache+0x138] +0x1000c &= ~1 when set
  virtual void Cache1a8Release() = 0;            // 0xf26f10([cache+0x1a8], 1) when set
  virtual uint64_t Entity(uint32_t handle) = 0;  // 0x28a8970(&handle), 0 when gone
  virtual void TargetRelease(uint64_t entity) = 0;  // its WAMTarget component (0xb2173d0): +0x108 &= ~0x100
  virtual void TimescaleEnd() = 0;               // 0x2daf240(0x9f97420, 9)
  virtual void Cache178Exit() = 0;               // 0x10b6c30([cache+0x178]) when set
  virtual void RemoveCushion() = 0;              // 0xafa4a0(actor)
  virtual void JumpOnExit() = 0;                 // HeroStateJumpLocal OnExit 0x12e8050(this, next)
};
// OnExit vf13 0x12e21e0. toLand: the next state is HeroStateJumpDodgeLandLocal (0xb2466b0), which keeps the
// [cache+0x208] and [cache+0x138] state.
void JumpDodgeOnExit(const JumpDodgeTail& t, bool toLand, JumpDodgeExitCalls& c);

struct JumpDodgeCheckCalls {
  virtual float AnimTime() = 0;  // 0x28cc750([cache+0x50], 0)
  virtual bool TmVf26() = 0;     // [drv+0x110] vf +0xd0
};
// vf12 0x12e2300 before the base CheckTransitions 0x12e8950: true when it left through HeroTransitionManager vf26.
bool JumpDodgeVf12(const JumpDodgeTail& t, JumpDodgeCheckCalls& c);

struct JumpDodgeTimeCalls {
  virtual bool Cache178Busy() = 0;   // 0x10b7f30([cache+0x178])
  virtual float TimeInState() = 0;   // 0x3673d70(drv)
  virtual bool TypeTimed() = 0;      // 0xf3c940(+0x354)
};
// vf25 0x12e3410.
bool JumpDodgeVf25(JumpDodgeTail& t, JumpDodgeTimeCalls& c);

// vf26 0x12e36f0: with requireJumpAnimToFinish, false while the hero graph's layer 0 plays; else jumpVf26().
template <class F>
bool JumpDodgeVf26(const JumpDodgeTail& t, const HeroObj50& g, F jumpVf26) {
  if (t.data->requireJumpAnimToFinish && (g.fa0 & 1) && !(g.fa8 & 1)) return false;
  return jumpVf26();
}

// vf27 0x12e3690: false while the hero graph's layer 0 plays, else jumpVf27() (JumpLocal vf27 0x12e9f30). The
// original also queries the clip time and drops it.
template <class F>
bool JumpDodgeVf27(const HeroObj50& g, F jumpVf27) {
  if ((g.fa0 & 1) && !(g.fa8 & 1)) return false;
  return jumpVf27();
}

// vf33 0x12e3650: cacheB8Vf678 is [cache+0xb8] vf +0x678, called only while +0x36a is clear.
template <class F>
bool JumpDodgeVf33(uint8_t f36a, F cacheB8Vf678) {
  return !f36a && cacheB8Vf678();
}

struct JumpDodgeVf39Calls {
  virtual void LoadEntityConfig() = 0;         // HeroStateJumpLocal_LoadEntityConfig 0x12eac20
  virtual float ActorValue(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
};
// vf39 0x12e2360 (once, while +0x360 is clear).
void JumpDodgeVf39(JumpDodgeTail& t, uint8_t f360, JumpDodgeVf39Calls& c);

// vf46 0x12e31a0: air control (airControl: JumpLocal vf46 0x12ed210) only with allowSpeedModificationUsingStick.
template <class F>
bool JumpDodgeVf46(const JumpDodgeTail& t, F airControl) {
  return t.data->allowSpeedModificationUsingStick && airControl();
}

// vf64 0x12e3730.
bool JumpDodgeVf64(JumpDodgeTimeCalls& c);

// vf67 0x12e3780 and vf68 0x12e37e0 (the same code). minTime: the tuning float at 0x99e7ab4.
bool JumpDodgeVf67(float minTime, JumpDodgeTimeCalls& c);

// What the JumpDodge overrides inside the air motion obtain beyond AirMotionEnv.
struct JumpDodgeMotionCalls {
  virtual Vec3 LayerRootTranslation() = 0;  // 0x28ccad0([cache+0x50], &out): out +0x14
  virtual RootMotion GraphRoot() = 0;       // [cache+0x50] +0x538, the block 0x28ccad0 copies
  virtual float AnimTime() = 0;             // 0x28cc750([cache+0x50], 0)
  // The motion message (0x3133b60, 0x3505730, 0x3678bf0): 0xcb86ef8f disp, 0xb37847ee facing, 0x7a248ff0 1.
  virtual void SendRootMotion(const Vec3& disp, const Vec3& facing) = 0;
  virtual float StateDt() = 0;              // State_Dt 0x29ba820(drv)
  virtual bool Lift(float* lift) = 0;       // 0x1053150([cache+0x228], &lift)
  virtual Vec3 Cushion(const Vec3& disp, float dt) = 0;  // 0xafa230(the actor's CeilingCushioner 0xae90720, &out,
                                                         // dt, &disp); disp when it has none
};

// vf41 0x12e23b0 before the base AirMotion 0x12eb300. While +0x3b4 and AlignMotionJointWithTravelDirection, with
// root motion: +0x3a4 = the rotation from the clip's root motion (in the actor's rows) to +0x150, +0x144 = the
// forward turned by it and flattened, then +0x3a4 = identity. Until the clip reaches animEnd while +0x3dc: sends
// the root motion (displacement in the basis of +0x144, or the actor's rows; facing turned by the clip rotation)
// instead of the base motion and returns true.
bool JumpDodgeRootMotion(AirMotionDriver& d, JumpDodgeTail& t, const Mat4& xf, JumpDodgeMotionCalls& c);

// vf22 0x12e2960: (backward, neutral, max(MinForwardStickSpeed, forward)) percentages of +0x308 with
// AllowSpeedModificationUsingStick, else neutral for all three; d = 0.7.
Speeds JumpDodgeVf22(const JumpDodgeTail& t, float f308);

// vf52 0x12e2a40 for mag > 0: the stick's alignment with vf49's displacement v49 picks a speed from b toward cc
// (along) or a (against); +0x3d8 counts the time on that side.
float JumpDodgeSpeed(JumpDodgeTail& t, const Vec3& dir, float mag, float a, float b, float cc, const Vec3& v49,
                     float stateDt);
template <class V49>
float JumpDodgeVf52(JumpDodgeTail& t, const Vec3& dir, float mag, float a, float b, float cc, V49 vf49,
                    JumpDodgeMotionCalls& c) {
  if (!(sf(mag) > sf(0.0f))) return b;
  const Vec3 v = vf49();
  const float stateDt = c.StateDt();
  return JumpDodgeSpeed(t, dir, mag, a, b, cc, v, stateDt);
}

// vf60 0x12e2da0 around the base vf60 (base()): takes back the last frame's lift from +0x25c unless +0x3d4 is 0 or
// 1e30, adds this frame's lift (0x1053150) to the displacement and +0x25c, then the ceiling cushion.
void JumpDodgeLiftUndo(AirMotionDriver& d, JumpDodgeTail& t);
Vec3 JumpDodgeLiftAdd(AirMotionDriver& d, JumpDodgeTail& t, Vec3 r, float lift, float dt);
template <class Base>
Vec3 JumpDodgeVf60(AirMotionDriver& d, JumpDodgeTail& t, float dt, Base base, JumpDodgeMotionCalls& c) {
  float lift = 0.0f;
  const bool lifted = c.Lift(&lift);
  JumpDodgeLiftUndo(d, t);
  Vec3 r = base();
  if (lifted) r = JumpDodgeLiftAdd(d, t, r, lift, dt);
  return c.Cushion(r, dt);
}

// vf57 0x12e2ee0: +0x144 turned by the rotation from the mover's velocity (without its +0x2e0 part) to v, both
// flattened, when both are longer than 1e-4.
Vec3 JumpDodgeFacing(AirMotionDriver& d, const AirMotionMover& m, const Vec3& v);

// vf59 0x12e2c70 (the base returns v): +0x150 scaled to |v|.
Vec3 JumpDodgeVf59(const AirMotionDriver& d, const Vec3& v);

// vf61 0x12e31c0: base moved toward tv at the entry's VelocityAccelAccel rate for the time in state (scaled by the
// stick with AllowSpeedModificationUsingStick), at most cp long.
Vec3 JumpDodgeVf61(const JumpDodgeTail& t, const Vec3& base, const Vec3& tv, float dt, float mag, float cp,
                   float timeInState);

// HeroStateJumpDodgeLand transition data: 0x12e15a0 on 0x1361be0 on TransitionData_InitBase 0x3674cd0 (0x6c bytes).
struct JumpDodgeLandRequest {
  uint32_t typeId;       // +0x00 u32 global 0xb24662c
  uint8_t size;          // +0x04 0x6c
  uint8_t base05[0x3b];  // +0x05 zero, except +0x33 0xff and +0x36 1.0f; +0x1d..+0x20 and +0x3e..+0x3f not written
  uint8_t handle40[8];   // +0x40 0 (0x34d2b30)
  Vec3 dir;              // +0x48 Norm(driver +0x15c)
  float align[4];        // +0x54 driver +0x3a4 (a Quat, unaligned here; over the constructor's +0x60 = 1.0)
  uint32_t clip;         // +0x64 the clip's HeroParkourTransitionEvent +0x154 (0 without)
  uint8_t type;          // +0x68 driver +0x354 (low byte)
  uint8_t f69[3];        // +0x69..+0x6a zero, +0x6b not written
};
static_assert(sizeof(JumpDodgeLandRequest) == 0x6c);

struct JumpDodgeVf28Calls {
  virtual bool TmVf6d0() = 0;  // [drv+0x110] vf+0x6d0(1)
  // Event +0x154 of the current clip's HeroParkourTransitionEvent (0x3256dd0(actor, the clip at [cache+0x50]+0x70,
  // 0x91a6e23c), parsed by 0x30a38f0 when the config's first word has bit 0); 0 without.
  virtual uint32_t ParkourIdleClip() = 0;
  virtual bool RequestLand(const JumpDodgeLandRequest& r) = 0;  // [drv+0x48] vf+0x50(0xb2465b0, &r)
};
// vf28 0x12e34a0: TM vf+0x6d0(1), else the HeroStateJumpDodgeLand request.
bool JumpDodgeVf28(const AirMotionDriver& d, const JumpDodgeTail& t, uint32_t typeId, JumpDodgeVf28Calls& c);

// vf41 0x12e23b0 of a HeroStateJumpDodgeLocal: `d` is the start of a 0x3e0-byte driver, its JumpDodgeTail at
// +0x3a0. Overrides: vf22 0x12e2960, vf46 0x12e31a0, vf52 0x12e2a40, vf56 0x12e2c20 (the base), vf57 0x12e2ee0,
// vf59 0x12e2c70, vf60 0x12e2da0, vf61 0x12e31c0.
void AirMotionJumpDodge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                        JumpDodgeMotionCalls& calls);

}  // namespace msm2::state
