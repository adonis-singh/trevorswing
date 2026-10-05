// MSM2's engine-init subsystems the Game runs itself, in engine init 2a6b420's order, on the parked program
// (Msm2Program): each subsystem's own initialiser is the translated function. 2a6b420 itself is never called; the
// steps it has that the Game leaves out are listed, with their evidence, in msm2_engine_init.cpp and
// docs/log/claude-standalone.md.
#pragma once

namespace tse {
class Msm2Program;
// Returns false where 2a6b420 returns false (a subsystem initialiser failed), after the same failure calls.
bool Msm2EngineInit(Msm2Program&);
}  // namespace tse
