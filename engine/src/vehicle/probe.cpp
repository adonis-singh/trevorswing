// GTA's per-wheel suspension probe steps, translated along their executed paths (ddd700.inc, ddd050.inc; regenerate
// with engine/tools/vehicle/lift_probe.sh). .data reads go through G() (defined by the program).

#include <cstdint>
#include <cstring>

#include "tse/simd.h"
#include "tse/vehicle.h"

#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::veh {
namespace {

#include "ddd050.inc"
#include "ddd700.inc"

}  // namespace

void probeConsume(uint64_t rsp, uint64_t wheel, uint64_t results, uint64_t collider, uint64_t matrix, float dt5) {
    fddd700::liftedProbeConsume(rsp, reinterpret_cast<const void*>(wheel), reinterpret_cast<const void*>(results),
                                reinterpret_cast<const void*>(collider), reinterpret_cast<const void*>(matrix), dt5);
}

void probePrep(uint64_t rsp, uint64_t wheel, uint64_t edx) {
    fddd050::liftedProbePrep(rsp, reinterpret_cast<const void*>(wheel), edx);
}

}  // namespace tse::veh
