// GTA5_Enhanced functions translated instruction by instruction by engine/tools/lift.py (the .inc files; regenerate
// with the command on their second line). Each runs on a register file and a private stack, so it computes exactly
// what the machine code computes; calls inside go to the engine's ports of the callees.
#include <immintrin.h>

#include <cmath>
#include <cstdint>
#include <cstring>

#include "tse/anim.h"

namespace tse {

namespace {

template <class T>
T rd(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v);
    return v;
}

template <class T>
void wr(uint64_t a, T v) {
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof v);
}

__m128 ld128(uint64_t a) { return _mm_loadu_ps(reinterpret_cast<const float*>(a)); }
void st128(uint64_t a, __m128 v) { _mm_storeu_ps(reinterpret_cast<float*>(a), v); }
float lane0(__m128 v) { return _mm_cvtss_f32(v); }
bool parity8(uint8_t v) { return !__builtin_parity(v); }

#include "1d36810.inc"

uint32_t g_frameIndex = 0;  // .data 0x4829760: which of the extractor's frames is current
#include "15c7340.inc"

}  // namespace

bool moverDelta(const uint8_t* anim, float time, float delta, float start, float end, float out[8]) {
    return f1d36810::liftedMoverDelta(nullptr, anim, time, delta, start, end, out) != 0;
}

void extractMover(uint8_t* extractor, float dt, float* out) { f15c7340::liftedMoverExtract(extractor, dt, out); }

}  // namespace tse
