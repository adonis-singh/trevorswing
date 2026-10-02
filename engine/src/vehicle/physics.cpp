// GTA's vehicle step: ProcessPhysics 0xdb8a00, ProcessControl 0xdbbf90, the suspension probes 0xddd700 / 0xddd050,
// the wheel contact 0xea58a0 and the post-simulator vfuncs 0xe0ad80 / 0xdf1920, one translation along the executed
// paths (db8a00.inc; regenerate with engine/tools/vehicle/lift_physics.sh); the collider job 0x1077ec0, 0x10768f0 and
// 0x10767e0 are the simulator translation's. .data reads go through G() (defined by the program).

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

// kernel32 InitOnceBeginInitialize / InitOnceComplete (import slots 0x5121564 / 0x512156c) on one thread, as the
// replays bind them (gta_dump.h init_once_begin / init_once_complete).
uint64_t initOnceBegin(uint64_t once, uint64_t flags, uint64_t pending, uint64_t context) {
    uint64_t v = rd<uint64_t>(once);
    if ((v & 3) == 2) {
        wr<uint32_t>(pending, 0);
        if (context) wr<uint64_t>(context, v & ~3ull);
        return 1;
    }
    if (flags & 1) return 0;
    wr<uint64_t>(once, 1);
    wr<uint32_t>(pending, 1);
    return 1;
}

uint64_t initOnceComplete(uint64_t once, uint64_t context) {
    wr<uint64_t>(once, context | 2);
    return 1;
}

#include "db8a00.inc"

}  // namespace

void processPhysics(uint64_t rsp, uint64_t vehicle, float dt, uint64_t canPostpone, uint64_t timeslice,
                    std::vector<uint64_t>& jobs) {
    g_jobs = &jobs;
    fdb8a00::liftedProcessPhysics(rsp, reinterpret_cast<const void*>(vehicle), dt, canPostpone, timeslice);
}

void processControl(uint64_t rsp, uint64_t vehicle, uint64_t flag, float xmm2, std::vector<uint64_t>& jobs) {
    g_jobs = &jobs;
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
