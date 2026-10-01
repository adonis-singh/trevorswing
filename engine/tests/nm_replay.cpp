// The Euphoria translations (tse::euphoria, src/euphoria) against GTA on a held call (held_step.h): the pre-step
// 0x2116e00, the step 0x2116fd0, the message post 0x2112c50 and the incoming transforms 0x2112cc0.
// engine/tools/gta_nm_session.py holds euphoria.spec's nm_prestep, nm_step, nm_post or nm_incoming while an agent is
// active, then its return, into a directory whose name starts with the hook's.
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

typedef MSABI void (*Step)(uint64_t, float);
typedef MSABI void (*Post)(uint64_t, uint64_t, uint64_t);
typedef MSABI void (*Incoming)(uint64_t, uint64_t);

void setup(const ts::Regs& r) {
    tse::euphoria::gTeb = gd::g_teb;
    std::printf("rcx %#lx rdx %#lx r8 %#lx dt %g\n", (unsigned long)r.rcx, (unsigned long)r.rdx,
                (unsigned long)r.r8, dtOf(r));
}

}  // namespace

int main(int argc, char** argv) {
    const held::Call calls[] = {
        {"nm_prestep", {}, setup, [](const ts::Regs& r) { ((Step)(gd::g_exe.base + 0x2116e00))(r.rcx, dtOf(r)); },
         [](const ts::Regs& r) { tse::euphoria::nmPreStep(r.rcx, dtOf(r)); }},
        {"nm_step", {}, setup, [](const ts::Regs& r) { ((Step)(gd::g_exe.base + 0x2116fd0))(r.rcx, dtOf(r)); },
         [](const ts::Regs& r) { tse::euphoria::nmStep(r.rcx, dtOf(r)); }},
        {"nm_post", {}, setup, [](const ts::Regs& r) { ((Post)(gd::g_exe.base + 0x2112c50))(r.rcx, r.rdx, r.r8); },
         [](const ts::Regs& r) { tse::euphoria::nmPost(r.rcx, r.rdx, r.r8); }},
        {"nm_incoming", {}, setup,
         [](const ts::Regs& r) { ((Incoming)(gd::g_exe.base + 0x2112cc0))(r.rcx, r.rdx); },
         [](const ts::Regs& r) { tse::euphoria::nmIncoming(r.rcx, r.rdx); }},
    };
    const std::string dir = argc > 1 ? std::filesystem::path(argv[1]).filename().string() : "";
    for (const held::Call& c : calls)
        if (dir.starts_with(c.hook)) return held::heldStepMain(argc, argv, c);
    std::fprintf(stderr, "usage: %s <dir named nm_prestep*, nm_step*, nm_post* or nm_incoming*> [--missing out] "
                 "[--trace out]\n", argv[0]);
    return 2;
}
