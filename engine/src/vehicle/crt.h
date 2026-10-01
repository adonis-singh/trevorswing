// CRT imports of the vehicle translations (Wine builtin ucrtbase, as the reference runs under GE-Proton).
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "tse/vehicle.h"

namespace tse::veh {

inline float crtSqrtf(float x) { return msm2::crt_sqrtf(x); }
inline float crtCosf(float x) { return msm2::crt_cosf(x); }
inline float crtSinf(float x) { return msm2::crt_sinf(x); }
inline float crtAcosf(float x) { return msm2::crt_acosf(x); }
inline float crtAsinf(float x) { return msm2::crt_asinf(x); }
inline float crtAtan2f(float y, float x) { return msm2::crt_atan2f(y, x); }
inline float crtPowf(float x, float y) { return msm2::crt_powf(x, y); }
inline float crtExpf(float x) { return msm2::crt_expf(x); }

// rand on gRandSeed (msvcrt misc.c); the vehicle step runs on one thread.
inline int crtRand() {
    gRandSeed = gRandSeed * 214013 + 2531011;
    return (gRandSeed >> 16) & 0x7fff;
}

}  // namespace tse::veh
