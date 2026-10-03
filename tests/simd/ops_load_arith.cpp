// simd_test ops: casts, loads, stores, sets, float arithmetic, rounding.
#include "simd_test.h"

namespace simdtest {

void ops_load_arith([[maybe_unused]] const std::vector<In>& ins, [[maybe_unused]] const std::vector<In>& few) {
  using F [[maybe_unused]] = N::f32x4;
  using D [[maybe_unused]] = N::f64x2;
  using I [[maybe_unused]] = N::i32x4;

  OP(F, castsi128_ps, I);
  OP(I, castps_si128, F);
  OP(D, castps_pd, F);
  OP(F, castpd_ps, D);
  OP(float, cvtss_f32, F);
  OP(double, cvtsd_f64, D);
  // loads read the first input's bytes, stores write over the second's
#define LOAD(name, T)                                                                                       \
  compare(#name, ins, 16, 1, [](const In& in) { return out(N::name(reinterpret_cast<const T*>(in.r[0].data()))); }, \
          [](const In& in) { return out(P::name(reinterpret_cast<const T*>(in.r[0].data()))); })
  LOAD(load_ss, float);
  LOAD(load_sd, double);
  LOAD(loaddup_pd, double);
  LOAD(load_ps, float);
  LOAD(loadu_ps, float);
  LOAD(loadl_epi64, void);
#undef LOAD
#define LOADV(name)                                                                                             \
  compare(#name, ins, 16, 2, [](const In& in) { return out(N::name(arg<F>(in.r[1]), in.r[0].data())); },     \
          [](const In& in) { return out(P::name(arg<P::f32x4>(in.r[1]), in.r[0].data())); })
  LOADV(loadl_pi);
  LOADV(loadh_pi);
#undef LOADV
#define STORE(name, T, V, PV)                                                         \
  compare(#name, ins, 16, 2,                                                          \
          [](const In& in) {                                                          \
            Reg m = in.r[1];                                                          \
            N::name(reinterpret_cast<T*>(m.data()), arg<V>(in.r[0]));                 \
            return m;                                                                 \
          },                                                                          \
          [](const In& in) {                                                          \
            Reg m = in.r[1];                                                          \
            P::name(reinterpret_cast<T*>(m.data()), arg<P::PV>(in.r[0]));             \
            return m;                                                                 \
          })
  STORE(store_ss, float, F, f32x4);
  STORE(store_sd, double, D, f64x2);
  STORE(store_ps, float, F, f32x4);
  STORE(storeu_ps, float, F, f32x4);
  STORE(storel_pi, void, F, f32x4);
  STORE(storeh_pi, void, F, f32x4);
#undef STORE
  OP(F, set_ss, float);
  OP(F, set1_ps, float);
  OP(F, set_ps, float, float, float, float);
  OP(F, setr_ps, float, float, float, float);
  OP(F, setzero_ps);
  OP(D, set_sd, double);
  OP(D, setzero_pd);
  OP(I, setzero_si128);
  OP(I, set1_epi32, int);
  OP(I, set_epi32, int, int, int, int);
  OP(I, cvtsi32_si128, int);
  OP(I, cvtsi64_si128, int64_t);
  OP(int, cvtsi128_si32, I);
  OP(int64_t, cvtsi128_si64, I);

  OP(F, add_ps, F, F);
  OP(F, sub_ps, F, F);
  OP(F, addsub_ps, F, F);
  OP(F, mul_ps, F, F);
  OP(F, div_ps, F, F);
  OP(F, fmadd_ps, F, F, F);
  OP(F, min_ps, F, F);
  OP(F, max_ps, F, F);
  OP(F, add_ss, F, F);
  OP(F, sub_ss, F, F);
  OP(F, mul_ss, F, F);
  OP(F, div_ss, F, F);
  OP(F, min_ss, F, F);
  OP(F, max_ss, F, F);
  OP(F, hadd_ps, F, F);
  OP(F, sqrt_ps, F);
  OP(F, rcp_ps, F);
  OP(F, rsqrt_ps, F);
  OP(F, sqrt_ss, F);
  OP(F, rcp_ss, F);
  OP(F, rsqrt_ss, F);
  OP(D, sqrt_sd, D, D);
  OP(D, sub_pd, D, D);
  OP(D, add_pd, D, D);
  OP(D, mul_pd, D, D);
  OP(D, add_sd, D, D);
  OP(D, sub_sd, D, D);
  OP(D, mul_sd, D, D);
  OP(D, div_sd, D, D);
  OP(D, min_sd, D, D);
  OP(D, max_sd, D, D);
  OPI(0, 15, F, round_ps, F);
  OPI(0, 15, F, round_ss, F, F);
  OPI(0, 15, D, round_sd, D, D);
}

}  // namespace simdtest
