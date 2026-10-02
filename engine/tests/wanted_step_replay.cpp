// CWanted::Update 0x12c8eb0 (tse::ambient::cwantedUpdate, src/ambient/cwanted.h) against GTA on a held call
// (held_step.h): engine/tools/gta_wanted_session.py wanted_step holds wanted.spec wanted_update at its entry and its
// return.
//   tse_wanted_step_replay <dir> [--missing out] [--trace out] [--serial out]
#include "held_step.h"
#include "../src/ambient/cwanted.h"
#include "../src/core/lifted/teb.h"

int main(int argc, char** argv) {
    held::Call update{"wanted_update", {},
                      [](const ts::Regs& r) {
                          useTls(held::g_tlsBlock);
                          std::printf("update: wanted %#lx pos %#lx vehicle %#lx local %u\n", (unsigned long)r.rcx,
                                      (unsigned long)r.rdx, (unsigned long)r.r8, (uint32_t)r.r9);
                      },
                      0x12c8eb0,
                      [](const ts::Regs& r) { tse::ambient::cwantedUpdate(r.rsp, r.rcx, r.rdx, r.r8, (uint32_t)r.r9); },
                      {}};
    return held::heldStepMain(argc, argv, update);
}
