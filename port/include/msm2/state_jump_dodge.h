// HeroStateJumpDodge (docs/re/abilities/dodge.md): the driver HeroStateJumpDodgeLocal (vtable 0x5456460, ClassInfo
// 0xb2467b0, 0x3e0 bytes). This header has the overrides outside the air motion; vf23 returns 0xd69724b0, vf63 is
// empty like the base, vf70 (+0x230, a new slot) returns true.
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
  Quat align;                  // +0x3a4 rotation from the clip's root motion to the stick direction (vf41; to vf28)
  uint8_t alignPending;        // +0x3b4 vf41 computes +0x3a4 once
  uint8_t pad3b5[3];
  const DodgeJumpEntry* data;  // +0x3b8 0x1086810([cache+0x168], request +0x91)
  uint8_t early;               // +0x3c0 request +0xa4 bit 0: vf25 holds the state for 0.35 s
  uint8_t f3c1;                // +0x3c1 request +0xa4 bit 1
  uint8_t f3c2;                // +0x3c2 request +0xa4 bit 2
  uint8_t pad3c3;
  uint32_t target;             // +0x3c4 request +0x9c: entity handle vf57 turns toward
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

}  // namespace msm2::state
