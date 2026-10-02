// The CWanted translation (src/ambient/cwanted.h) against GTA on a held call (held_step.h):
// engine/tools/gta_wanted_session.py wanted_step* holds one of the wanted.spec entry hooks (Update, the crime report,
// the level raise, ...) at its entry and its return. The held hook is the recording's last entry record.
//   tse_wanted_step_replay <dir> [--missing out] [--trace out] [--serial out]
#include "held_step.h"
#include "../src/ambient/cwanted.h"
#include "../src/core/lifted/teb.h"

#include <string>

namespace {

using Entry = void (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

// Audio state a report hands to the audio thread, which writes it while the call runs: the lines it queues in the
// police scanner (object 0x3f59810, 0x9999f0), their time stamps 0x3f5fb88 and 0x3f79bf0, and the audio RNG 0x3fa337c.
bool audioHandedOff(uint64_t a) {
    const uint64_t rva = a - gd::g_exe.base;
    return (rva >= 0x3f5989c && rva < 0x3f59c28) || rva == 0x3f5fb88 || rva == 0x3f79bf0 || rva == 0x3fa337c ||
           rva == 0x3fa3380;
}

held::Call entryCall(const char* hook, uint64_t rva, Entry entry) {
    return {hook, {},
            [hook](const ts::Regs& r) {
                useTls(held::g_tlsBlock);
                std::printf("%s: rcx %#lx rdx %#lx r8 %#lx r9 %#lx\n", hook, (unsigned long)r.rcx, (unsigned long)r.rdx,
                            (unsigned long)r.r8, (unsigned long)r.r9);
            },
            rva,
            [entry](const ts::Regs& r) { entry(r.rsp, r.rcx, r.rdx, r.r8, r.r9); },
            {},
            nullptr,
            {},
            0,
            audioHandedOff};
}

}  // namespace

int main(int argc, char** argv) {
    namespace a = tse::ambient;
    const held::Call calls[] = {
        entryCall("wanted_update", 0x12c8eb0, a::cwantedUpdate),
        entryCall("wanted_set_level", 0x12c89f0, a::cwantedLevelFromPoints),
        entryCall("wanted_spotted", 0x12cb8e0, a::cwantedSpotted),
        entryCall("wanted_crime", 0x12be1b0, a::cwantedRaiseLevel),
        entryCall("wanted_set", 0x12cca70, a::cwantedSetLevel),
        entryCall("wanted_report", 0x12cc6b0, a::cwantedReportCrime),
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
    std::fprintf(stderr, "%s: the held call is %s, not a CWanted entry\n", argv[1], held.c_str());
    return 2;
}
