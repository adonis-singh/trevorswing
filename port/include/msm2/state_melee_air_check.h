// HeroStateMeleeAirLocal's transitions (driver vtable 0x5449158, docs/re/melee-air.md): CheckTransitions vf12
// 0x1244950 and the landing / end virtuals it calls, vf26 0x1245de0 (may land), vf28 0x1245e80 (the landing: Idle after
// +0x278, else HeroStateJumpLocal vf28 0x12ea100 JumpLanding) and vf29 0x1245d90 (the fall, HeroStateJumpLocal vf29
// 0x12ea620 JumpVf29); vf27 is HeroStateJumpLocal's 0x12e9f30 (JumpVf27). The driver is a JumpLocal (+0x000) with the
// MeleeAirTail (+0x3a0).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state_air.h"
#include "msm2/state_melee_air.h"
#include "msm2/state_melee_land.h"
#include "msm2/transition_window.h"

namespace msm2::state {

// The HeroStateMeleeAir processor (0x4e8 bytes) as its driver reads it: 0x36743a0([drv+0x48], 0) when ClassInfo_IsA
// HeroStateMeleeAir (0xb23ada0).
struct MeleeAirProc {
  uint8_t pad0[0x498];
  uint32_t target;  // +0x498 the target handle (0x29bd7b0)
  uint8_t pad49c[0x4e4 - 0x49c];
  uint8_t f4e4;     // +0x4e4 bit 6: the move stopped (vf56 drops the motion; CheckTransitions takes the ground window)
  uint8_t pad4e5[3];
};
static_assert(offsetof(MeleeAirProc, target) == 0x498 && offsetof(MeleeAirProc, f4e4) == 0x4e4 &&
              sizeof(MeleeAirProc) == 0x4e8);

// 0x1244950's callees; [cache] is drv +0x128, the TM drv +0x110, the actor drv +0x10.
struct MeleeAirCheckEnv {
  virtual float TimeInPhase() = 0;              // State_TimeInPhase 0x3673d20(drv, 0)
  virtual bool LayerEnded() = 0;                // 0x3673dc0(drv, 0)
  virtual bool Paused() = 0;                    // 0x342a180(actor): component 0xc219b00 +0x60 > 0
  virtual bool TargetActor(uint32_t target) = 0;  // 0x28a8970(&+0x3ac) non-null
  virtual const MeleeAirProc* Processor() = 0;  // as MeleeAirProc, null without
  virtual bool ModeB() = 0;                     // 0x108ac00 inside 0x14568e0: [0xb220430] == 3
  // HeroButtonCache_Pressed 0x1056720([cache+0x68], 0xd69724b0, 0.0, 0, 0): input::ButtonPressed(c, hash, 0, 0, 0, now).
  virtual bool JumpPressed() = 0;
  // 0x1056430([cache+0x68], 0xd69724b0, 0.0, -1.0, 0, 0): input::ButtonHeld(c, hash, 0, -1, 0, 0, now).
  virtual bool JumpHeld() = 0;
  virtual void Notify178A() = 0;                // 0x10b85f0([cache+0x178]) the melee manager, from window start[1]
  virtual void Notify178B() = 0;                // 0x10b8180([cache+0x178]), from the window's end
  virtual bool Impact(MeleeImpact* out) = 0;    // the actor's AnimImpactEventManager (0xae905c0); false without
  // TM vf+0x148 0x11083e0(target actor, &w, time, impact, &out) (TmMeleeTarget).
  virtual bool Tm148(bool target, const TransitionWindow& w, float time, bool impact, uint8_t* out) = 0;
  virtual float MoverF6dc() = 0;                // [cache+0xf8] +0x6dc
  virtual bool AnimTransition(const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) = 0;  // 0x11a0420
  virtual bool AirTransition(const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) = 0;   // 0x119fb80
  virtual bool GroundJump() = 0;                // TM vf+0x2a8(0, 4, 0, 0, 0.2)
  virtual bool Vf26() = 0;                      // drv +0xd0 0x1245de0 (MeleeAirVf26)
  virtual bool Vf28() = 0;                      // drv +0xe0 0x1245e80 (MeleeAirVf28)
  virtual bool Swim() = 0;                      // TM vf+0x700(0x7855324c, 0, 0)
  virtual bool Notify178C() = 0;                // 0x10b7f30([cache+0x178]): [+0x48]+0xb0 channel 4 (0x1100990)
  virtual bool Vf27() = 0;                      // drv +0xd8 HeroStateJumpLocal vf27 0x12e9f30 (JumpVf27)
  virtual bool Vf29() = 0;                      // drv +0xe8 0x1245d90 (MeleeAirVf29)
};

// vf12 0x1244950: the window's flags (0x14568e0) at the time in phase; from window start[0] the jump press (sticky in
// +0x480 bit 1); the melee manager past start[1] / the end; with the press and one target TM +0x148 (its out byte
// before start[1] drops kind bit 3); then the window: 0x11a0420 when on the ground (mover +0x6dc >= 0) and the
// processor's +0x4e4 bit 6, else 0x119fb80 (all kinds but bit 6, none while paused), q = 0x14563b0 with +0x04 the jump
// type. Then the ground jump (flags bit 0, +0x304 > 0.5), the landing vf26 / vf28 in the air past the fall flag
// (window bit 6 or +0x278) or keeping momentum while falling, and at the fall flag swim, then vf27 / vf29 unless the
// slow motion holds.
bool MeleeAirCheckTransitions(JumpLocal& d, MeleeAirTail& t, MeleeAirCheckEnv& env);

struct MeleeAirVf26Env {
  virtual const MeleeAirProc* Processor() = 0;
  virtual bool TargetResolve(uint32_t target) = 0;  // 0x29bd7b0(&proc +0x498) non-null
  virtual bool TargetSynced() = 0;                  // 0x36a1040(that, *0x29ba730(drv))
  virtual float MoverF6dc() = 0;                    // [cache+0xf8] +0x6dc
};
// vf26 0x1245de0: a target the actor is not synced to: false; else on the ground (mover +0x6dc >= 0).
bool MeleeAirVf26(MeleeAirVf26Env& env);

struct MeleeAirVf28Env {
  virtual float TimeInPhase() = 0;  // State_TimeInPhase 0x3673d20(drv, 0)
  virtual bool Idle() = 0;          // TM vf+0x68 TransitionIdle(0, 0, 0, 0, -1, null, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool JumpLanding() = 0;   // HeroStateJumpLocal vf28 0x12ea100 (JumpLanding, msm2/state_landing.h)
};
// vf28 0x1245e80: TransitionIdle once the time in phase reaches +0x278 (>= 0), else JumpLanding.
bool MeleeAirVf28(const JumpLocal& d, MeleeAirVf28Env& env);

struct MeleeAirVf29Env {
  virtual float ActorValue(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
  virtual bool JumpFall() = 0;                  // HeroStateJumpLocal vf29 0x12ea620 (JumpVf29, msm2/state_jump_exit.h)
};
// vf29 0x1245d90: +0x250 = 0, +0x36b = the clip's JumpToFallEvent range (0x3256ed0 of 0xa47f1d9e) >= 0 (the fall
// keeps the clip), then JumpVf29.
bool MeleeAirVf29(JumpLocal& d, MeleeAirVf29Env& env);

}  // namespace msm2::state
