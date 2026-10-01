// GTA's CAutomobile::ProcessPhysics 0xdb8a00, ProcessControl 0xdbbf90, the wheel contact 0xea58a0 and the post-simulator vfuncs 0xe0ad80 /
// 0xdf1920 with their call trees, translated along the executed paths (<rva>.inc; regenerate with
// engine/tools/vehicle/lift_physics.sh). .data reads go
// through G() (defined by the program).

#include <cstdint>
#include <cstring>
#include <vector>

#include "tse/simd.h"
#include "tse/traffic.h"
#include "tse/vehicle.h"

#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::veh {
namespace {

std::vector<uint64_t>* g_jobs;

// 0x141f70: queues the integrator job (vehicle+0x14c0) on the physics job system; the caller runs it.
uint64_t enqueueJob(uint64_t job) {
    g_jobs->push_back(job);
    return 0;
}

// ucrtbase bsearch (Wine msvcrt bsearch_s probe order) with the comparator its only caller (0x1ea8580) passes,
// 0xae8f00: unsigned compare of the u32 at the start of the key and of the element.
uint64_t bsearchHash(uint64_t key, uint64_t base, uint64_t n, uint64_t width) {
    uint32_t k = rd<uint32_t>(key);
    int64_t lo = 0, hi = static_cast<int64_t>(n) - 1;
    while (lo <= hi) {
        int64_t c = lo + (hi - lo) / 2;
        uint32_t e = rd<uint32_t>(base + c * width);
        if (k == e) return base + c * width;
        if (k < e) hi = c - 1;
        else lo = c + 1;
    }
    return 0;
}

#include "db8a00.inc"
#include "ea58a0.inc"
#include "e0ad80.inc"
#include "df1920.inc"
#include "10768f0.inc"
#include "10767e0.inc"
#include "1077ec0.inc"
#include "dbbf90.inc"

}  // namespace

void processPhysics(uint64_t rsp, uint64_t vehicle, float dt, uint64_t canPostpone, uint64_t timeslice,
                    std::vector<uint64_t>& jobs) {
    g_jobs = &jobs;
    fdb8a00::liftedProcessPhysics(rsp, reinterpret_cast<const void*>(vehicle), dt, canPostpone, timeslice);
}

void processControl(uint64_t rsp, uint64_t vehicle, std::vector<uint64_t>& jobs) {
    g_jobs = &jobs;
    fdbbf90::liftedProcessControl(rsp, reinterpret_cast<const void*>(vehicle));
}

void wheelContact(uint64_t rsp, uint64_t wheel, uint64_t contact, uint64_t results, uint64_t matrix) {
    fea58a0::liftedWheelContact(rsp, reinterpret_cast<const void*>(wheel), reinterpret_cast<const void*>(contact),
                                reinterpret_cast<const void*>(results), reinterpret_cast<const void*>(matrix));
}

void writeBackMatrix(uint64_t rsp, uint64_t vehicle, uint64_t matrix, uint64_t r8, uint64_t r9) {
    fe0ad80::liftedWriteBackMatrix(rsp, reinterpret_cast<const void*>(vehicle), reinterpret_cast<const void*>(matrix),
                                   r8, r9);
}

void colliderVelocity(uint64_t rsp, uint64_t collider, uint64_t dt) {
    f10768f0::liftedColliderVelocity(rsp, reinterpret_cast<const void*>(collider), reinterpret_cast<const void*>(dt));
}

void colliderLastMatrix(uint64_t rsp, uint64_t collider, uint64_t flag) {
    f10767e0::liftedColliderLastMatrix(rsp, reinterpret_cast<const void*>(collider), flag);
}

void colliderJob(uint64_t rsp, uint64_t job) { f1077ec0::liftedColliderJob(rsp, reinterpret_cast<const void*>(job)); }

void automobileVf378(uint64_t rsp, uint64_t vehicle, uint64_t rdx, uint64_t r8, uint64_t r9) {
    fdf1920::liftedVf378(rsp, reinterpret_cast<const void*>(vehicle), reinterpret_cast<const void*>(rdx), r8, r9);
}

}  // namespace tse::veh
