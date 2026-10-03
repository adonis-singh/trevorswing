#include "msm2/math.h"
#include "crt.h"

float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtCosf(float x) { return msm2::crt_cosf(x); }
float crtTanf(float x) { return msm2::crt_tanf(x); }
float crtTanhf(float x) { return msm2::crt_tanhf(x); }
float crtSinhf(float x) { return msm2::crt_sinhf(x); }
float crtCoshf(float x) { return msm2::crt_coshf(x); }
float crtLogf(float x) { return msm2::crt_logf(x); }
float crtAtanf(float x) { return msm2::crt_atanf(x); }
float crtAcosf(float x) { return msm2::crt_acosf(x); }
float crtAsinf(float x) { return msm2::crt_asinf(x); }
float crtExpf(float x) { return msm2::crt_expf(x); }
float crtAtan2f(float y, float x) { return msm2::crt_atan2f(y, x); }
float crtPowf(float x, float y) { return msm2::crt_powf(x, y); }
float crtSqrtf(float x) { return msm2::crt_sqrtf(x); }

thread_local uint32_t crtRandSeed = 1;

uint64_t crtRand() {
    crtRandSeed = crtRandSeed * 214013 + 2531011;
    return (crtRandSeed >> 16) & 0x7fff;
}
