// The rage simulator step 0x1080ae0 (tse::physics::simulatorStep, src/physics/simulator) against GTA on a held step
// (held_step.h): engine/tools/gta_ragdoll_session.py holds the step (ragdoll.spec sim_step) at its entry and its return.
// QueryPerformanceCounter reads 0 in both runs, as in the translation.
//   tse_simulator_replay <dir> [--missing out] [--trace out]
#include "held_step.h"
#include "../src/core/lifted/teb.h"
#include "../src/physics/simulator/simulator.h"

namespace {

constexpr uint64_t kQpcSlot = 0x512162c;

MSABI int qpcZero(uint64_t* counter) {
    *counter = 0;
    return 1;
}

float dtOf(const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    return dt;
}

typedef MSABI void (*Step)(uint64_t, float, uint32_t);

}  // namespace

int main(int argc, char** argv) {
    // job count / inline flag pairs: the solver's prepare job 0x1072020 and iteration 0x1f18430, the collider jobs of
    // 0x1080290 and 0x1080640, 0x1080800 and the collision iterations 0x107c670
    held::Call step{"sim_step",
                    {{0x4ef09b8, 0x4ef09bc}, {0x4ef09c8, 0x4ef09cc}, {0x4ef09d4, 0x4ef09d8},
                     {0x4ef09dc, 0x4ef09e0}, {0x4ef09e4, 0x4ef09e8}, {0x4ef09f0, 0x4ef09f4}},
                    [](const ts::Regs& r) {
                        *(uint64_t*)(gd::g_exe.base + kQpcSlot) = (uint64_t)&qpcZero;
                        useTls(reinterpret_cast<uint64_t>(gd::g_tls_block));
                        std::printf("step: simulator %#lx dt %g last slice %u\n", (unsigned long)r.rcx, dtOf(r),
                                    (uint32_t)r.r8);
                    },
                    [](const ts::Regs& r) { ((Step)(gd::g_exe.base + 0x1080ae0))(r.rcx, dtOf(r), (uint32_t)r.r8); },
                    [](const ts::Regs& r) { tse::physics::simulatorStep(r.rcx, dtOf(r), (uint32_t)r.r8); }};
    return held::heldStepMain(argc, argv, step);
}
