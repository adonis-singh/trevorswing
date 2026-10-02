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
}

int main(int argc, char** argv) {
    tse::simd::setcsr(tse::kGtaMxcsr);
    held::Call job{"ab_job",
                   {},
                   [](const ts::Regs& r) { std::printf("job %#lx\n", (unsigned long)r.rcx); },
                   0x22ddad0,
                   [](const ts::Regs& r) { cj::f22ddad0::liftedComposeJob(reinterpret_cast<const void*>(r.rcx)); },
                   [] {
                       uint8_t* code = (uint8_t*)(gd::g_exe.base + kSubmit);
                       mprotect((void*)((uint64_t)code & ~0xfffull), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC);
                       *code = 0xc3;
                   }};
    return held::heldStepMain(argc, argv, job);
}
