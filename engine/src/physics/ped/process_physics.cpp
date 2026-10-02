#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"

namespace tse::pedphys {
namespace {

#include "1b42d00.inc"
#include "1b50640.inc"
#include "1b53480.inc"
#include "1b67620.inc"
#include "106f530.inc"

}  // namespace

uint8_t processPhysics(uint64_t rsp, uint64_t ped, float dt, uint64_t r8, uint64_t r9) {
    tebOnce();
    return f1b67620::liftedProcessPhysics(rsp, reinterpret_cast<const void*>(ped), dt, r8, r9);
}

void postPhysics(uint64_t rsp, uint64_t ped, uint64_t rdx, uint64_t r8) {
    tebOnce();
    f1b42d00::liftedPostPhysics(rsp, reinterpret_cast<const void*>(ped), rdx, r8);
}

void groundUpdate(uint64_t rsp, uint64_t ped, uint64_t arg) {
    tebOnce();
    f1b50640::liftedGround(rsp, reinterpret_cast<const void*>(ped), arg);
}

void impacts(uint64_t rsp, uint64_t ped, uint64_t iterator) {
    tebOnce();
    f1b53480::liftedImpacts(rsp, reinterpret_cast<const void*>(ped), iterator);
}

void narrowPair(uint64_t rsp, uint64_t pair) {
    tebOnce();
    f106f530::liftedPair(rsp, 0, reinterpret_cast<const void*>(pair));
}

}  // namespace tse::pedphys
