// The player's motion-tree compose job 0x22ddad0(job) (engine/src/core/lifted/22ddad0.inc: the emitter 0x22dab30
// writes the node commands, the runner 0x22d9f50 appends the skeleton commands, lays out the frame slots, copies the
// commands into a block of the job's allocator and submits the ready ones) against GTA on a held call (held_step.h):
// engine/tools/gta_compose_session.py holds compose.spec ab_job at its entry and at its return. The submit
// 0x142c40(records, count) is a ret in both runs: the commands are compared as written, before GTA's workers run them
// (those writes, the commands' pending counts and the block's bits freed by the finish command 0x22d57e0, are in the
// game's post.bin).
//   tse_compose_held <dir> [--missing out] [--trace out]
#include <sys/mman.h>

#include "held_step.h"

#include "tse/simd.h"
#include "tse/gta_image.h"
#include "../src/core/lifted/crt.h"

namespace cj {
namespace simd {
using namespace tse::simd::portable;
using tse::simd::Flags;
}  // namespace simd
#include "../src/core/lifted/runtime.h"
uint64_t G(uint64_t rva) { return ::G(rva); }
uint64_t liftCode(uint64_t p) { return ::liftCode(p); }
void liftBadTarget(uint64_t site, uint64_t target) { ::liftBadTarget(site, target); }
void liftUnreached(uint64_t rva) { ::liftUnreached(rva); }
void composeSubmit(uint64_t, uint32_t) {}
#include "../src/core/lifted/22ddad0.inc"
}  // namespace cj

namespace {
constexpr uint64_t kSubmit = 0x142c40;
constexpr uint64_t kRecord = 0xa0;
uint64_t g_job;

uint64_t q(uint64_t a) { return *reinterpret_cast<const uint64_t*>(a); }

// After the submit GTA's workers count down the pending counts (+0x68) of the commands and of the job's finish record
// (job +0x50, which the runner makes wait for them), and the finish command frees the block's bits: the block's two-word header (bitmap word index, bits taken) sits before the commands, the allocator
// (job +0x18) holds the bitmap at +8 and the unit shift at u8 +0x1c. The job's memory is the translation's after the
// runs, equal to the original's when the translation passes.
bool handedOff(uint64_t a) {
    const uint64_t alloc = q(g_job + 0x18), records = q(q(q(g_job + 8) + 0x48) + 0x280);
    const uint64_t word = q(records - 0x10), mask = q(records - 8);
    const uint64_t bytes = static_cast<uint64_t>(__builtin_popcountll(mask)) << *reinterpret_cast<const uint8_t*>(alloc + 0x1c);
    const uint64_t bits = q(alloc + 8) + word * 8;
    if (a == bits || a == bits + 4 || a == q(g_job + 0x50) + 0x68) return true;
    return a >= records && a < records - 0x10 + bytes && (a - records) % kRecord == 0x68;
}
}  // namespace

int main(int argc, char** argv) {
    tse::simd::setcsr(tse::kGtaMxcsr);
    held::Call job{"ab_job",
                   {},
                   [](const ts::Regs& r) {
                       g_job = r.rcx;
                       std::printf("job %#lx\n", (unsigned long)r.rcx);
                   },
                   0x22ddad0,
                   [](const ts::Regs& r) { cj::f22ddad0::liftedComposeJob(reinterpret_cast<const void*>(r.rcx)); },
                   [] {
                       uint8_t* code = (uint8_t*)(gd::g_exe.base + kSubmit);
                       mprotect((void*)((uint64_t)code & ~0xfffull), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC);
                       *code = 0xc3;
                   },
                   nullptr,
                   {},
                   handedOff};
    return held::heldStepMain(argc, argv, job);
}
