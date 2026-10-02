// simd_test ops: shuffle_epi32, shufflelo/hi_epi16.
#include "simd_test.h"

namespace simdtest {

void ops_shuffle_epi([[maybe_unused]] const std::vector<In>& ins, [[maybe_unused]] const std::vector<In>& few) {
  using F [[maybe_unused]] = N::f32x4;
  using D [[maybe_unused]] = N::f64x2;
  using I [[maybe_unused]] = N::i32x4;

  OPI(0, 255, I, shuffle_epi32, I);
  OPI(0, 255, I, shufflelo_epi16, I);
  OPI(0, 255, I, shufflehi_epi16, I);
}

}  // namespace simdtest
