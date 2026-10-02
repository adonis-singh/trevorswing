// The rage simulator step 0x1080ae0 (tse::physics::simulatorStep, src/physics/simulator) against GTA on a held step
// (held_step.h): engine/tools/gta_ragdoll_session.py holds the step (ragdoll.spec sim_step) at its entry and its return.
// Both runs read the game's QueryPerformanceCounter values of the step (ragdoll.spec step_counter and step_timer,
// <dir>/run).
//   tse_simulator_replay <dir> [--missing out] [--trace out] [--serial out] [--poison seed]
#include "body_residue.h"
#include "../src/core/lifted/teb.h"
#include "../src/physics/simulator/simulator.h"

uint32_t liftTimeGetTime() { return 0; }

namespace {

constexpr uint64_t kQpcSlot = 0x512162c;

MSABI int qpc(uint64_t* counter) {
    *counter = held::counter();
    return 1;
}

struct RecordedTimer : tse::timer::TimerHost {
    uint64_t counter() override { return held::counter(); }
};

float dtOf(const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    return dt;
}

// the player's ragdoll body: [[[[img+0x434a958] +8] +0x30] +0x68] +0x190
held::Residue stepResidue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs&) {
    return bodyResidue(q, q(q(q(q(q(held::g_live + 0x434a958) + 8) + 0x30) + 0x68) + 0x190));
}

}  // namespace

int main(int argc, char** argv) {
    // job count / inline flag pairs: the solver's prepare job 0x1072020 and iteration 0x1f18430, the collider jobs of
    // 0x1080290 and 0x1080640, 0x1080800 and the collision iterations 0x107c670
    held::Call step{"sim_step",
                    {{0x4ef09b8, 0x4ef09bc}, {0x4ef09c8, 0x4ef09cc}, {0x4ef09d4, 0x4ef09d8},
                     {0x4ef09dc, 0x4ef09e0}, {0x4ef09e4, 0x4ef09e8}, {0x4ef09f0, 0x4ef09f4}},
                    [](const ts::Regs& r) {
                        *(uint64_t*)(gd::g_exe.base + kQpcSlot) = (uint64_t)&qpc;
                        useTls(held::g_tlsBlock);
                        std::printf("step: simulator %#lx dt %g last slice %u\n", (unsigned long)r.rcx, dtOf(r),
                                    (uint32_t)r.r8);
                    },
                    0x1080ae0,
                    [](const ts::Regs& r) {
                        RecordedTimer timer;
                        tse::physics::simulatorStep(r.rsp, r.rcx, dtOf(r), (uint32_t)r.r8, timer);
                    },
                    {},
                    "step_counter",
                    stepResidue,
                    {},
                    "step_timer"};
    return held::heldStepMain(argc, argv, step);
}
