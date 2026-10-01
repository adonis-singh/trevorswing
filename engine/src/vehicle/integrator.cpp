// GTA's vehicle wheel/body integrator job 0xf27cf0 and its call tree, translated instruction by instruction
// (f27cf0.inc, regenerate with engine/tools/vehicle/lift_integrator.sh). The statements in the translation call
// the functions below for virtual calls and CRT imports.
#include <immintrin.h>

#include <climits>
#include <cstdint>
#include <cstring>

#include "msm2/math.h"
#include "tse/vehicle.h"

#include "../core/lifted/runtime.h"

namespace tse::veh {

alignas(16) uint8_t gd28cae00[0x40], gd2e97260[0x20], gd2e97500[0x20], gd4356800[0x20], gd43dfb20[0x20],
    gd44556b0[0x10], gd4469700[0x40], gd4714900[0x200], gd471d920[8], gd481dc00[0x400];

int32_t subHandlingType(uint64_t obj) {
    uint64_t vt = rd<uint64_t>(obj) - kGtaBase;
    switch (vt) {
        case 0x2643ff0: return -1;
        case 0x263dfc0: return 0;
        case 0x263dfe0: return rd<int32_t>(obj + 0xc8);
        case 0x263e020: return 3;
        case 0x263e000: return 4;
        case 0x263e060: return 5;
        case 0x263e080: return 7;
        case 0x263e0a0: return 8;
        case 0x263e040: return 9;
        case 0x263e0c0: return 10;
    }
    __builtin_trap();
}

namespace {

// Windows TEB as the integrator's worker thread sees it: every TLS slot points at a block whose
// thread-static epoch (+0x634) is above any guard, so thread-safe statics read as initialised.
struct Teb {
    alignas(16) uint8_t teb[0x100];
    uint64_t slots[64];
    alignas(16) uint8_t block[0x1000];
    Teb() {
        std::memset(teb, 0, sizeof teb);
        std::memset(block, 0, sizeof block);
        int32_t epoch = INT_MAX;
        std::memcpy(block + 0x634, &epoch, 4);
        for (auto& s : slots) s = reinterpret_cast<uint64_t>(block);
        uint64_t p = reinterpret_cast<uint64_t>(slots);
        std::memcpy(teb + 0x58, &p, 8);
    }
};
Teb g_teb;
uint8_t* const gTeb = g_teb.teb;

float crtSqrtf(float x) { return msm2::crt_sqrtf(x); }
float crtCosf(float x) { return msm2::crt_cosf(x); }
float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtAcosf(float x) { return msm2::crt_acosf(x); }
float crtAtan2f(float y, float x) { return msm2::crt_atan2f(y, x); }
float crtPowf(float x, float y) { return msm2::crt_powf(x, y); }

// MSVC rand on the calling thread's seed (msvcrt misc.c). Only burst tyres call it.
uint32_t g_randSeed = 1;
int crtRand() {
    g_randSeed = g_randSeed * 214013 + 2531011;
    return (g_randSeed >> 16) & 0x7fff;
}

// phArchetype vtable slot 0x70 on the vehicle's archetype ([[vehicle+0x30]+0x10]): 0xdac9a0 for vtable 0x26585c0.
float archetypeSlot70(uint64_t obj) {
    if (rd<uint64_t>(obj) - kGtaBase != 0x26585c0) __builtin_trap();
    return rd<float>(obj + 0x40);
}

#include "f27cf0.inc"

}  // namespace

uint64_t integrateJob(uint64_t job) { return ff27cf0::liftedIntegrateJob(reinterpret_cast<const void*>(job)); }

}  // namespace tse::veh
