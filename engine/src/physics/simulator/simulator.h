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
// the function-local statics use that caller's initialized epoch). Native lock/job/wait operations require
// TrafficServiceScope. Their live counters/inline flags are retained; the service owns queue scheduling
// and completion, with no runtime reset or inline substitute. Recorded tests alone use a serial fixture.
// QueryPerformanceCounter reads of 0x12c8a0 (the step's profile timers) are timer.counter().
void simulatorStep(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, timer::TimerHost& timer);

// 0x1ec8f30(level), the existing dirty level update used inside the solver and after its slice by 1080dd0.
void flushLevel(uint64_t rsp, uint64_t level);

// 0x1b44430(ped), the switch of ped +0x30 to the ragdoll instance (docs/re-gta/ragdoll.md), at entry rsp `rsp` as
// above. rand is crtRand, timeGetTime the program's liftTimeGetTime, and WakeAllConditionVariable uses the
// required native import service. Both call the same Euphoria exports (engine/tools/euphoria/nm_exports.txt).
void ragdollSwitch(uint64_t rsp, uint64_t ped);

}  // namespace tse::physics
