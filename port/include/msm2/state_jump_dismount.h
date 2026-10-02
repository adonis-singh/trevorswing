// HeroStateJumpDismount (ClassInfo 0xb2462b0, processor vtable 0x5455ca8, 0x498 bytes) and HeroStateJumpDismountLocal
// (0xb2463b0, driver vtable 0x5455e50, 0x3a8 bytes): the jump off a ledge drop requested by TransitionJumpDownFromLedge
// (state_jump_down.h, FallData of 0xa4 bytes: +0x9c drop height, +0xa0 travel), on top of HeroStateJump and
// HeroStateJumpLocal. The other overrides are constants: processor vf22 1.0, vf24 0.1; driver vf38 12; driver vf12 is
// the base CheckTransitions 0x12e8950.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state_fall_enter.h"
#include "msm2/state_fall_proc.h"

namespace msm2::state {

// Activation vf10 0x12dff20: HeroStateJump's 0x12dc8b0, then +0x475 bit 0.
inline void JumpDismountActivate(FallProc& p, FallProcEnv& env) {
  FallActivate(p, env);
  p.flags475 |= 1;
}

// The hero graph's state entity (0x28b6720(0xba9da60, 0x28d2480([cache+0x50]+0x70))), the fields the dismount
// OnEnters read.
struct GraphStateEntity {
  uint8_t pad0[0x3f4];
  float f3f4;  // +0x3f4
  uint8_t pad3f8[0x400 - 0x3f8];
  float f400;  // +0x400
  float f404;  // +0x404
};
static_assert(offsetof(GraphStateEntity, f400) == 0x400 && offsetof(GraphStateEntity, f404) == 0x404);

// The clip rate both dismount OnEnters set: min(max(+0x400 x +0x3f4 + t x +0x404 - +0x400, 0) / t, 1) for the frame
// value t (.data f64 0xc10e6e8), 1 when t < 0.01.
float GraphStateRate(const GraphStateEntity& e, double frameValue);

struct JumpDismountProcCalls {
  virtual const GraphStateEntity* Entity() = 0;    // 0x28b6720(0xba9da60, 0x28d2480([cache+0x50]+0x70)), null without
  virtual double FrameDt() = 0;                 // frame dt, .data f64 0xc10e6e8
  virtual void SetVar(uint32_t hash, float v) = 0;  // 0x28cebc0([cache+0x50], hash, v)
  virtual void JumpOnEnter() = 0;                  // HeroStateJump OnEnter 0x12db620(this, request)
  virtual void SetRate(float r) = 0;               // 0x28ce590([cache+0x50], r, 0)
  virtual void Cache1f0Enter() = 0;                // 0xfbad30([cache+0x1f0]), not null-checked
  virtual void JumpOnExit() = 0;                   // HeroStateJump OnExit 0x12dc930
  virtual bool HasCache1f0() = 0;                  // [cache+0x1f0] != null
  virtual void Cache1f0Exit() = 0;                 // 0xfbad50([cache+0x1f0])
};
// OnEnter vf11 0x12dff40: graph variables 0x76830dab = travel and 0xf6e5e8c1 = -height, HeroStateJump OnEnter, then
// the rate the entity's clip reaches its end at (when there is an entity).
void JumpDismountProcOnEnter(const FallData& request, JumpDismountProcCalls& c);
// OnExit vf13 0x12e0070.
void JumpDismountProcOnExit(JumpDismountProcCalls& c);

// The driver after its HeroStateJumpLocal record (+0x3a0).
struct JumpDismountTail {
  float f3a0;      // +0x3a0 0.25 from OnEnter; no override reads it
  uint8_t locked;  // +0x3a4 OnEnter took ability locks 0x1f and 0x1c (OnExit releases them)
  uint8_t pad3a5[3];
};
static_assert(sizeof(JumpDismountTail) == 0x3a8 - 0x3a0);

struct JumpDismountDriverCalls {
  virtual void JumpOnEnter() = 0;                            // HeroStateJumpLocal OnEnter 0x12e82d0(this, request)
  // HeroAbilityLock [drv+0x128]+0x60 (ability_lock.h): vf10 Add, vf11 Release, not null-checked on enter.
  virtual void LockAdd(uint32_t index, int32_t set, float time) = 0;
  virtual void JumpOnExit() = 0;                             // HeroStateJumpLocal OnExit 0x12e8050(this, next)
  virtual bool HasLock() = 0;
  virtual void LockRelease(uint32_t index, int32_t set) = 0;
};
// OnEnter vf11 0x12e02e0. tm9c: HeroTransitionManager +0x9c; g: the tuning float 0x99e7aac (0x113a470 stores
// max(g, g)).
void JumpDismountOnEnter(JumpDismountTail& t, float& tm9c, float g, JumpDismountDriverCalls& c);
// OnExit vf13 0x12e0360.
void JumpDismountOnExit(JumpDismountTail& t, JumpDismountDriverCalls& c);

struct JumpDismountVf64Calls {
  virtual bool Cache178Busy() = 0;  // 0x10b7f30([cache+0x178])
  virtual float TimeInState() = 0;  // 0x3673d70(drv)
  virtual float ProcessorVf28() = 0;  // the actor's HeroStateJump component (this state's processor) vf +0xe0
};
// vf64 0x12e03e0.
bool JumpDismountVf64(JumpDismountVf64Calls& c);

}  // namespace msm2::state
