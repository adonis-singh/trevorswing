// CWanted::Update 0x12c8eb0 (docs/re-gta/wanted.md) against GTA on a held call (held_step.h):
// engine/tools/gta_wanted_session.py wanted_step holds wanted.spec wanted_update at its entry and its return.
//   tse_wanted_step_replay <dir> [--missing out] [--trace out] [--serial out]
#include "held_step.h"

int main(int argc, char** argv) {
    held::Call update{"wanted_update", {}, [](const ts::Regs&) {}, 0x12c8eb0, {}, {}, nullptr};
    return held::heldStepMain(argc, argv, update);
}
