// The ragdoll switch 0x1b44430(ped) against GTA on a held call (held_step.h): engine/tools/gta_ragdoll_session.py
// holds it (ragdoll.spec rag_switch) inside SET_PED_TO_RAGDOLL and at its return. timeGetTime (the NM agent's
// random seed, 0x2120eeb) reads the game's values (ragdoll.spec switch_time) and WaitForSingleObject returns 0 in both
// runs; the CRT's WakeAllConditionVariable (thread-safe static init) wakes nobody, the replay runs one thread. rand
// (0x116dcd8) draws from the game thread's seed (ragdoll.spec crt).
//   tse_ragswitch_replay <dir> [--missing out] [--trace out] [--serial out] [--poison seed]
#include "body_residue.h"
#include "physics_fixture.h"
#include "tse/vehicle_boot.h"
#include "../src/core/lifted/teb.h"
#include "tse/physics_simulator.h"

uint32_t liftTimeGetTime() { return held::timeRead(); }

namespace {

constexpr uint64_t kTimeGetTimeSlot = 0x5121f0c;
// the poll 0x137f20 of the buffer handoff 0x22de2f0, which ignores its result
constexpr uint64_t kWaitForSingleObjectSlot = 0x5121784;

MSABI uint32_t timeFromGame() { return held::timeRead(); }
MSABI uint32_t signaled(void*, uint32_t) { return 0; }

struct RecordedTimer final : tse::timer::TimerHost {
    uint64_t counter() final { return held::counter(); }
};

// the articulated body the switch builds: [[[ped +0x30] +0x68] +0x190]
held::Residue switchResidue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs& r) {
    return bodyResidue(q, q(q(q(r.rcx + 0x30) + 0x68) + 0x190));
}

}  // namespace

int main(int argc, char** argv) {
    PhysicsFixture fixture(tse::veh::runVehicleTask);
    tse::traffic::TrafficServiceScope services(fixture);
    held::Call ragSwitch{"rag_switch",
                         {},
                         [](const ts::Regs& r) {
                             *(uint64_t*)(gd::g_exe.base + kTimeGetTimeSlot) = (uint64_t)&timeFromGame;
                             *(uint64_t*)(gd::g_exe.base + kWaitForSingleObjectSlot) = (uint64_t)&signaled;
                             useTls(held::g_tlsBlock);
                             std::printf("switch: ped %#lx\n", (unsigned long)r.rcx);
                         },
                         0x1b44430,
                         [](const ts::Regs& r) {
                             LiftCpu cpu;
                             std::memcpy(cpu.g,&r.rax,sizeof cpu.g);std::memcpy(cpu.x,r.xmm,sizeof cpu.x);
                             RecordedTimer timer;
                             tse::physics::runSimulatorPhysics(cpu,G(0x1b44430),reinterpret_cast<uint64_t>(gd::g_teb),&timer);
                         },
                         held::placeWakeNobody,
                         nullptr,
                         switchResidue,
                         {},
                         nullptr,
                         true,
                         true,
                         "switch_time"};
    return held::heldStepMain(argc, argv, ragSwitch);
}
