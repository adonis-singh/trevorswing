// HeroStateMeleeBase 0x1248fc0(actor, target, t, &location): RateScaleToMatchIncomingSpeed (the HeroStateType's +0x2a,
// state +0x454 bit 4): the attack clip's rate so the hero's speed toward the target covers the way there by clip time
// t. Called by vf28 (t = the clip's AnimMeleeSpeedMatchOffEvent) and HeroStateMeleeAir's OnEnter.
#pragma once
#include "msm2/math.h"

namespace msm2::state {

struct RateScaleEnv {
  virtual bool RateWindow() = 0;              // the actor's AnimRateWindowController (0xad68900): its +0x158 = 0
  virtual Vec3 MoverVelocity() = 0;           // MoverStandard (0xc22b320) vf16(&v, 1)
  virtual Vec3 TargetPosition() = 0;          // 0x378800(target)
  virtual Vec3 LocationPos() = 0;             // 0x2afa310(location, &p): with a location it replaces the target's
  virtual Vec3 HeroPosition() = 0;            // 0x378800(actor)
  virtual bool Manager(uint32_t* fbb4) = 0;   // the actor's SyncedAnimManager (0xc24eb60): false without; *fbb4 its +0xbb4
  virtual float AnimTime() = 0;               // 0x28cc750(graph 0xba9e3a0, 0)
  virtual Vec3 AnimRootDelta(float t0, float t1) = 0;  // 0x28cbd60(graph, &out, t0, t1): its translation (+0x14)
  virtual Mat4 HeroMatrix() = 0;              // [actor] (the identity 0xa019980 without)
};
// True when it set the rate (a target and t > 0): *rate for 0x28ce590(graph, rate, 0).
bool RateScaleToMatchIncomingSpeed(bool target, float t, bool location, float* rate, RateScaleEnv& e);

}  // namespace msm2::state
