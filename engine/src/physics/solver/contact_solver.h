// rage contact solver (docs/re-gta/ragdoll.md, the simulator step's phase 3), translated whole by engine/tools/lift.py
// into 1f164c0.inc. It works on GTA-layout simulator memory: the translated functions read and write it at GTA's
// offsets.
#pragma once

#include <cstdint>

namespace tse::physics {

// Windows TEB stand-in for gs: the translation reads gs:[0x58], the TLS array (its slots' +0x634 init epochs make
// the function-local statics count as initialised).
extern const uint8_t* gTeb;

// 0x1f164c0(solver = [simulator +0x10], manifolds = [simulator +0x40], dt). The serial path: the job counts
// [0x4ef09b8] and [0x4ef09c8] must be 0 and the inline flags [0x4ef09bc] and [0x4ef09cc] 1, so the prepare job
// 0x1072020 and the iteration run on the calling thread and nothing is queued (the enqueue 0x141e70 traps).
void contactSolve(uint64_t solver, uint64_t manifolds, float dt);

}  // namespace tse::physics
