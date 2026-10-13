// AirCombatMotion (class info 0xb215ce0, 0xf0 bytes, vf0 0xfaa1b0): the component that moves a character up and down through an air combo.
// The hero's air combat helper ([cache+0x228]: 0x1052b40 / 0x1053a10) adds one to the HERO with the params it builds from its config entry and
// copies it to the TARGET (0xfaa600), so the two run the same height curves from the same frame. The system's batch 0xfaa310 calls the update
// 0xfaacb0(comp, dt * the actor's rate) once a frame; the update writes the frame's height step +0xd8, which HeroStateMeleeAirLocal vf56
// (through the helper's 0x1053150) and BotStateKnockUp's motion (the getter 0xfaa950) add to their travel. Read from the disassembly
// (docs/log/claude-combatfix.md "Round seven").
//   +0x10 the actor
//   +0x48 the params, 0x90 bytes (vf0 copies them):
//     +0x48 u32 the helper's handle, +0x4c u32 the owner's handle (the state that asked; the update removes the component once it is gone
//           unless +0xe4)
//     +0x50 curve A, +0x74 curve B, +0x98 curve C (0x24 bytes each, below)
//     +0xbc f32, +0xc0 f32, +0xc4 u8: the rate ramp by the mover's height (LinearStep(height, +0xbc, +0xc0)); off when +0xc4 is 0 or +0xc0 <= 0
//     +0xc8 f32 the largest fall speed (the step is at least -|+0xc8| * dt)
//     +0xcc u8 an end phase exists, +0xd0 f32 its hold, +0xd4 f32 its blend time
//   +0xd8 f32 the frame's height step, +0xdc f32 the rate the ramp gave, +0xe0 f32 the end phase's timer (-1 before it)
//   +0xe4 u8 (the owner is not checked), +0xe5 u8 ended
//   +0xe8 u32 the actor's 0xad6ec60 component, +0xec u32 its MoverStandard (0 without)
// A curve: +0 f32 acceleration, +4 f32 its change a second, +8 f32 the acceleration it stops at (1e30: none), +0xc f32 the time before the
// acceleration changes, +0x10 f32 speed, +0x14 f32 the speed it stops at (1e30: none), +0x18 f32 the height covered, +0x1c f32 the time run,
// +0x20 u8 in use, +0x21 u8 held (no step while set).
#pragma once
#include <cstdint>

namespace msm2 {

struct AirCombatMotionEnv {
  virtual ~AirCombatMotionEnv() = default;
  virtual bool OwnerAlive() = 0;    // 0x29bd7b0(comp +0x4c) finds the owner
  virtual bool ActorPaused() = 0;   // 0x342a180(the actor)
  virtual bool NoDown() = 0;        // the actor's 0xad6ec60 component (+0xe8) is found and 0x3eeea0(it): its +0x124 handle alive or its kind 0xe75b715a
  virtual bool HasMover() = 0;      // 0x29bd7b0(comp +0xec) finds the mover
  virtual float MoverHeight() = 0;  // the mover's +0x6e0 (height above the ground); the update reads it without a test for the mover
  virtual void Remove() = 0;        // 0x29ba570(comp, 0): the component leaves the actor
};

// vf0 0xfaa1b0(comp, params): the params to +0x48, step 0, rate 1, timer -1, +0xe4 / +0xe5 0, the two handles (0 without the component).
void AirCombatMotionInit(uint8_t* comp, const uint8_t* params, uint32_t character, uint32_t mover);
// 0xfaa440(comp, curve, dt) (the component is not read): one curve's step; returns the height it covers in dt (0 when not in use or held).
float AirCombatCurveStep(uint8_t* curve, float dt);
// 0xfaacb0(comp, dt): the frame.
void AirCombatMotionUpdate(uint8_t* comp, float dt, AirCombatMotionEnv& env);
// 0xfaa380(comp, x): the rate +0xdc for x by the mover's height; returns max(rate * x, x).
float AirCombatMotionRate(uint8_t* comp, float x, AirCombatMotionEnv& env);
// 0xfaa7b0(comp, &out, gravity, speed, dt): false without an end phase (or with no blend time once the hold is over); else the step
// (the component's own during the hold, then blended toward the ballistic (speed - |gravity| * 0.5 * dt) * dt).
bool AirCombatMotionEndStep(const uint8_t* comp, float* out, float gravity, float speed, float dt, AirCombatMotionEnv& env);
// 0xfaa920(comp): what is left of the end phase's hold (0 without one).
float AirCombatMotionHoldLeft(const uint8_t* comp);
// 0xfaac60(comp, owner): the end phase starts (with one only): the owner, timer 0, not ended.
void AirCombatMotionEndBegin(uint8_t* comp, uint32_t owner);
// 0xfaac80(comp): ended; removed at once without an end phase. 0xfaaca0(comp): curve B's hold off.
void AirCombatMotionEnd(uint8_t* comp, AirCombatMotionEnv& env);
void AirCombatMotionReleaseB(uint8_t* comp);
// 0xfaa950(comp, &out): the step.
float AirCombatMotionStep(const uint8_t* comp);

// The config nodes the curves are read from (vf1 gives the type's hash; +8 u8 enabled).
struct AirCombatCurveNode {
  uint32_t type;  // 0x7c95d2b7 a height in a time from rest, 0xafaab1f0 a height in a time to rest, 0xafb071d8 explicit
  uint8_t enabled;       // +8
  float f10, f14, f18;   // height, time | speed, acceleration, final acceleration
  uint32_t f1c;          // the explicit kind's delay (bits)
  float f20;             // the explicit kind's time from the acceleration to the final one
};
// 0xfaaa00(curve, node): +0x20 0; a missing, disabled or unknown node leaves the rest; else the curve by the node's type (+0x21 is not written).
void AirCombatCurveFromNode(uint8_t* curve, const AirCombatCurveNode* node);
struct AirCombatRampNode {
  uint32_t type;  // 0xd47b6d68 none, 0x52e7b3dd by height
  uint32_t f8, fc;
};
// 0xfaa960(ramp, node): the 0xc bytes of +0xbc.
void AirCombatRampFromNode(uint8_t* ramp, const AirCombatRampNode* node);
// 0xfaa600's params for the target: the hero's component's +0x48 .. +0xd8, with flag bit 0 without the rate ramp (+0xbc 0, +0xc0 -1, +0xc4 0).
void AirCombatMotionParamsForTarget(uint8_t* params, const uint8_t* heroComp, uint32_t flags);

}  // namespace msm2
