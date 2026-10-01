#include "msm2/math.h"
#include "runtime.h"

extern "C" float msm2cam_wine_atan2f(float y, float x);
extern "C" float msm2cam_wine_acosf(float x);
extern "C" float msm2cam_wine_asinf(float x);

float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtCosf(float x) { return msm2::crt_cosf(x); }
float crtTanf(float x) { return msm2::crt_tanf(x); }
float crtAtanf(float x) { return msm2::crt_atanf(x); }
float crtAcosf(float x) { return msm2cam_wine_acosf(x); }
float crtAsinf(float x) { return msm2cam_wine_asinf(x); }
float crtExpf(float x) { return msm2::crt_expf(x); }
float crtAtan2f(float y, float x) { return msm2cam_wine_atan2f(y, x); }
float crtPowf(float x, float y) { return msm2::crt_powf(x, y); }
