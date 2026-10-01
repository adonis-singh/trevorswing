// GTA's vehicle AI, translated from GTA5_Enhanced by engine/tools/lift.py (engine/src/traffic/lifted.cpp). Docs:
// docs/re-gta/traffic.md.
#pragma once
#include <cstdint>

namespace tse::traffic {

// Task pool allocation 0x1392b0(pool, size): 16-byte aligned blocks of size bytes. Set by the program.
using AllocFn = uint64_t (*)(uint64_t size);
extern AllocFn gAlloc;

// The game thread's CRT rand() state (ucrtbase: x * 214013 + 2531011), read by rand (import slot 0x512292c).
extern uint32_t gRandSeed;

// Fake TEB the translations use for gs operands (+0x58 TLS array). Set by the program.
extern uint8_t gTeb[0x60];

// 0xdd2140: per-frame vehicle AI update (vehicle, rdx of the ProcessControl call: low byte 1 for a full update,
// dt), translated along the traced paths (engine/tools/traffic/lift_ai.sh). Full updates run the intelligence
// (vf 0x38 0xf68200, cars; 0xf75b50 types 8/9): scanners and the task tree, whose deferred work goes to the four
// AI queues.
void VehicleAIStep(uint64_t vehicle, uint64_t rdx, float dt);
// 0xf7a350: drains the AI queues serially, once per frame after every vehicle's step (world control pass).
void DeferredDrain();

}  // namespace tse::traffic
