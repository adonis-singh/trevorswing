// rage phSimulator step (docs/re-gta/ragdoll.md, "The simulator step"), translated whole by engine/tools/lift.py
// into 1080ae0.inc: collider jobs, manifold refresh, contact solver, collision iterations. It works on GTA-layout
// simulator memory: the translated functions read and write it at GTA's offsets.
#pragma once

#include <cstdint>

namespace tse::physics {

// Windows TEB stand-in for gs: the translation reads gs:[0x58], the TLS array (its slots' +0x634 init epochs make
// the function-local statics count as initialised).
extern const uint8_t* gTeb;

// 0x1080ae0(simulator, dt, last slice). The serial path: the job counts (u32) must be 0 and the inline flags (u8,
// count +4) 1 at 0x4ef09b8, 0x4ef09c8, 0x4ef09d4, 0x4ef09dc, 0x4ef09e4 and 0x4ef09f0, so every job runs on the
// calling thread and nothing is queued (the enqueue 0x141e70 traps). Locks and the QueryPerformanceCounter
// wrappers are cut (one thread; the timer reads give 0).
void simulatorStep(uint64_t simulator, float dt, uint32_t lastSlice);

}  // namespace tse::physics
