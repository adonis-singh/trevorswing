// The Euphoria translations (tse::euphoria, src/euphoria) against GTA on a held call (held_step.h): the activation
// 0x2114060, the pre-step 0x2116e00, the step 0x2116fd0 and the message post 0x2112c50.
// engine/tools/gta_nm_session.py holds euphoria.spec's nm_activate in the drop, then nm_prestep, nm_step and nm_post
// while the agent is active, each with its return, into a directory whose name starts with the hook's.
// timeGetTime (the activation's NM seed) reads 0 in both runs.
//   tse_nm_replay <dir> [--missing out] [--trace out]
#include "held_step.h"
#include "../src/core/lifted/teb.h"
#include "../src/euphoria/nm.h"

#include <filesystem>

uint32_t liftTimeGetTime() { return 0; }

namespace {

constexpr uint64_t kTimeGetTimeSlot = 0x5121f0c;
MSABI uint32_t timeZero() { return 0; }

float dtOf(const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    return dt;
}

void setup(const ts::Regs& r) {
    useTls(held::g_tlsBlock);
    *(uint64_t*)(gd::g_exe.base + kTimeGetTimeSlot) = (uint64_t)&timeZero;
    std::printf("rcx %#lx rdx %#lx r8 %#lx r9 %#lx dt %g\n", (unsigned long)r.rcx, (unsigned long)r.rdx,
                (unsigned long)r.r8, (unsigned long)r.r9, dtOf(r));
}

}  // namespace

int main(int argc, char** argv) {
    const held::Call calls[] = {
        {"nm_activate", {}, setup, 0x2114060,
         [](const ts::Regs& r) { tse::euphoria::nmActivate(r.rsp, r.rcx, r.rdx, r.r8, r.r9); }},
        {"nm_prestep", {}, setup, 0x2116e00,
         [](const ts::Regs& r) { tse::euphoria::nmPreStep(r.rsp, r.rcx, dtOf(r)); }},
        {"nm_step", {}, setup, 0x2116fd0, [](const ts::Regs& r) { tse::euphoria::nmStep(r.rsp, r.rcx, dtOf(r)); }},
        {"nm_post", {}, setup, 0x2112c50,
         [](const ts::Regs& r) { tse::euphoria::nmPost(r.rsp, r.rcx, r.rdx, r.r8); }},
    };
    const std::string dir = argc > 1 ? std::filesystem::path(argv[1]).filename().string() : "";
    for (const held::Call& c : calls)
        if (dir.starts_with(c.hook)) return held::heldStepMain(argc, argv, c);
    std::fprintf(stderr, "usage: %s <dir named nm_activate*, nm_prestep*, nm_step*, or nm_post*> [--missing out] "
                 "[--trace out]\n", argv[0]);
    return 2;
}
