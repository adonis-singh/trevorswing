// GTA's vehicle step: ProcessPhysics 0xdb8a00, ProcessControl 0xdbbf90, the suspension probes 0xddd700 / 0xddd050,
// the wheel contact 0xea58a0 and the post-simulator vfuncs 0xe0ad80 / 0xdf1920, one translation along the executed
// paths (db8a00.inc; regenerate with engine/tools/vehicle/lift_physics.sh); the collider job 0x1077ec0, 0x10768f0 and
// 0x10767e0 are the simulator translation's. .data reads go through G() (defined by the program).

#include <cstdint>
#include <cstring>

#include "tse/simd.h"
#include "tse/traffic.h"
#include "tse/vehicle.h"

#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::veh {
namespace {

#include "db8a00.inc"

}  // namespace

void processPhysics(uint64_t rsp, uint64_t vehicle, float dt, uint64_t canPostpone, uint64_t timeslice) {
    fdb8a00::liftedProcessPhysics(rsp, reinterpret_cast<const void*>(vehicle), dt, canPostpone, timeslice);
}

void processControl(uint64_t rsp, uint64_t vehicle, uint64_t flag, float xmm2) {
    fdb8a00::liftedProcessControl(rsp, reinterpret_cast<const void*>(vehicle), flag, xmm2);
}

void probeConsume(uint64_t rsp, uint64_t wheel, uint64_t results, uint64_t collider, uint64_t matrix, float dt5) {
    fdb8a00::liftedProbeConsume(rsp, reinterpret_cast<const void*>(wheel), reinterpret_cast<const void*>(results),
                                reinterpret_cast<const void*>(collider), reinterpret_cast<const void*>(matrix), dt5);
}

void probePrep(uint64_t rsp, uint64_t wheel, uint64_t edx) {
    fdb8a00::liftedProbePrep(rsp, reinterpret_cast<const void*>(wheel), edx);
}

void wheelContact(uint64_t rsp, uint64_t wheel, uint64_t contact, uint64_t results, uint64_t matrix) {
    fdb8a00::liftedWheelContact(rsp, reinterpret_cast<const void*>(wheel), reinterpret_cast<const void*>(contact),
                                reinterpret_cast<const void*>(results), reinterpret_cast<const void*>(matrix));
}

void writeBackMatrix(uint64_t rsp, uint64_t vehicle, uint64_t matrix, uint64_t r8, uint64_t r9) {
    fdb8a00::liftedWriteBackMatrix(rsp, reinterpret_cast<const void*>(vehicle), reinterpret_cast<const void*>(matrix),
                                   r8, r9);
}

void colliderVelocity(uint64_t rsp, uint64_t collider, uint64_t dt) {
    fdb8a00::liftedColliderVelocity(rsp, reinterpret_cast<const void*>(collider), reinterpret_cast<const void*>(dt));
}

void colliderLastMatrix(uint64_t rsp, uint64_t collider, uint64_t flag) {
    fdb8a00::liftedColliderLastMatrix(rsp, reinterpret_cast<const void*>(collider), flag);
}

void colliderJob(uint64_t rsp, uint64_t job) { fdb8a00::liftedColliderJob(rsp, reinterpret_cast<const void*>(job)); }

void automobileVf378(uint64_t rsp, uint64_t vehicle, uint64_t rdx, uint64_t r8, uint64_t r9) {
    fdb8a00::liftedVf378(rsp, reinterpret_cast<const void*>(vehicle), reinterpret_cast<const void*>(rdx), r8, r9);
}

}  // namespace tse::veh
