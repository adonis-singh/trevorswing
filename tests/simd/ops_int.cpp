// simd_test ops: integer arithmetic, shifts, packs, extensions, comi.
#include "simd_test.h"

namespace simdtest {

void ops_int([[maybe_unused]] const std::vector<In>& ins, [[maybe_unused]] const std::vector<In>& few) {
  using F [[maybe_unused]] = N::f32x4;
  using D [[maybe_unused]] = N::f64x2;
  using I [[maybe_unused]] = N::i32x4;

  OP(I, add_epi8, I, I);
  OP(I, sub_epi8, I, I);
  OP(I, add_epi16, I, I);
  OP(I, add_epi32, I, I);
  OP(I, add_epi64, I, I);
  OP(I, sub_epi16, I, I);
  OP(I, sub_epi32, I, I);
  OP(I, sub_epi64, I, I);
  OP(I, mullo_epi32, I, I);
  OP(I, mul_epu32, I, I);
  OP(I, cmpeq_epi8, I, I);
  OP(I, cmpeq_epi16, I, I);
  OP(I, cmpeq_epi32, I, I);
  OP(I, cmpeq_epi64, I, I);
  OP(I, cmpgt_epi8, I, I);
  OP(I, cmpgt_epi16, I, I);
  OP(I, cmpgt_epi32, I, I);
  OP(I, min_epi16, I, I);
  OP(I, max_epi16, I, I);
  OP(I, min_epu16, I, I);
  OP(I, max_epu16, I, I);
  OP(I, max_epu8, I, I);
  OP(I, min_epi32, I, I);
  OP(I, max_epi32, I, I);
  OP(I, min_epu32, I, I);
  OP(I, max_epu32, I, I);
  OPI(0, 65, I, slli_epi16, I);
  OPI(0, 65, I, slli_epi32, I);
  OPI(0, 65, I, slli_epi64, I);
  OPI(0, 18, I, slli_si128, I);
  OPI(0, 18, I, srli_si128, I);
  OPI(0, 65, I, srli_epi16, I);
  OPI(0, 65, I, srli_epi32, I);
  OPI(0, 65, I, srli_epi64, I);
  OPI(0, 65, I, srai_epi16, I);
  OPI(0, 65, I, srai_epi32, I);
  OPI(0, 17, I, slli_si128, I);
  OPI(0, 17, I, srli_si128, I);
  OP(I, packs_epi16, I, I);
  OP(I, packs_epi32, I, I);
  OP(I, packus_epi16, I, I);
  OP(I, packus_epi32, I, I);
  OP(I, cvtepi8_epi32, I);
  OP(I, cvtepi16_epi32, I);
  OP(I, cvtepi32_epi64, I);
  OP(I, cvtepu8_epi32, I);
  OP(I, cvtepu16_epi32, I);
  OP(I, cvtepu8_epi64, I);
  OP(I, aesenc_si128, I, I);
  OP(I, aesenclast_si128, I, I);
  OP(I, aesdec_si128, I, I);
  OP(I, aesdeclast_si128, I, I);
  OP(I, aesimc_si128, I);
  OPI(0, 18, I, aeskeygenassist_si128, I);
  OPI(0, 18, I, clmulepi64_si128, I, I);
  OP(I, madd_epi16, I, I);
  OP(I, sad_epu8, I, I);
  OP(tse::simd::Flags, comi_ss, F, F);
  OP(tse::simd::Flags, comi_sd, D, D);
}

}  // namespace simdtest
