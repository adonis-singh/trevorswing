// The ragdoll switch 0x1b44430(ped) against GTA on a held call (held_step.h): engine/tools/gta_ragdoll_session.py
// holds it (ragdoll.spec rag_switch) inside SET_PED_TO_RAGDOLL and at its return. timeGetTime reads 0 in both runs;
// the CRT's WakeAllConditionVariable (thread-safe static init) wakes nobody, the replay runs one thread.
// No translation yet: --trace gives the executed instructions for lift.py --executed.
//   tse_ragswitch_replay <dir> [--missing out] [--trace out]
#include "held_step.h"

namespace {

constexpr uint64_t kTimeGetTimeSlot = 0x5121f0c;
// .data pointer the CRT resolves at startup; _Init_thread_notify 0x241a6e8 calls it
constexpr uint64_t kWakeAllConditionVariable = 0x2e97510;

MSABI uint32_t timeZero() { return 0; }
MSABI void wakeNobody(void*) {}

typedef MSABI void (*Switch)(uint64_t);

}  // namespace

int main(int argc, char** argv) {
    held::Call ragSwitch{"rag_switch",
                         {},
                         [](const ts::Regs& r) {
                             *(uint64_t*)(gd::g_exe.base + kTimeGetTimeSlot) = (uint64_t)&timeZero;
                             std::printf("switch: ped %#lx\n", (unsigned long)r.rcx);
                         },
                         [](const ts::Regs& r) { ((Switch)(gd::g_exe.base + 0x1b44430))(r.rcx); },
                         {},
                         [] { *(uint64_t*)(gd::g_exe.base + kWakeAllConditionVariable) = (uint64_t)&wakeNobody; }};
    return held::heldStepMain(argc, argv, ragSwitch);
}
