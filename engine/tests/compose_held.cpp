// The motion-tree compose translations (engine/src/core/lifted/) against GTA on held calls (held_step.h):
// engine/tools/gta_compose_session.py holds a compose.spec hook at its entry and at its return. The capture's
// directory name says which:
// - compose_job_*: the player's compose job 0x22ddad0(job) (22ddad0.inc: the emitter 0x22dab30 writes the node
//   commands, the runner 0x22d9f50 appends the skeleton commands, lays out the frame slots, copies the commands into a
//   block of the job's allocator and submits the ready ones to 0x142c40(records, count)) and every command of the
//   block after it, in one thread: the original's submit runs GTA's handlers (record +0x60), the translation's the
//   lifted ones (compose.cpp's), both in compose.cpp's order. The job's own successor [job+0x50], outside the block,
//   only has its pending count lowered, as GTA's workers do when the block is done. The game, frozen while the call
//   is held, has run none of the commands in post.bin: only the translation is compared. With --job the submit is a
//   ret in both runs, and the original is also compared with the game.
// - compose_expr_*: the expression command 0x22d4f60(record) (22d4f60.inc, the crExpressions interpreter 0x1c6c680).
// - compose_solver_*: the solver command 0x22d5a10(record) (22d5a10.inc).
//   tse_compose_held <dir> [--job] [--missing out] [--trace out]
#include <sys/mman.h>

#include <filesystem>

#include "held_step.h"

#include "tse/anim.h"
#include "tse/simd.h"
#include "tse/gta_image.h"
#include "../src/core/lifted/crt.h"

namespace cj {
namespace simd {
using namespace tse::simd::portable;
using tse::simd::Flags;
using tse::simd::lockedAdd;
using tse::simd::lockedCmpxchg;
using tse::simd::lockedUpdate;
using tse::simd::lockedXchg;
}  // namespace simd
#include "../src/core/lifted/runtime.h"
#include "../src/core/lifted/native_memory.h"
uint64_t G(uint64_t rva) { return ::G(rva); }
uint64_t liftCode(uint64_t p) { return ::liftCode(p); }
void liftBadTarget(uint64_t site, uint64_t target) { ::liftBadTarget(site, target); }
void liftUnreached(uint64_t rva) { ::liftUnreached(rva); }
#include "../src/core/lifted/22d5b70.inc"
#include "../src/core/lifted/22d56b0.inc"
#include "../src/core/lifted/22d5800.inc"
#include "../src/core/lifted/22d6a10.inc"
#include "../src/core/lifted/22d4780.inc"
#include "../src/core/lifted/22d34a0.inc"
#include "../src/core/lifted/22d5000.inc"
#include "../src/core/lifted/22d4580.inc"
#include "../src/core/lifted/22d6c00.inc"
#include "../src/core/lifted/22d5b90.inc"
#include "../src/core/lifted/22d4f60.inc"
#include "../src/core/lifted/22d5580.inc"
#include "../src/core/lifted/22d5a10.inc"
#include "../src/core/lifted/22d9e10.inc"
#include "../src/core/lifted/22d7b90.inc"
#include "../src/core/lifted/22d57e0.inc"
void composeSubmit(uint64_t list, uint32_t count);
#include "../src/core/lifted/22ddad0.inc"
}  // namespace cj

namespace {
constexpr uint64_t kSubmit = 0x142c40;
uint64_t g_job;
bool g_chain;  // the submit runs the block (else it is a ret)

uint64_t q(uint64_t a) { return *reinterpret_cast<const uint64_t*>(a); }

// The block the runner filled: [[job+8]+0x48]+0x280 its first command; its two-word header (bitmap word index, bits
// taken) sits before it, the allocator (job +0x18) holds the unit shift at u8 +0x1c.
struct Block {
    uint64_t records, end;
};
Block block() {
    const uint64_t records = q(q(q(g_job + 8) + 0x48) + 0x280);
    const uint64_t units = static_cast<uint64_t>(__builtin_popcountll(q(records - 8)));
    return {records, records - 0x10 + (units << *reinterpret_cast<const uint8_t*>(q(g_job + 0x18) + 0x1c))};
}

// compose.cpp's composeSubmit over the block: run a ready command, lower its successors' pending counts (+0x50, +0x58
// -> +0x68), queue the block's that reach 0.
template <class Run>
void runBlock(uint64_t list, uint32_t count, Run run) {
    const Block b = block();
    std::vector<uint64_t> ready(reinterpret_cast<const uint64_t*>(list), reinterpret_cast<const uint64_t*>(list) + count);
    while (!ready.empty()) {
        const uint64_t rec = ready.back();
        ready.pop_back();
        if (!run(rec)) {
            std::printf("command %#lx (handler rva %#lx) failed\n", (unsigned long)rec,
                        (unsigned long)(q(rec + 0x60) - gd::g_exe.base));
            std::exit(2);
        }
        for (uint64_t slot : {0x50, 0x58}) {
            const uint64_t next = q(rec + slot);
            if (!next) continue;
            int32_t& pending = *reinterpret_cast<int32_t*>(next + 0x68);
            if (--pending == 0 && next >= b.records && next < b.end) ready.push_back(next);
        }
    }
}

MSABI void submitOriginal(uint64_t list, uint32_t count) {
    runBlock(list, count, [](uint64_t rec) { return reinterpret_cast<MSABI uint8_t (*)(uint64_t)>(q(rec + 0x60))(rec); });
}

uint8_t runLifted(uint64_t rec) {
    const void* r = reinterpret_cast<const void*>(rec);
    switch (q(rec + 0x60) - gd::g_exe.base) {
    case 0x12280: return 1;
    case 0x22d34a0: return cj::f22d34a0::liftedFrameAdd(r);
    case 0x22d4580: return cj::f22d4580::liftedFrameSample(r);
    case 0x22d4780: return cj::f22d4780::liftedFrameBlend(r);
    case 0x22d4f60: return cj::f22d4f60::liftedFrameExpressions(r);
    case 0x22d5000: return cj::f22d5000::liftedFrameAddFill(r);
    case 0x22d5580: return cj::f22d5580::liftedFrameFilterMask(r);
    case 0x22d56b0: return cj::f22d56b0::liftedFrameCopy(r);
    case 0x22d57e0: return cj::f22d57e0::liftedComposeFinish(r);
    case 0x22d5800: return cj::f22d5800::liftedFrameFromSkeleton(r);
    case 0x22d5a10: return cj::f22d5a10::liftedFrameSolvers(r);
    case 0x22d5b70: return cj::f22d5b70::liftedFrameInvalidate(r);
    case 0x22d5b90: return cj::f22d5b90::liftedFrameFromMatrices(r);
    case 0x22d6a10: return cj::f22d6a10::liftedFrameFillInvalid(r);
    case 0x22d6c00: return cj::f22d6c00::liftedFrameToSkeleton(r);
    case 0x22d7b90: return cj::f22d7b90::liftedFrameSpring(r);
    case 0x22d9e10: return cj::f22d9e10::liftedFrameFloatOutputs(r);
    }
    std::printf("command %#lx: handler rva %#lx not translated\n", (unsigned long)rec,
                (unsigned long)(q(rec + 0x60) - gd::g_exe.base));
    std::exit(2);
}
}  // namespace

void cj::composeSubmit(uint64_t list, uint32_t count) {
    if (g_chain) runBlock(list, count, runLifted);
}

namespace {
void printRecord(const ts::Regs& r) { std::printf("record %#lx\n", (unsigned long)r.rcx); }

held::Call command(const char* hook, uint64_t rva, uint8_t (*translation)(const void*)) {
    return {hook, {}, printRecord, rva,
            [translation](const ts::Regs& r) { translation(reinterpret_cast<const void*>(r.rcx)); }, {}};
}

held::Call job(bool chain) {
    return {"ab_job",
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
                if (!g_chain) {
                    *code = 0xc3;
                    return;
                }
                const uint64_t target = reinterpret_cast<uint64_t>(&submitOriginal);
                const uint8_t jump[] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};  // mov rax, target; jmp rax
                std::memcpy(code, jump, sizeof jump);
                std::memcpy(code + 2, &target, 8);
            },
            nullptr,
            {},
            {},
            nullptr,
            false,
            !chain};
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <dir> [--missing out] [--trace out]\n", argv[0]);
        return 2;
    }
    tse::simd::setcsr(tse::kGtaMxcsr);
    const std::string name = std::filesystem::path(argv[1]).filename();
    auto is = [&](const char* prefix) { return name.rfind(prefix, 0) == 0; };
    if (is("compose_job_")) {
        std::vector<char*> args(argv, argv + argc);
        const bool chain = argc < 3 || std::strcmp(argv[2], "--job") != 0;
        if (!chain) args.erase(args.begin() + 2);
        g_chain = chain;
        return held::heldStepMain(static_cast<int>(args.size()), args.data(), job(chain));
    }
    if (is("compose_expr_"))
        return held::heldStepMain(argc, argv, command("ab_expr", 0x22d4f60, cj::f22d4f60::liftedFrameExpressions));
    if (is("compose_solver_"))
        return held::heldStepMain(argc, argv, command("ab_solver", 0x22d5a10, cj::f22d5a10::liftedFrameSolvers));
    std::fprintf(stderr, "%s: not a compose_{job,expr,solver}_* capture\n", argv[1]);
    return 2;
}
