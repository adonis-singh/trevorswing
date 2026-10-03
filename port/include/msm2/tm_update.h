// HeroTransitionManager batch update 0x113cf10(tm, dt), called from 0x1134bf0 for active actors (Component vf6
// 0x29b9e40) with dt = batch dt * component +0x18. Not ported: the help prompt and sound mix part of 0x113cc30
// (TM +0x98, +0xa54) and the audio events 0x2a3eea0 on the hunter-hit and mover-mode edges.
#pragma once
#include <cstdint>

#include "msm2/state.h"

namespace msm2::state {

inline constexpr uint32_t kClassHeroStateJump = 0xb245e90;
inline constexpr uint32_t kClassHeroStateAirDive = 0xb2427f0;
inline constexpr uint32_t kClass2550a0 = 0xb2550a0;

class TmUpdateEnv {
 public:
  virtual ~TmUpdateEnv() = default;
  // ClassInfo (image offset) of the current state: 0x3674340([tm+0x50]) vf 0x48; 0 without a state.
  virtual uint32_t StateClass() = 0;
  virtual bool StateIsJump() = 0;  // ClassInfo_IsA 0x29ba530(StateClass(), HeroStateJump)
};

// frameValue: global 0xc10e708 (compared bit for bit with +0xb78 and +0xb7c). mover716: [[tm+0x658]+0xf8] +0x716.
void TmUpdate(TransitionManager& tm, float dt, float frameValue, uint8_t mover716, TmUpdateEnv& env);

// TM_ClearDiveState 0x1136110 (the value it reads with 0x3603cd0 is discarded).
void TmClearDiveState(TransitionManager& tm);

// The TM fields of the hero state change 0x11396f0(tm, next ClassInfo) (from +0x1139aa7, after its component calls):
// +0xae0 3 -> 2, else nonzero counts down when the next state IsA HeroStateJump 0xb245e90 and clears otherwise;
// +0x9c = 0.2 (.data 0x99e7aac); +0xa54 (word), +0xa56, +0xa7c cleared; +0xa88 counts down to 0.
void TmStateChange(TransitionManager& tm, bool nextIsJump);

}  // namespace msm2::state
