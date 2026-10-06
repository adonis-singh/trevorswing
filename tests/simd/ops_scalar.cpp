// simd_test ops: the strict scalar overloads.
#include "simd_test.h"

namespace simdtest {

void ops_scalar([[maybe_unused]] const std::vector<In>& ins, [[maybe_unused]] const std::vector<In>& few) {
  using F [[maybe_unused]] = N::f32x4;
  using D [[maybe_unused]] = N::f64x2;
  using I [[maybe_unused]] = N::i32x4;

  // the strict scalar overloads
  run<float, float, float>("add_ss(float)", ins, [](float a, float b) { return N::add_ss(a, b); },
                           [](float a, float b) { return P::add_ss(a, b); });
  run<float, float, float>("sub_ss(float)", ins, [](float a, float b) { return N::sub_ss(a, b); },
                           [](float a, float b) { return P::sub_ss(a, b); });
  run<float, float, float>("mul_ss(float)", ins, [](float a, float b) { return N::mul_ss(a, b); },
                           [](float a, float b) { return P::mul_ss(a, b); });
  run<float, float, float>("div_ss(float)", ins, [](float a, float b) { return N::div_ss(a, b); },
                           [](float a, float b) { return P::div_ss(a, b); });
  run<float, float>("sqrt_ss(float)", ins, [](float a) { return N::sqrt_ss(a); }, [](float a) { return P::sqrt_ss(a); });
  run<float, float, float>("min_ss(float)", ins, [](float a, float b) { return N::min_ss(a, b); },
                           [](float a, float b) { return P::min_ss(a, b); });
  run<float, float, float>("max_ss(float)", ins, [](float a, float b) { return N::max_ss(a, b); },
                           [](float a, float b) { return P::max_ss(a, b); });
  run<double, double, double>("min_sd(double)", ins, [](double a, double b) { return N::min_sd(a, b); },
                              [](double a, double b) { return P::min_sd(a, b); });
  run<double, double, double>("max_sd(double)", ins, [](double a, double b) { return N::max_sd(a, b); },
                              [](double a, double b) { return P::max_sd(a, b); });
  run<double, double, double>("add_sd(double)", ins, [](double a, double b) { return N::add_sd(a, b); },
                              [](double a, double b) { return P::add_sd(a, b); });
  run<double, double, double>("sub_sd(double)", ins, [](double a, double b) { return N::sub_sd(a, b); },
                              [](double a, double b) { return P::sub_sd(a, b); });
  run<double, double, double>("mul_sd(double)", ins, [](double a, double b) { return N::mul_sd(a, b); },
                              [](double a, double b) { return P::mul_sd(a, b); });
  run<double, double, double>("div_sd(double)", ins, [](double a, double b) { return N::div_sd(a, b); },
                              [](double a, double b) { return P::div_sd(a, b); });
  run<double, double>("sqrt_sd(double)", ins, [](double a) { return N::sqrt_sd(a); },
                      [](double a) { return P::sqrt_sd(a); });
  run<double, float>("cvtss_sd(float)", ins, [](float a) { return N::cvtss_sd(a); },
                     [](float a) { return P::cvtss_sd(a); });
  run<float, double>("cvtsd_ss(double)", ins, [](double a) { return N::cvtsd_ss(a); },
                     [](double a) { return P::cvtsd_ss(a); });
}

}  // namespace simdtest
