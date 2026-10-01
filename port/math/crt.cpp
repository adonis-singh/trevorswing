// Wine builtin ucrtbase.dll math (GE-Proton 11-3): musl libm from Wine libs/musl, vendored in wine/.
#include "msm2/math.h"

extern "C" {
float msm2_wine_expf(float);
double msm2_wine_exp(double);
double msm2_wine_pow(double, double);
float msm2_wine_powf(float, float);
float msm2_wine_cosf(float);
float msm2_wine_sinf(float);
float msm2_wine_tanf(float);
float msm2_wine_atanf(float);
}

namespace msm2 {

float crt_expf(float x) { return msm2_wine_expf(x); }
double crt_exp(double x) { return msm2_wine_exp(x); }
double crt_pow(double x, double y) { return msm2_wine_pow(x, y); }
float crt_powf(float x, float y) { return msm2_wine_powf(x, y); }
float crt_cosf(float x) { return msm2_wine_cosf(x); }
float crt_sinf(float x) { return msm2_wine_sinf(x); }
float crt_tanf(float x) { return msm2_wine_tanf(x); }
float crt_atanf(float x) { return msm2_wine_atanf(x); }

}  // namespace msm2
