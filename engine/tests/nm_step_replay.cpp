// The Euphoria step 0x2116fd0 (tse::euphoria::nmStep, src/euphoria) against GTA on a held step (held_step.h):
// engine/tools/gta_nm_session.py holds the step's entry (euphoria.spec nm_step) while an agent is active, and the
// physics update's next call 0x1831730 (nm_after_step).
//   tse_nm_step_replay <dir> [--missing out] [--trace out]
#include "held_step.h"
#include "../src/euphoria/nm.h"

namespace {

float dtOf(const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    return dt;
}

typedef MSABI void (*Step)(uint64_t, float);

}  // namespace

int main(int argc, char** argv) {
    held::Call step{"nm_step",
                    {},
                    [](const ts::Regs& r) {
                        tse::euphoria::gTeb = gd::g_teb;
                        std::printf("step: engine %#lx dt %g\n", (unsigned long)r.rcx, dtOf(r));
                    },
                    [](const ts::Regs& r) { ((Step)(gd::g_exe.base + 0x2116fd0))(r.rcx, dtOf(r)); },
                    [](const ts::Regs& r) { tse::euphoria::nmStep(r.rcx, dtOf(r)); }};
    return held::heldStepMain(argc, argv, step);
}
