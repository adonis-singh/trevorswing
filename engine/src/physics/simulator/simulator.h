// rage phSimulator step (docs/re-gta/ragdoll.md, "The simulator step") and the ragdoll switch, translated by
// engine/tools/lift.py into 1080ae0.inc along the instructions tse_simulator_replay and tse_ragswitch_replay --trace
// saw execute (data/recordings/gta/rag_step/trace.txt, rag_switch/trace.txt): collider jobs, manifold refresh,
// contact solver, collision iterations; any other path stops in liftUnreached. It works on GTA-layout
// simulator memory: the translated functions read and write it at GTA's offsets.
#pragma once

#include <cstdint>

#include "tse/gta_timer.h"

namespace tse::physics {

// 0x1080ae0(simulator, dt, last slice) at entry rsp `rsp` (the return address slot) on a stack the caller owns: the
// step copies stack memory it has not written into the simulator's (the w lanes of local matrices). gs is core/lifted/teb.h: useTls first (the block's +0x634 init epoch makes
// the function-local statics count as initialised). The serial path: the job counts (u32) must be 0 and the inline flags (u8,
// count +4) 1 at 0x4ef09b8, 0x4ef09c8, 0x4ef09d4, 0x4ef09dc, 0x4ef09e4 and 0x4ef09f0, so every job runs on the
// calling thread and nothing is queued (the enqueue 0x141e70 traps). Locks are cut (one thread); the
// QueryPerformanceCounter reads of 0x12c8a0 (the step's profile timers) are timer.counter().
void simulatorStep(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, timer::TimerHost& timer);

// 0x1ec8f30(level), the existing dirty level update used inside the solver and after its slice by 1080dd0.
void flushLevel(uint64_t rsp, uint64_t level);

// 0x1b44430(ped), the switch of ped +0x30 to the ragdoll instance (docs/re-gta/ragdoll.md), at entry rsp `rsp` as
// above. rand is crtRand, timeGetTime the program's liftTimeGetTime and WakeAllConditionVariable (thread-safe static
// init) wakes nobody. The Euphoria functions both call are src/euphoria's (engine/tools/euphoria/nm_exports.txt).
void ragdollSwitch(uint64_t rsp, uint64_t ped);

}  // namespace tse::physics
