// GTA5_Enhanced functions translated instruction by instruction by engine/tools/lift.py (the .inc files; regenerate
// with the command on their second line). Each runs on a register file and a private stack, so it computes exactly
// what the machine code computes; calls inside go to the engine's ports of the callees.
#include <immintrin.h>

#include <cmath>
#include <cstdint>
#include <cstring>

#include "tse/anim.h"

#include "runtime.h"

namespace tse {

namespace {

#include "1d36810.inc"

uint32_t g_frameIndex = 0;  // .data 0x4829760: which of the extractor's frames is current
#include "15c7340.inc"

}  // namespace

bool moverDelta(const uint8_t* anim, float time, float delta, float start, float end, float out[8]) {
    return f1d36810::liftedMoverDelta(nullptr, anim, time, delta, start, end, out) != 0;
}

void extractMover(uint8_t* extractor, float dt, float* out) { f15c7340::liftedMoverExtract(extractor, dt, out); }

}  // namespace tse
