// The on-foot ped physics translations (src/physics/ped/pedphys.h) against GTA on a held call (held_step.h):
// engine/tools/gta_ped_held_session.py holds one of the pedphys.spec hooks pp_process, pp_post, pp_ground, pp_impacts
// or nf_pair at its entry and its return while Trevor runs a pad. The held hook is the recording's last entry record.
//   tse_ped_held_replay <dir> [--missing out] [--trace out] [--serial out]
#include "held_step.h"
#include "../src/physics/ped/pedphys.h"
#include "ped_fixture.h"

#include <string>

namespace {

namespace pp = tse::pedphys;

held::Call pedCall(const char* hook, uint64_t rva, std::function<void(const ts::Regs&)> translation, bool crt = false) {
    held::Call c{hook, {},
                 [hook](const ts::Regs& r) {
                     pp::useTls(held::g_tlsBlock);
                     std::printf("%s: rcx %#lx rdx %#lx r8 %#lx r9 %#lx\n", hook, (unsigned long)r.rcx,
                                 (unsigned long)r.rdx, (unsigned long)r.r8, (unsigned long)r.r9);
                 },
                 rva, std::move(translation)};
    c.crt = crt;
    return c;
}

}  // namespace

int main(int argc, char** argv) {
    PedFixture physicsFixture;tse::traffic::TrafficServiceScope physicsServices(physicsFixture);
    const held::Call calls[] = {
        pedCall("pp_process", 0x1b67620,
                [](const ts::Regs& r) { pp::processPhysics(r.rsp, r.rcx, r.xmm_f(1), r.r8, r.r9); }, true),
        pedCall("pp_post", 0x1b42d00, [](const ts::Regs& r) { pp::postPhysics(r.rsp, r.rcx, r.rdx, r.r8); }),
        pedCall("pp_ground", 0x1b50640, [](const ts::Regs& r) { pp::groundUpdate(r.rsp, r.rcx, r.rdx); }),
        pedCall("pp_impacts", 0x1b53480, [](const ts::Regs& r) { pp::impacts(r.rsp, r.rcx, r.rdx); }),
        pedCall("nf_pair", 0x106f530, [](const ts::Regs& r) { pp::narrowPair(r.rsp, r.rdx); }),
    };
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <dir> [--missing out] [--trace out] [--serial out]\n", argv[0]);
        return 2;
    }
    const auto rec = ts::Recording::load(argv[1]);
    std::string held;
    for (const auto& cr : rec.records)
        if (cr.phase == 0) held = rec.hooks.at(cr.hook).name;
    for (const held::Call& c : calls)
        if (held == c.hook) return held::heldStepMain(argc, argv, c);
    std::fprintf(stderr, "%s: the held call is %s, not a ped physics hook\n", argv[1], held.c_str());
    return 2;
}
