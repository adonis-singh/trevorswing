// HeroTransitionManager vf224 0x112ede0 TransitionSwim(arg, forced, data): HeroStateSwim, or first the water skid
// (vf226 0x112f300 TransitionWaterSkid: HeroStateWaterSkidLocal) at speed, when the hero is in water deeper than
// 1.4 m. Its callers: the swing's, zip's, wall run's, wings', run's, idle's and the air states' CheckTransitions.
#pragma once
#include <cstdint>

#include "msm2/mover.h"
#include "msm2/state.h"
#include "msm2/state_air.h"

namespace msm2::state {

constexpr float kSwimMinSpeedForDragFirst = 14.0f;  // the hero's HeroTraversalConfig +0x364 (SwimConfig)

struct SwimEnv {
  virtual ~SwimEnv() = default;
  virtual bool NoSwimVolume() = 0;  // 0x1138880: the hero is in a NoSwimVolume
  virtual const mover::MoverStandard* Mover() = 0;  // [[tm +0x658] +0xf8], null without one
  virtual float MinSpeedForDragFirst() = 0;  // HeroTraversalConfig +0x364 (SwimConfig.MinSpeedForDragFirst, 14)
  virtual float Tracker3f4() = 0;  // [[tm +0x658] +0x250] +0x3f4
  virtual void ClearTracker3f4() = 0;
  virtual bool WaterSkid() = 0;  // vf226 +0x710 0x112f300: request HeroStateWaterSkidLocal (0xb24c740)
  // [tm +0x50] vf+0x50(HeroStateSwim 0xb24b330, request 0x13238d0 with +0x30 = arg and the data's fields).
  virtual bool RequestSwim(uint32_t arg, const uint8_t* data) = 0;
};

// `data` (null for most callers): +0x19 allows the water skid (null: allowed), +0x18, +0x1a, +0xc..+0x14 go into the
// request. `forced` with the mover's published recordB (+0x460) skips the depth test.
bool TransitionSwim(const TransitionManager& tm, uint32_t arg, bool forced, const uint8_t* data, SwimEnv& env);

// HeroStateJumpLocal vf35 0x12ea990 (the air states' falling check, AirCheckTransitions step 4): TransitionSwim with
// the to-water clip class (FastFall_ToWater 0xb183da55 in tracker jump state 2 or 4, else Fall_Land_ToWater 0x7855324c)
// and data {+0x18 1, +0x19 1}, forced when the water is deeper than 1.4 m and the clip's first 0xa2db0e32 event comes
// within a frame of the processor's +0x3a8.
struct JumpSwimEnv {
  virtual ~JumpSwimEnv() = default;
  virtual const mover::MoverStandard& Mover() = 0;  // [cache +0xf8]
  virtual int32_t TrackerJumpState() = 0;           // Tracker_JumpState([cache +0x250])
  virtual bool NoSwimVolume() = 0;                  // 0x1138880(tm)
  // 0x28ce180(graph, cls, 0) probe, 0x28b6720 its instance, EntityConfig_Range 0x3257000(actor, instance, key) (the
  // first event's time, -1 without one), 0x28cc150 release; false without an instance.
  virtual bool ClipRange(uint32_t cls, uint32_t key, float* range) = 0;
  virtual float Dt() = 0;  // 0x29ba820(driver)
  virtual bool Swim(uint32_t arg, bool forced, const uint8_t* data) = 0;  // TM +0x700
};
bool JumpSwimTransition(const JumpProcessor& p, JumpSwimEnv& env);

}  // namespace msm2::state
