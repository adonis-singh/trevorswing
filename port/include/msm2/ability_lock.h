// HeroAbilityLock ([cache+0x60], IndexLockComponent, MSM2 v1.131.0.0): 128 lock bits, each held by timed
// entries or by per-set counters. The HTM input update copies Mask into TM +0x7c0..+0x7cf.
#pragma once
#include <cstdint>

namespace msm2::abilitylock {

// Component bytes +0x48..+0x3c8.
struct TimedEntry {
  uint32_t mask[4];
  float end;    // game clock when the entry stops
  uint8_t set;
  uint8_t pad[3];
};
static_assert(sizeof(TimedEntry) == 0x18);

struct Lock {
  TimedEntry timed[16];        // +0x48
  uint8_t count[4][0x80];      // +0x1c8: counted locks per set and index
};
static_assert(sizeof(Lock) == 0x380);

// vf10 0x33cf040: time 0 takes a counted lock; otherwise a timed lock until now + time (now: the game clock,
// double .data 0xc10e6e0).
void Add(Lock& l, uint32_t index, int32_t set, float time, double now);
// vf11 0x33cf200: releases a counted lock.
void Release(Lock& l, uint32_t index, int32_t set);
// 0x33cf900(lock, out, words).
void Mask(const Lock& l, uint32_t* out, uint32_t words, double now);

}  // namespace msm2::abilitylock
