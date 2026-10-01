// The ragdoll switch 0x1b44430(ped) against GTA on a held call (held_step.h): engine/tools/gta_ragdoll_session.py
// holds it (ragdoll.spec rag_switch) inside SET_PED_TO_RAGDOLL and at its return. No translation yet: --trace gives
// the executed instructions for lift.py --executed.
//   tse_ragswitch_replay <dir> [--missing out] [--trace out]
#include "held_step.h"

namespace {

typedef MSABI void (*Switch)(uint64_t);

}  // namespace

int main(int argc, char** argv) {
    held::Call ragSwitch{"rag_switch",
                         {},
                         [](const ts::Regs& r) { std::printf("switch: ped %#lx\n", (unsigned long)r.rcx); },
                         [](const ts::Regs& r) { ((Switch)(gd::g_exe.base + 0x1b44430))(r.rcx); },
                         {}};
    return held::heldStepMain(argc, argv, ragSwitch);
}
