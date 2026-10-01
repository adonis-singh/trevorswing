// GTA traffic AI translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/traffic/lift_ai.sh). The translations run on GTA-layout objects (CVehicle, its intelligence and task
// tree, CPathFind) at their GTA addresses, read globals in the mapped image (G) and dispatch virtual calls on the GTA
// function in the slot (liftCode); their statements call the functions below for allocation and CRT imports.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "tse/simd.h"
#include "msm2/math.h"
#include "tse/traffic.h"

namespace tse::traffic {

#include "../core/lifted/runtime.h"

AllocFn gAlloc = nullptr;
uint32_t gRandSeed = 1;
alignas(16) uint8_t gTeb[0x60];

constexpr uint64_t kGtaBase = 0x140000000;

uint64_t liftCode(uint64_t p) { return p - kGtaBase; }
uint64_t G(uint64_t rva) { return kGtaBase + rva; }
uint64_t crtRand() {
    gRandSeed = gRandSeed * 214013u + 2531011u;
    return gRandSeed >> 16 & 0x7fff;
}
void liftUnreached(uint64_t rva) {
    std::fprintf(stderr, "traffic: reached 0x%llx, not executed in the trace the translation was made from\n",
                 (unsigned long long)rva);
    std::abort();
}
void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "traffic: call at %#llx reached unlifted %#llx\n", (unsigned long long)site,
                 (unsigned long long)target);
    std::abort();
}

float crtCosf(float x) { return msm2::crt_cosf(x); }
float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtAtan2f(float y, float x) { return msm2::crt_atan2f(y, x); }

namespace {

#include "lifted/dd2140.inc"
#include "lifted/f7a350.inc"

}  // namespace

void VehicleAIStep(uint64_t vehicle, uint64_t rdx, float dt) {
    fdd2140::liftedVehicleAI(reinterpret_cast<const void*>(vehicle), rdx, dt);
}

void DeferredDrain() { ff7a350::liftedDeferredDrain(); }

}  // namespace tse::traffic
