// The Euphoria translations (tse::euphoria, src/euphoria) against GTA on a held call (held_step.h): the activation
// 0x2114060, the pre-step 0x2116e00, the step 0x2116fd0 and the message post 0x2112c50.
// engine/tools/gta_nm_session.py holds euphoria.spec's nm_activate in the drop, then nm_prestep, nm_step and nm_post
// while the agent is active, each with its return, into a directory whose name starts with the hook's.
//   tse_nm_replay <dir> [--missing out] [--trace out]
#include "held_step.h"
#include "../src/euphoria/nm.h"

#include <filesystem>

namespace {

float dtOf(const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    return dt;
}

// a register argument: live-image addresses (message names in .rdata) to the mapped image
uint64_t arg(uint64_t v) { return reinterpret_cast<uint64_t>(held::mapped(v)); }

typedef MSABI uint64_t (*Activate)(uint64_t, uint64_t, uint64_t, uint64_t);
typedef MSABI void (*Step)(uint64_t, float);
typedef MSABI void (*Post)(uint64_t, uint64_t, uint64_t);

void setup(const ts::Regs& r) {
    tse::euphoria::gTeb = gd::g_teb;
    std::printf("rcx %#lx rdx %#lx r8 %#lx r9 %#lx dt %g\n", (unsigned long)r.rcx, (unsigned long)r.rdx,
                (unsigned long)r.r8, (unsigned long)r.r9, dtOf(r));
}

}  // namespace

int main(int argc, char** argv) {
    const held::Call calls[] = {
        {"nm_activate", {}, setup,
         [](const ts::Regs& r) {
             ((Activate)(gd::g_exe.base + 0x2114060))(arg(r.rcx), arg(r.rdx), arg(r.r8), arg(r.r9));
         },
         [](const ts::Regs& r) { tse::euphoria::nmActivate(arg(r.rcx), arg(r.rdx), arg(r.r8), arg(r.r9)); }},
        {"nm_prestep", {}, setup,
         [](const ts::Regs& r) { ((Step)(gd::g_exe.base + 0x2116e00))(arg(r.rcx), dtOf(r)); },
         [](const ts::Regs& r) { tse::euphoria::nmPreStep(arg(r.rcx), dtOf(r)); }},
        {"nm_step", {}, setup,
         [](const ts::Regs& r) { ((Step)(gd::g_exe.base + 0x2116fd0))(arg(r.rcx), dtOf(r)); },
         [](const ts::Regs& r) { tse::euphoria::nmStep(arg(r.rcx), dtOf(r)); }},
        {"nm_post", {}, setup,
         [](const ts::Regs& r) { ((Post)(gd::g_exe.base + 0x2112c50))(arg(r.rcx), arg(r.rdx), arg(r.r8)); },
         [](const ts::Regs& r) { tse::euphoria::nmPost(arg(r.rcx), arg(r.rdx), arg(r.r8)); }},
    };
    const std::string dir = argc > 1 ? std::filesystem::path(argv[1]).filename().string() : "";
    for (const held::Call& c : calls)
        if (dir.starts_with(c.hook)) return held::heldStepMain(argc, argv, c);
    std::fprintf(stderr, "usage: %s <dir named nm_activate*, nm_prestep*, nm_step*, or nm_post*> [--missing out] "
                 "[--trace out]\n", argv[0]);
    return 2;
}
