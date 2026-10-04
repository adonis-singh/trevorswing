// GTA's vehicle wheel/body integrator job 0xf27cf0 and its call tree, translated instruction by instruction
// (f27cf0.inc, regenerate with engine/tools/vehicle/lift_integrator.sh). The statements in the translation call
// the functions below for virtual calls and the lifted runtime's CRT for CRT imports.

#include <climits>
#include <cstdint>
#include <cstring>

#include "tse/simd.h"
#include "tse/vehicle.h"
#include "tse/traffic.h"

#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::veh {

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

// phArchetype vtable slot 0x70 on the vehicle's archetype ([[vehicle+0x30]+0x10]): 0xdac9a0 for vtable 0x26585c0.
float archetypeSlot70(uint64_t obj) {
    if (rd<uint64_t>(obj) - kGtaBase != 0x26585c0) __builtin_trap();
    return rd<float>(obj + 0x40);
}

#include "f27cf0.inc"

}  // namespace

uint64_t integrateJob(uint64_t rsp, uint64_t job) {
    return ff27cf0::liftedIntegrateJob(rsp, reinterpret_cast<const void*>(job));
}

}  // namespace tse::veh
