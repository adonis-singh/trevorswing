// The motion-tree compose command handlers of GTA5_Enhanced, translated by engine/tools/lift.py (the .inc files;
// regenerate with the command on their second line).
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "tse/anim.h"
#include "tse/compose.h"
#include "tse/simd.h"

#include "crt.h"

namespace tse::compose {

namespace lifted {

// Frames carry invalid lanes (0xffffffff) that meet invalid-operation NaNs (0xffc00000); only the portable path keeps
// x86's NaN operand order, the intrinsics let the compiler swap and fold the operations.
namespace simd {
using namespace tse::simd::portable;
using tse::simd::Flags;
using tse::simd::lockedAdd;
using tse::simd::lockedCmpxchg;
using tse::simd::lockedUpdate;
using tse::simd::lockedXchg;
}  // namespace simd
#include "runtime.h"
#include "native_memory.h"

#include "22d5b70.inc"
#include "22d56b0.inc"
#include "22d5800.inc"
#include "22d6a10.inc"
#include "22d4780.inc"
#include "22d34a0.inc"
#include "22d5000.inc"
#include "22d4580.inc"
#include "22d6c00.inc"
#include "22d5b90.inc"
#include "22d4f60.inc"
#include "22d5580.inc"
#include "22d5a10.inc"
#include "22d9e10.inc"
#include "22d7b90.inc"
#include "22d57e0.inc"

void composeSubmit(uint64_t list, uint32_t count);
#include "22ddad0.inc"

// The image addresses these translations take are code: the handler a record runs (+0x60), the emitter's switch
// targets and the expression interpreter's opcode handlers, which the dispatch leaves in the jump register. Nothing
// reads through them, so they stay RVAs.
uint64_t G(uint64_t rva) { return rva; }
void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "compose: bad jump target %#llx at 0x%llx\n", static_cast<unsigned long long>(target),
                 static_cast<unsigned long long>(site));
    std::abort();
}

uint8_t runRecord(uint8_t* rec) {
    uint64_t handler;
    std::memcpy(&handler, rec + 0x60, 8);
    switch (handler) {
    case 0x12280: return 1;  // capture: on PC only its place in the graph
    case 0x22d34a0: return f22d34a0::liftedFrameAdd(rec);
    case 0x22d4580: return f22d4580::liftedFrameSample(rec);
    case 0x22d4780: return f22d4780::liftedFrameBlend(rec);
    case 0x22d4f60: return f22d4f60::liftedFrameExpressions(rec);
    case 0x22d5000: return f22d5000::liftedFrameAddFill(rec);
    case 0x22d5580: return f22d5580::liftedFrameFilterMask(rec);
    case 0x22d56b0: return f22d56b0::liftedFrameCopy(rec);
    case 0x22d57e0: return f22d57e0::liftedComposeFinish(rec);
    case 0x22d5800: return f22d5800::liftedFrameFromSkeleton(rec);
    case 0x22d5a10: return f22d5a10::liftedFrameSolvers(rec);
    case 0x22d5b70: return f22d5b70::liftedFrameInvalidate(rec);
    case 0x22d5b90: return f22d5b90::liftedFrameFromMatrices(rec);
    case 0x22d6a10: return f22d6a10::liftedFrameFillInvalid(rec);
    case 0x22d6c00: return f22d6c00::liftedFrameToSkeleton(rec);
    case 0x22d7b90: return f22d7b90::liftedFrameSpring(rec);
    case 0x22d9e10: return f22d9e10::liftedFrameFloatOutputs(rec);
    case 0x22ddad0: return f22ddad0::liftedComposeJob(rec);
    }
    std::fprintf(stderr, "compose: record %p runs 0x%llx, not ported\n", static_cast<void*>(rec),
                 static_cast<unsigned long long>(handler));
    std::abort();
}

// GTA's job system (0x140142c40 takes the records whose u32 +0x68, the count of unfinished predecessors, is 0) runs a
// record once its predecessors have finished, then counts down its successors +0x50 and +0x58. One thread, the same
// order constraints.
void composeSubmit(uint64_t list, uint32_t count) {
    std::vector<uint8_t*> ready(count);
    std::memcpy(ready.data(), reinterpret_cast<const void*>(list), count * sizeof(uint8_t*));
    while (!ready.empty()) {
        uint8_t* rec = ready.back();
        ready.pop_back();
        if (!runRecord(rec)) {
            std::fprintf(stderr, "compose: record %p failed\n", static_cast<void*>(rec));
            std::abort();
        }
        for (int slot : {0x50, 0x58}) {
            uint8_t* next;
            std::memcpy(&next, rec + slot, 8);
            if (!next) continue;
            int32_t pending;
            std::memcpy(&pending, next + 0x68, 4);
            pending -= 1;
            std::memcpy(next + 0x68, &pending, 4);
            if (pending == 0) ready.push_back(next);
        }
    }
}

}  // namespace lifted

void invalidate(const uint8_t* cmd) { lifted::f22d5b70::liftedFrameInvalidate(cmd); }
void copy(const uint8_t* cmd) { lifted::f22d56b0::liftedFrameCopy(cmd); }
void fromSkeleton(const uint8_t* cmd) { lifted::f22d5800::liftedFrameFromSkeleton(cmd); }
void fillInvalid(const uint8_t* cmd) { lifted::f22d6a10::liftedFrameFillInvalid(cmd); }
void blend(const uint8_t* cmd) { lifted::f22d4780::liftedFrameBlend(cmd); }
void add(const uint8_t* cmd) { lifted::f22d34a0::liftedFrameAdd(cmd); }
void addFill(const uint8_t* cmd) { lifted::f22d5000::liftedFrameAddFill(cmd); }
void sample(const uint8_t* cmd) { lifted::f22d4580::liftedFrameSample(cmd); }
void toSkeleton(const uint8_t* cmd) { lifted::f22d6c00::liftedFrameToSkeleton(cmd); }
void fromMatrices(const uint8_t* cmd) { lifted::f22d5b90::liftedFrameFromMatrices(cmd); }
void expressions(const uint8_t* cmd) { lifted::f22d4f60::liftedFrameExpressions(cmd); }
void filterMask(const uint8_t* cmd) { lifted::f22d5580::liftedFrameFilterMask(cmd); }
void solvers(const uint8_t* cmd) { lifted::f22d5a10::liftedFrameSolvers(cmd); }
void floatOutputs(const uint8_t* cmd) { lifted::f22d9e10::liftedFrameFloatOutputs(cmd); }
void spring(const uint8_t* cmd) { lifted::f22d7b90::liftedFrameSpring(cmd); }

void runJob(uint8_t* job) {
    if (!lifted::f22ddad0::liftedComposeJob(job)) {
        std::fprintf(stderr, "compose: job %p found no block for its commands\n", static_cast<void*>(job));
        std::abort();
    }
}

}  // namespace tse::compose
