// The ragdoll switch 0x1b44430(ped) against GTA on a held call (held_step.h): engine/tools/gta_ragdoll_session.py
// holds it (ragdoll.spec rag_switch) inside SET_PED_TO_RAGDOLL and at its return. timeGetTime (the NM agent's
// random seed, 0x2120eeb) reads the game's values (ragdoll.spec switch_time) and WaitForSingleObject returns 0 in both
// runs; the CRT's WakeAllConditionVariable (thread-safe static init) wakes nobody, the replay runs one thread. rand
// (0x116dcd8) draws from the game thread's seed (ragdoll.spec crt).
//   tse_ragswitch_replay <dir> [--missing out] [--trace out] [--serial out] [--poison seed]
#include "held_step.h"
#include "../src/core/lifted/teb.h"
#include "../src/physics/simulator/simulator.h"

uint32_t liftTimeGetTime() { return held::timeRead(); }

namespace {

constexpr uint64_t kTimeGetTimeSlot = 0x5121f0c;
// the poll 0x137f20 of the buffer handoff 0x22de2f0, which ignores its result
constexpr uint64_t kWaitForSingleObjectSlot = 0x5121784;
// .data pointer the CRT resolves at startup; _Init_thread_notify 0x241a6e8 calls it
constexpr uint64_t kWakeAllConditionVariable = 0x2e97510;

MSABI uint32_t timeFromGame() { return held::timeRead(); }
MSABI uint32_t signaled(void*, uint32_t) { return 0; }
MSABI void wakeNobody(void*) {}

// Joint 18 of the articulated body the switch builds ([[[ped +0x30] +0x68] +0x190] +0xc8 + 8*18, ragdoll.md): the w
// lanes of its rows that 0x1ca5850 copies from its stack array and 0x1cb46f0 computes from those. They come from stack
// bytes the original had not written (they differ between the two stack fills); the translation's CRT math leaves
// other bytes there.
held::Residue joint18Residue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs& r) {
    const uint64_t joint = q(q(q(q(r.rcx + 0x30) + 0x68) + 0x190) + 0xc8 + 8 * 18);
    held::Residue words;
    for (uint64_t off : {0x11c, 0x15c, 0x16c}) words.push_back({joint + off, "joint 18, 0x1ca5850 stack array"});
    for (uint64_t off : {0x1fc, 0x20c, 0x21c, 0x25c, 0x26c, 0x27c, 0x3bc, 0x3fc, 0x40c})
        words.push_back({joint + off, "joint 18, 0x1cb46f0 from the stack array rows"});
    return words;
}

}  // namespace

int main(int argc, char** argv) {
    held::Call ragSwitch{"rag_switch",
                         {},
                         [](const ts::Regs& r) {
                             *(uint64_t*)(gd::g_exe.base + kTimeGetTimeSlot) = (uint64_t)&timeFromGame;
                             *(uint64_t*)(gd::g_exe.base + kWaitForSingleObjectSlot) = (uint64_t)&signaled;
                             useTls(held::g_tlsBlock);
                             std::printf("switch: ped %#lx\n", (unsigned long)r.rcx);
                         },
                         0x1b44430,
                         [](const ts::Regs& r) { tse::physics::ragdollSwitch(r.rsp, r.rcx); },
                         [] { *(uint64_t*)(gd::g_exe.base + kWakeAllConditionVariable) = (uint64_t)&wakeNobody; },
                         nullptr,
                         joint18Residue,
                         {},
                         nullptr,
                         true,
                         true,
                         "switch_time"};
    return held::heldStepMain(argc, argv, ragSwitch);
}
