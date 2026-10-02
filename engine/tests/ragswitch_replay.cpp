// The ragdoll switch 0x1b44430(ped) against GTA on a held call (held_step.h): engine/tools/gta_ragdoll_session.py
// holds it (ragdoll.spec rag_switch) inside SET_PED_TO_RAGDOLL and at its return. timeGetTime reads 0 and
// WaitForSingleObject returns 0 in both runs; the CRT's WakeAllConditionVariable (thread-safe static init) wakes
// nobody, the replay runs one thread. rand (0x116dcd8) draws from the game thread's seed (ragdoll.spec crt).
//   tse_ragswitch_replay <dir> [--missing out] [--trace out] [--serial out]
#include "held_step.h"
#include "../src/core/lifted/teb.h"
#include "../src/physics/simulator/simulator.h"

uint32_t liftTimeGetTime() { return 0; }

namespace {

constexpr uint64_t kTimeGetTimeSlot = 0x5121f0c;
// the poll 0x137f20 of the buffer handoff 0x22de2f0, which ignores its result
constexpr uint64_t kWaitForSingleObjectSlot = 0x5121784;
// .data pointer the CRT resolves at startup; _Init_thread_notify 0x241a6e8 calls it
constexpr uint64_t kWakeAllConditionVariable = 0x2e97510;

MSABI uint32_t timeZero() { return 0; }
MSABI uint32_t signaled(void*, uint32_t) { return 0; }
MSABI void wakeNobody(void*) {}

}  // namespace

int main(int argc, char** argv) {
    held::Call ragSwitch{"rag_switch",
                         {},
                         [](const ts::Regs& r) {
                             *(uint64_t*)(gd::g_exe.base + kTimeGetTimeSlot) = (uint64_t)&timeZero;
                             *(uint64_t*)(gd::g_exe.base + kWaitForSingleObjectSlot) = (uint64_t)&signaled;
                             useTls(held::g_tlsBlock);
                             std::printf("switch: ped %#lx\n", (unsigned long)r.rcx);
                         },
                         0x1b44430,
                         [](const ts::Regs& r) { tse::physics::ragdollSwitch(r.rsp, r.rcx); },
                         [] { *(uint64_t*)(gd::g_exe.base + kWakeAllConditionVariable) = (uint64_t)&wakeNobody; },
                         nullptr,
                         {},
                         0,
                         {},
                         nullptr,
                         true};
    return held::heldStepMain(argc, argv, ragSwitch);
}
