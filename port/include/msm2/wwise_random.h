// MSM2's Wwise 2022.1 random draws: the random generator, the randomizer ranges, and the next child of a
// random/sequence container (CAkRanSeqCntr) with its per-container state, the random pick 0x4de46b0 and the step
// pick of 0x4de3300.
#pragma once
#include <cstdint>
#include <utility>
#include <vector>

#include "msm2/wwise_bank.h"

namespace msm2::wwise {

// AKRANDOM, seed at 0xc2e9d00 (time(0) at sound engine init 0x4d5eb82): seed = seed * 0x5851F42D4C957F2D + 1,
// value seed >> 33.
struct AkRandom {
  uint64_t seed;
  uint32_t Next();
};

// An integer randomizer range (0x4d87fe0): min + trunc(r / (2^31 - 1) * (max - min) + 0.5), no draw when max == min.
int32_t RandomI(AkRandom& rng, int32_t min, int32_t max);

// A float randomizer range (inlined, e.g. 0x4de54ba for a container's transition time): min + float(r / (2^31 - 1)
// * (max - min)), no draw when max == min.
float RandomF(AkRandom& rng, float min, float max);

// The play action's probability (0x4e458c8): plays unless r * 100 / (2^31 - 1) > percent; never at 0 %, no draw then.
bool Chance(AkRandom& rng, float percent);

// The container fields the picks read, as the bank loader 0x4de4dca and 0x4de52f0 set them: container +0x13a
// avoid-repeat count, +0x13c bits 4-5 random mode, +0x13d bits 0-2 mode, 3 weights in use (a child's weight is not
// the default 50000), 5 restart backward, 6 continuous, 7 global; the playlist +0x108 (vtable 0x8c22550).
struct RanSeqCntr {
  explicit RanSeqCntr(const Node& n);
  std::vector<std::pair<uint32_t, uint32_t>> playlist;  // child, weight
  uint16_t avoidRepeat;
  bool sequence, shuffle, usingWeight, restartBackward, continuous, global;
};

// CAkRandomInfo: constructor 0x4dac860, bitsets and avoid list 0x4dacff0, weights 0x4de29f0.
struct RandomInfo {
  explicit RandomInfo(const RanSeqCntr& c);
  uint32_t totalWeight, remainingWeight;    // +0x08, +0x0c
  uint16_t remainingItems, counter;         // +0x10, +0x12: children left to pick from, unplayed this cycle
  std::vector<uint16_t> avoid;              // +0x18: the last picks, oldest first
  std::vector<bool> played, blocked;        // +0x28, +0x30
};

// CAkSequenceInfo (0x4dac8a0).
struct SequenceInfo {
  bool forward = true;  // +0x08
  int16_t index = -1;   // +0x0a
};

// A continuous container's loop state (0x4de46b0's r9): loops left at +0, flags at +2 (1 looping, 2 forever).
struct LoopState {
  uint16_t count;
  uint8_t flags;
};

// 0x4de46b0: the playlist index of the next child. Without a loop state the pick always succeeds; with one,
// `ok` is false when a new cycle would start after the last loop.
uint16_t SelectRandomly(const RanSeqCntr& c, RandomInfo& r, AkRandom& rng, LoopState* loop, bool& ok);

// The step pick of 0x4de3300 (one child per post): index 0 for a single child, else the next in sequence or a
// random pick. `r` is used by random containers, `s` by sequence ones.
uint16_t SelectStep(const RanSeqCntr& c, RandomInfo* r, SequenceInfo* s, AkRandom& rng);

}  // namespace msm2::wwise
