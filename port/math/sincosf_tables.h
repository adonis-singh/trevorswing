// Tables of the static-CRT vector sinf large-argument path (0x5069580), generated from their definitions
// (tests/math/oracle.cpp compares them with the binary's 0xc95e300 and 0xc95ef00).
#pragma once
#include <cstdint>

namespace msm2::detail {

// Word k (0..2, most significant first) of floor(2^(e-54) / (2*pi)) mod 2^96, e the biased exponent.
uint32_t sincosf_red_word(uint32_t e, int k);

// Entry j of 256: angle a = 2*pi*j/256; {float(cos a - c), float(sin a), float(sin a - float(sin a)), c},
// c the integer nearest cos a.
struct SinCosEntry {
  float cos_rest, sin_hi, sin_lo, cos_int;
};
const SinCosEntry& sincosf_entry(uint32_t j);

}  // namespace msm2::detail
