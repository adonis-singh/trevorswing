// MSM2 runs its simulation thread with MXCSR FTZ|DAZ (0x8040, docs/re/codegen.md); the port's float results
// depend on it. GameMxcsr sets it around port calls on the script thread and restores GTA's value after;
// HostMxcsr restores GTA's value for callbacks from port code into GTA (natives in World).
#pragma once
#include "tse/simd.h"

namespace msm2host {

// GTA's MXCSR on the script thread; captured by Host::init and by every GameMxcsr.
inline unsigned g_hostMxcsr = 0;

struct GameMxcsr {
    unsigned saved;
    GameMxcsr() : saved(simd::getcsr()) {
        g_hostMxcsr = saved;
        simd::setcsr(saved | 0x8040);
    }
    ~GameMxcsr() { simd::setcsr(saved); }
};

struct HostMxcsr {
    unsigned saved;
    HostMxcsr() : saved(simd::getcsr()) { simd::setcsr(g_hostMxcsr); }
    ~HostMxcsr() { simd::setcsr(saved); }
};

}  // namespace msm2host
