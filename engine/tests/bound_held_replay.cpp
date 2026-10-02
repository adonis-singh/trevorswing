// The static-bounds instancing translation (src/physics/bounds/bounds.h setResource) against GTA on a held call
// (held_step.h): engine/tools/gta_ew_session.py holds bounds.spec sb_set (fwStaticBoundsStore vf 44 0x93a450) at its
// entry and its return while a teleport streams the map collision around the target in.
//   tse_bound_held_replay <dir> [--missing out] [--trace out] [--serial out]
#include "held_step.h"
#include "../src/core/lifted/teb.h"
#include "../src/physics/bounds/bounds.h"

int main(int argc, char** argv) {
    const held::Call call{"sb_set", {},
                          [](const ts::Regs& r) {
                              useTls(held::g_tlsBlock);
                              std::printf("sb_set: store %#lx index %lu root %#lx\n", (unsigned long)r.rcx,
                                          (unsigned long)(r.rdx & 0xffffffff), (unsigned long)r.r8);
                          },
                          0x93a450,
                          [](const ts::Regs& r) {
                              tse::bounds::setResource(r.rsp, r.rcx, static_cast<uint32_t>(r.rdx), r.r8);
                          }};
    return held::heldStepMain(argc, argv, call);
}
