// HeroStateJumpLocal vf27 0x12e9f30: whether a Jump-family state (Jump, SwingJump, Fall; not the dives 0xb/0xc or
// the air trick 0x38) may leave for Fall. AirCheckTransitions calls vf29 (the Fall transition) when it is true.
// The clip is the hero graph's layer-0 current instance ([cache+0x50]).
#pragma once
#include <cstdint>

#include "msm2/state_air.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_fall_proc.h"

namespace msm2::state {

struct JumpExitEnv {
  virtual float TimeInState() = 0;              // State_TimeInState 0x3673d70
  virtual const FallProc& Processor() = 0;      // 0x119f3f0(drv)
  virtual float ClipTime() = 0;                 // 0x28cc750([cache+0x50], 0)
  virtual float ClipDuration() = 0;             // 0x28cc330([cache+0x50], 0)
  virtual float ProcessorRate() = 0;            // processor vf +0xc0 (HeroStateJump vf24 0x12dcd80)
  virtual bool ClipEndsWithin(float t) = 0;     // 0x28cb900([cache+0x50], t, 0)
  virtual const HeroObj50& Hero50() = 0;        // [cache+0x50]
  virtual float MoverVy() = 0;                  // [cache+0xf8] +0x6dc
};

bool JumpVf27(JumpLocal& d, JumpExitEnv& env);

// HeroStateJumpLocal vf29 0x12ea620: TransitionFall with a request from the driver; the clip entity's id goes to
// request +0x10, and also to +0x00 (the fall clip) while +0x36b is set. Driver vf30 0x1221530, called before the
// transition, is empty for every Jump-family driver.
struct JumpFallEnv {
  virtual Vec3 Velocity() = 0;                                   // driver vf50 0x12ed3b0 (mover velocity)
  virtual uint32_t ClipEntityId() = 0;                           // layer-0 entity +0x00, 0 without one
  virtual bool Fall(const Vec3& vel, const FallRequest& r) = 0;  // HTM +0xb0 TransitionFall(&vel, 1, &r)
};
bool JumpVf29(const JumpLocal& d, JumpFallEnv& env);

// HeroStateJump vf24 0x12dcd80, the processor's clip rate: 0.5 with the landing anim (+0x474 bit 6), else 0.8.
float JumpProcessorRate(const FallProc& p);

// The layer-0 clip queries on the hero graph: entity time +0x400 * +0x3f4, duration +0x400, and 0x28cb900: false
// for an entity with +4 bit 2, else rate +0x404 (1 without an entity) * t >= duration - time.
struct ClipClock {
  bool present;
  uint32_t flags;    // +0x04
  float phase;       // +0x3f4
  float duration;    // +0x400
  float rate;        // +0x404
};
float ClipTime(const ClipClock& c);
float ClipDuration(const ClipClock& c);
bool ClipEndsWithin(const ClipClock& c, float t);

}  // namespace msm2::state
