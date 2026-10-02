// simd_test ops: compares, conversions, logic, moves.
#include "simd_test.h"

namespace simdtest {

void ops_cmp_cvt_logic([[maybe_unused]] const std::vector<In>& ins, [[maybe_unused]] const std::vector<In>& few) {
  using F [[maybe_unused]] = N::f32x4;
  using D [[maybe_unused]] = N::f64x2;
  using I [[maybe_unused]] = N::i32x4;

  OP(F, cmpeq_ps, F, F);
  OP(F, cmplt_ps, F, F);
  OP(F, cmple_ps, F, F);
  OP(F, cmpunord_ps, F, F);
  OP(F, cmpneq_ps, F, F);
  OP(F, cmpnlt_ps, F, F);
  OP(F, cmpnle_ps, F, F);
  OP(F, cmpord_ps, F, F);
  OP(F, cmpeq_ss, F, F);
  OP(F, cmplt_ss, F, F);
  OP(F, cmple_ss, F, F);
  OP(F, cmpunord_ss, F, F);
  OP(F, cmpneq_ss, F, F);
  OP(F, cmpnlt_ss, F, F);
  OP(F, cmpnle_ss, F, F);
  OP(F, cmpord_ss, F, F);
  OP(D, cmpeq_sd, D, D);
  OP(D, cmplt_sd, D, D);
  OP(D, cmple_sd, D, D);
  OP(D, cmpunord_sd, D, D);
  OP(D, cmpneq_sd, D, D);
  OP(D, cmpnlt_sd, D, D);
  OP(D, cmpnle_sd, D, D);
  OP(D, cmpord_sd, D, D);

  OP(F, cvtsi32_ss, F, int);
  OP(F, cvtsi64_ss, F, int64_t);
  OP(D, cvtss_sd, D, F);
  OP(F, cvtpd_ps, D);
  OP(D, cvtsi32_sd, D, int);
  OP(D, cvtsi64_sd, D, int64_t);
  OP(F, cvtsd_ss, F, D);
  OP(D, cvtps_pd, F);
  OP(D, cvtepi32_pd, I);
  OP(int, cvttss_si32, F);
  OP(int64_t, cvttss_si64, F);
  OP(int, cvtss_si32, F);
  OP(int64_t, cvtss_si64, F);
  OP(int, cvttsd_si32, D);
  OP(int64_t, cvttsd_si64, D);
  OP(I, cvttpd_epi32, D);
  OP(I, cvttps_epi32, F);
  OP(I, cvtps_epi32, F);
  OP(F, cvtepi32_ps, I);

  OP(F, and_ps, F, F);
  OP(F, or_ps, F, F);
  OP(F, xor_ps, F, F);
  OP(F, andnot_ps, F, F);
  OP(I, and_si128, I, I);
  OP(I, or_si128, I, I);
  OP(I, andnot_si128, I, I);
  OP(F, move_ss, F, F);
  OP(D, move_sd, D, D);
  OP(I, move_epi64, I);
  OP(F, movehl_ps, F, F);
  OP(F, movelh_ps, F, F);
  OP(F, moveldup_ps, F);
  OP(F, movehdup_ps, F);
  OP(D, movedup_pd, D);
  OP(F, unpacklo_ps, F, F);
  OP(F, unpackhi_ps, F, F);
  OP(D, unpackhi_pd, D, D);
  OP(D, unpacklo_pd, D, D);
}

}  // namespace simdtest
