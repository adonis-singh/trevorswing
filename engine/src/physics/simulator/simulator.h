// rage phSimulator step (docs/re-gta/ragdoll.md, "The simulator step"), translated by engine/tools/lift.py into
// 1080ae0.inc along the instructions tse_simulator_replay --trace saw execute: collider jobs, manifold refresh,
// contact solver, collision iterations; any other path stops in liftUnreached. It works on GTA-layout
// simulator memory: the translated functions read and write it at GTA's offsets.
#pragma once

#include <cstdint>

namespace tse::physics {

// 0x1080ae0(simulator, dt, last slice) at entry rsp `rsp` (the return address slot) on a stack the caller owns: the
// step copies stack memory it has not written into the simulator's (the w lanes of local matrices). gs is core/lifted/teb.h: useTls first (the block's +0x634 init epoch makes
// the function-local statics count as initialised). The serial path: the job counts (u32) must be 0 and the inline flags (u8,
// count +4) 1 at 0x4ef09b8, 0x4ef09c8, 0x4ef09d4, 0x4ef09dc, 0x4ef09e4 and 0x4ef09f0, so every job runs on the
// calling thread and nothing is queued (the enqueue 0x141e70 traps). Locks and the QueryPerformanceCounter
// wrappers are cut (one thread; the timer reads give 0).
void simulatorStep(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice);

}  // namespace tse::physics
