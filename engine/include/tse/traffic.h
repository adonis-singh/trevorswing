// GTA's vehicle AI, translated from GTA5_Enhanced by engine/tools/lift.py (engine/src/traffic/lifted.cpp). Docs:
// docs/re-gta/traffic.md. The program sets rand's seed (crtRandSeed, core/lifted/crt.h) and the TEB (gTeb,
// core/lifted/teb.h) and defines the runtime's G, liftCode, liftUnreached and liftBadTarget (core/lifted/runtime.h).
#pragma once
#include <cstdint>

namespace tse::traffic {

// Task pool allocation 0x1392b0(pool, size): 16-byte aligned blocks of size bytes. Set by the program.
using AllocFn = uint64_t (*)(uint64_t size);
extern AllocFn gAlloc;

// All run on the caller's stack: rsp is the entry stack pointer (the return address slot), as for the vehicle
// translations (tse/vehicle.h); GTA's code stores stack addresses into heap objects (regd add 0x33f90).
// 0xdd2140: per-frame vehicle AI update (vehicle, rdx of the ProcessControl call: low byte 1 for a full update,
// dt), translated along the traced paths (engine/tools/traffic/lift_ai.sh). Full updates run the intelligence
// (vf 0x38 0xf68200, cars; 0xf75b50 types 8/9): scanners and the task tree, whose deferred work goes to the four
// AI queues.
void VehicleAIStep(uint64_t rsp, uint64_t vehicle, uint64_t rdx, float dt);
// 0xf7a350: drains the AI queues serially, once per frame after every vehicle's step (world control pass).
void DeferredDrain(uint64_t rsp);
// 0xf03890: vehicle population process, once per frame. Its population job 0xf02a30 runs on the calling thread when
// it is enqueued (0x141f70); the game waits for it later in the frame (0xf03510, world control pass).
void VehiclePopulation(uint64_t rsp);
// 0xd6a9d0: ped population process, once per frame.
void PedPopulation(uint64_t rsp);

}  // namespace tse::traffic
