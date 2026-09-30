// Wine builtin ucrtbase.dll math (GE-Proton 11-3, src-wine/dlls/msvcrt/math.c). Port in progress.
#include "msm2/math.h"

namespace msm2 {

float crt_expf(float) { __builtin_trap(); }
double crt_exp(double) { __builtin_trap(); }
double crt_pow(double, double) { __builtin_trap(); }
float crt_powf(float, float) { __builtin_trap(); }
float crt_cosf(float) { __builtin_trap(); }
float crt_sinf(float) { __builtin_trap(); }
float crt_tanf(float) { __builtin_trap(); }

}  // namespace msm2
