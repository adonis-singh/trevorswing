// The air side of the hero's anim transition window: 0x119fb80(drv, &w, allow, q), the TM chain the melee driver's
// CheckTransitions 0x1249e80 ends in when the hero is in the air (0x11a0420, msm2/transition_window.h, is the
// ground one). Same window and kinds, its own exits: swim, 0x1c0, parry, the combat query, 0x1f8, 0x688 / 0x98,
// 0x170, web line fire / 0x4b0, 0x140, web yank / web zip, the jump +0xe0, perch / swing, and Fall (or Idle when the
// mover reports ground contact). Disassembly: docs/re/abilities/swing-kick.md "Landing".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/transition_window.h"

namespace msm2::state {

// 0x119fb80's callees; the TM is [drv+0x110], [cache] [drv+0x128].
struct AirTransitionEnv {
  virtual float TimeInPhase() = 0;   // 0x3673d20(drv, 0)
  virtual bool LayerEnded() = 0;     // 0x3673dc0(drv, 0)
  virtual bool ModeB() = 0;          // 0x108ac00 (inside 0x14568e0): [0xb220430] == 3
  // [cache+0x208] non-null and 0xfc9d20 on it (its +0x68, the current WAM move, set).
  virtual bool CombatActive() = 0;
  // 0xfc5590 on the query buffer, then 0xfc7740([cache+0x208], &buf, 0, 0, 0, 0, 0); *start = buf +4.
  virtual bool CombatQuery(float* start) = 0;
  virtual void AttackStart() = 0;    // 0x10b6c30([cache+0x178]) after a hit
  virtual int32_t CombatKind() = 0;  // 0xfbe2c0(&buf) +0xac
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] vf+0x80(&v, 1)
  virtual float MoverF6dc() = 0;     // [cache+0xf8] +0x6dc
  virtual uint32_t AnimTag(uint32_t key) = 0;  // 0x28f3ac0([cache+0x50] +0x158, key)
  // [[drv+0x10]]: false without the actor's transform; row 2 (+0x20) and the scale +0x78.
  virtual bool ActorForward(Vec3* row2, float* scale) = 0;
  // 0x28b6720(.data 0xba9da60, 0x28d2480([cache+0x50]+0x70)): the entry's first dword, null without one.
  virtual const uint32_t* AnimOverrideKey() = 0;
  virtual void TmStamp() = 0;        // 0x113df70(tm): tm +0xb60 = [0xc10e708]

  virtual bool Swim() = 0;                                  // +0x700(0x7855324c, 0, 0)
  virtual bool Tm1c0() = 0;                                 // +0x1c0()
  virtual bool Parry(bool a) = 0;                           // +0xf8(a)
  virtual bool Roll(float window, uint32_t flags) = 0;      // +0xc8(window, 0, flags)
  virtual bool Melee() = 0;                                 // +0x168(&buf): the combat query's buffer
  virtual bool Tm1f8() = 0;                                 // +0x1f8()
  virtual bool Tm688() = 0;                                 // +0x688(2, 0, 0)
  virtual bool Tm98() = 0;                                  // +0x98()
  virtual bool Tm170(float t) = 0;                          // +0x170(t)
  virtual bool WebLineFire() = 0;                           // +0x260(0, 1)
  virtual bool Tm4b0() = 0;                                 // +0x4b0()
  virtual bool Tm140() = 0;                                 // +0x140(0, 0, 0)
  virtual bool WebYank() = 0;                               // +0x270()
  virtual bool WebZip(uint32_t f04) = 0;                    // +0x3e0(0x20, f04, 0)
  // +0xe0(window, 0, 0, 0x800, &d, 0, -1.0f, -1): d = 0xf3b840's defaults with +0x0c = the request's +0x04.
  virtual bool Jump(float window, const SwingJumpData& d) = 0;
  virtual bool Perch() = 0;                                 // +0x6d0(0)
  // +0x3b8(&r) TransitionSwing 0x1119d70: r 0x1134ee0 (zero, minAge -1) with dir / hasDir the request's vel / bit 4.
  virtual bool Swing(const SwingRequest& r) = 0;
  // +0xb0 TransitionFall(&vel, force, req): req the 0x1134e30 default with +0x00 = *key, null without a key.
  virtual bool Fall(const Vec3& vel, bool force, const FallRequest* req) = 0;
  // +0x68 TransitionIdle(1, 0, 0, 0, -1, null, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool Idle() = 0;
};

// 0x119fb80(drv, &w, allow, q): the first exit of the kinds `allow` (TM flag bits as TransitionWindowFlags) and
// the window open. defaultWindow: [0x99e7aac] (0.2 in the image).
bool AirTransition(const TransitionWindow& w, uint32_t allow, const AnimTransitionRequest* q, float defaultWindow,
                   AirTransitionEnv& env);

}  // namespace msm2::state
