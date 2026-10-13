// BotStateKnockUpCommunicator (class info 0xae3caf0, vtable 0x5365660): the component on a launched bot through which the hero's states tell
// BotStateKnockUp (msm2/bot_react.h) that he is coming. Its three setters, called from the hero's side only (docs/re/enemy-react.md "Round
// twenty-five"); the bot's state reads +0x4c and +0x58 (the phase 0x84a6b0, the motion 0x849a60) and writes +0x5c / +0x6c (the point 0x8496e0).
//   +0x48 u32 the hero's handle
//   +0x4c the state, a value of 0x3676910 (u8 the value, +1 the one before, +2 flags, +4 f32 the set's time): 2 the hero is on his way,
//         3 he is there, 4 he let go
//   +0x58 f32 the time he still needs (2), 0 (3), -1e30 (4)
#pragma once
#include <cstdint>

namespace msm2::bot {

struct KnockUpCommEnv {
  virtual ~KnockUpCommEnv() = default;
  // 0x3676910's clock for the value's flags (+2): .data 0xc10e6e0, with bit 2 0xc10e6f8 (bits 1 and 3: other clocks, not ported).
  virtual float Clock(uint8_t flags) = 0;
};

// 0x848f50(comm, edx hero, xmm2 time): only while the state is at most 2: state 2, +0x58 the time, +0x48 the hero. HeroStateJumpToAirTarget's
// message 0x1241650 calls it every frame with the time left of his arc.
void KnockUpCommArrival(uint8_t* comm, uint32_t hero, float time, KnockUpCommEnv& env);
// 0x848f20(comm): state 3, +0x58 0. HeroStateMeleeAir's processor OnEnter 0x1242f30 (and 0x1225670).
void KnockUpCommReached(uint8_t* comm, KnockUpCommEnv& env);
// 0x848ef0(comm): state 4, +0x58 -1e30. HeroStateJumpToAirTarget's processor OnExit 0x1241580, HeroStateMeleeAir's 0x12439e0 and its driver's
// 0x1244da0 (and 0x1225050).
void KnockUpCommRelease(uint8_t* comm, KnockUpCommEnv& env);

}  // namespace msm2::bot
