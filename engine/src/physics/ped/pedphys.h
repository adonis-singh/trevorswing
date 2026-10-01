// GTA on-foot ped physics (docs/re-gta/ped-physics.md), on GTA-layout ped images: the translated functions read
// and write the ped at GTA's offsets. Translations in this directory come from engine/tools/lift.py; the
// functions below them are what a translation calls, defined by its host (the engine's ports, or a replay test's
// recorded answers).
#pragma once
#include <cstdint>

namespace tse::pedphys {

// CPed::ProcessPhysics pre-step 0x1b62070: ped matrix from heading +0x560 / pitch +0x56c, motion task desired
// angular velocity -> ped +0x310 (with a moving platform: + ped +0x4f0, heading integrated), desired velocity ->
// ped +0x300. Skipped when g_3e31acc == 2 or g_3e31b2e != 0.
void preStep(uint8_t* ped, float dt, bool calcVel, bool calcAngVel);

extern uint32_t g_3e31acc;  // .data 0x3e31acc, game mode word (2 skips ped physics; lighting reads it too)
extern uint8_t g_3e31b2e;   // .data 0x3e31b2e

// Called by the translations (addresses are GTA-layout object addresses as the machine code sees them).
uint64_t motionTask(uint64_t ped);                                        // 0x1b38e00(ped, 1): ped +0x1898
void angVel(uint64_t task, uint64_t out, uint64_t matrix, float dt);      // task vf +0x2c0, 0x18f2590
void desVel(uint64_t task, uint64_t out, uint64_t matrix, float dt);      // task vf +0x248, 0x18eff30
uint64_t platformVf398(uint64_t platform);                                // moving platform vf +0x398

}  // namespace tse::pedphys
