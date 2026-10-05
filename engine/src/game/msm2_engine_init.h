// MSM2's engine-init phase (application vf1 373cb0: engine init 2a6b420's subsystems, then the application's game
// init) run by the Game itself, in that order, on the parked program (Msm2Program): each subsystem's own initialiser is
// the translated function. 2a6b420 itself is never called; the steps the Game leaves out are listed, with their
// evidence, in msm2_engine_init.cpp and docs/log/claude-standalone.md.
#pragma once

namespace tse {
class Msm2Program;
// Returns false where the phase fails (a subsystem initialiser failed), after the same failure calls.
// Msm2EngineInit: 35070e0 through 2af6060 (engine init 2a6b420's subsystems and 2af6060's tail).
bool Msm2EngineInit(Msm2Program&);
// Msm2GameInit: the rest of 35070e0 (the application's game init, vf e8 374b30 ...) and 373cb0's tail.
bool Msm2GameInit(Msm2Program&);
}  // namespace tse
