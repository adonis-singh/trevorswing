// CWanted (docs/re-gta/wanted.md), translated by engine/tools/ambient/lift_wanted.sh into lifted/12c8eb0.inc along
// the instructions tse_wanted_step_replay --trace saw execute (data/recordings/gta/wanted_*); any other path stops
// in liftUnreached. It works on GTA-layout memory: the CWanted, its ped and the globals at GTA's offsets.
#pragma once

#include <cstdint>

namespace tse::ambient {

// Each entry takes the game's argument registers and runs at entry rsp `rsp` (the return address slot) on a stack
// the caller owns, which holds the stack arguments. gs is core/lifted/teb.h: useTls first.

// 0x12c8eb0: CWanted::Update(wanted, pos, vehicle, local).
void cwantedUpdate(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9);
// 0x12c89f0(wanted, pos, a, b): the level from the points.
void cwantedLevelFromPoints(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9);
// 0x12cb8e0(wanted, cop, pos, old level; a, seen by cop): the player reported at pos.
void cwantedSpotted(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9);
// 0x12be1b0(wanted, pos, level, delay ms; reason, -, team): the set below unless the level is already reached.
void cwantedRaiseLevel(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9);
// 0x12cca70(wanted, pos, level, delay ms; reason, -, team): sets the level now or after the delay.
void cwantedSetLevel(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9);
// 0x12cc6b0(wanted, crime, pos, third points; -, points, victim, team): a crime at pos.
void cwantedReportCrime(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9);

}  // namespace tse::ambient
