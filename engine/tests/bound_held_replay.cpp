// The static-bounds instancing translation (tse/physics_bounds.h runBounds) against GTA on a held call
// (held_step.h): engine/tools/gta_ew_session.py holds bounds.spec sb_set (fwStaticBoundsStore vf 44 0x93a450) at its
// entry and its return while a teleport streams the map collision around the target in.
//   tse_bound_held_replay <dir> [--missing out] [--trace out] [--serial out]
#include "held_step.h"
#include "tse/physics_bounds.h"
#include "bounds_fixture.h"

int main(int argc, char** argv) {
    BoundsFixture fixture;
    tse::traffic::TrafficServiceScope services(fixture);
    const held::Call call{"sb_set", {},
                          [](const ts::Regs& r) {
                              std::printf("sb_set: store %#lx index %lu root %#lx\n", (unsigned long)r.rcx,
                                          (unsigned long)(r.rdx & 0xffffffff), (unsigned long)r.r8);
                          },
                          0x93a450,
                          [](const ts::Regs& r) {
                              LiftCpu cpu;
                              std::memcpy(cpu.g,&r.rax,sizeof cpu.g);
                              std::memcpy(cpu.x,r.xmm,sizeof cpu.x);
                              tse::bounds::runBounds(cpu,G(0x93a450),reinterpret_cast<uint64_t>(gd::g_teb));
                          }};
    return held::heldStepMain(argc, argv, call);
}
