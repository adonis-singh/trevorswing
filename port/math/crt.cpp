// Wine builtin ucrtbase.dll math (GE-Proton 11-3): musl libm from Wine libs/musl, vendored in wine/.
#include <cmath>
#include <cstdint>
#include <cstring>

#include "msm2/math.h"

extern "C" {
float msm2_wine_expf(float);
double msm2_wine_exp(double);
double msm2_wine_pow(double, double);
float msm2_wine_powf(float, float);
float msm2_wine_cosf(float);
float msm2_wine_sinf(float);
float msm2_wine_tanf(float);
float msm2_wine_tanhf(float);
float msm2_wine_sinhf(float);
float msm2_wine_coshf(float);
float msm2_wine_logf(float);
float msm2_wine_atanf(float);
float msm2_wine_atan2f(float, float);
float msm2_wine_acosf(float);
float msm2_wine_asinf(float);
}

namespace msm2 {

float crt_expf(float x) { return msm2_wine_expf(x); }
double crt_exp(double x) { return msm2_wine_exp(x); }
double crt_pow(double x, double y) { return msm2_wine_pow(x, y); }
float crt_powf(float x, float y) { return msm2_wine_powf(x, y); }
float crt_cosf(float x) { return msm2_wine_cosf(x); }
float crt_sinf(float x) { return msm2_wine_sinf(x); }
float crt_tanf(float x) { return msm2_wine_tanf(x); }
float crt_tanhf(float x) { return msm2_wine_tanhf(x); }
float crt_sinhf(float x) { return msm2_wine_sinhf(x); }
float crt_coshf(float x) { return msm2_wine_coshf(x); }
float crt_logf(float x) { return msm2_wine_logf(x); }
float crt_atanf(float x) { return msm2_wine_atanf(x); }
// musl's NaN case `return x+y`: Wine's build adds y into x, so x's NaN wins when both are NaN (the compiler is
// free to commute the C addition).
float crt_atan2f(float y, float x) {
    if (std::isnan(x) || std::isnan(y)) return simd::add_ss(x, y);
    return msm2_wine_atan2f(y, x);
}
float crt_acosf(float x) { return msm2_wine_acosf(x); }
float crt_asinf(float x) { return msm2_wine_asinf(x); }

// MSVCRT_sqrtf (msvcrt/math.c): _fdclass classifies by bits (a denormal is not zero under DAZ); zero, NaN and
// infinity return x; negative inputs return math_error's ret_nan(TRUE), the 0/0 the CPU produces at run time.
float crt_sqrtf(float x) {
    uint32_t b;
    std::memcpy(&b, &x, 4);
    uint32_t mag = b & 0x7fffffff;
    if (mag == 0 || mag > 0x7f800000) return x;
    if (b >> 31) {
        volatile double one = 1.0;
        return static_cast<float>((one - one) / (one - one));
    }
    if (mag == 0x7f800000) return x;
    return simd::sqrt_ss(x);
}

}  // namespace msm2
