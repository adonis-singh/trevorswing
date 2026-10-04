// Held native explosion completion and ordinary-contact discovery; held_step.h fetches required pages and traces
// the real entry. Full reaction translation is pending, so only --missing/--trace/--serial are available.
#include "held_step.h"
#include "../src/core/lifted/teb.h"

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const auto recording = ts::Recording::load(argv[1]);
    std::string hook;
    for (const auto& record : recording.records)
        if (record.phase == 0) hook = recording.hooks.at(record.hook).name;
    const uint64_t entry = hook == "sim_complete" ? 0x1828060 :
                           hook == "sim_response" ? 0x1828490 :
                           hook == "contact_response" ? 0x1dc1f50 : 0;
    if (!entry) {
        std::fprintf(stderr, "unknown collision hook %s\n", hook.c_str());
        return 2;
    }
    held::Call call{hook.c_str(), {}, [](const ts::Regs&) { useTls(held::g_tlsBlock); }, entry, {}, held::placeWakeNobody};
    return held::heldStepMain(argc, argv, call);
}
