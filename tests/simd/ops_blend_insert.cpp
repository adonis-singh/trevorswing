// simd_test ops: blends, insert/extract, movemask, test.
#include "simd_test.h"

namespace simdtest {

void ops_blend_insert([[maybe_unused]] const std::vector<In>& ins, [[maybe_unused]] const std::vector<In>& few) {
  using F [[maybe_unused]] = N::f32x4;
  using D [[maybe_unused]] = N::f64x2;
  using I [[maybe_unused]] = N::i32x4;

  OPI(0, 15, F, blend_ps, F, F);
  OPI(0, 255, I, blend_epi16, I, I);
  OP(F, blendv_ps, F, F, F);
  OP(D, blendv_pd, D, D, D);
  OP(I, blendv_epi8, I, I, I);
  OP(I, shuffle_epi8, I, I);
  OPI(0, 255, F, insert_ps, F, F);
  OPI(0, 3, int, extract_ps, F);
  OPI(0, 15, I, insert_epi8, I, int);
  OPI(0, 7, I, insert_epi16, I, int);
  OPI(0, 3, I, insert_epi32, I, int);
  OPI(0, 15, int, extract_epi8, I);
  OPI(0, 7, int, extract_epi16, I);
  OPI(0, 3, int, extract_epi32, I);
  OPI(0, 33, I, alignr_epi8, I, I);
  OP(int, movemask_ps, F);
  OP(int, movemask_pd, D);
  OP(int, movemask_epi8, I);
  OP(int, testz_si128, I, I);
  OP(int, testc_si128, I, I);
}

}  // namespace simdtest
