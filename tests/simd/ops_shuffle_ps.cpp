// simd_test ops: unpacks, shuffle_pd, shuffle_ps.
#include "simd_test.h"

namespace simdtest {

void ops_shuffle_ps([[maybe_unused]] const std::vector<In>& ins, [[maybe_unused]] const std::vector<In>& few) {
  using F [[maybe_unused]] = N::f32x4;
  using D [[maybe_unused]] = N::f64x2;
  using I [[maybe_unused]] = N::i32x4;

  OPI(0, 3, D, shuffle_pd, D, D);
  OP(I, unpacklo_epi32, I, I);
  OP(I, unpackhi_epi32, I, I);
  OP(I, unpacklo_epi64, I, I);
  OP(I, unpacklo_epi8, I, I);
  OP(I, unpackhi_epi8, I, I);
  OP(I, unpacklo_epi16, I, I);
  OP(I, unpackhi_epi16, I, I);
  OP(I, unpackhi_epi64, I, I);
  OPI(0, 255, F, shuffle_ps, F, F);
}

}  // namespace simdtest
