// MSM2's engine-init phase (application vf1 373cb0: engine init 2a6b420's subsystems, then the application's game
// init) run by the Game itself, in that order, on the parked program (Msm2Program): each subsystem's own initialiser is
// the translated function. 2a6b420 itself is never called; the steps the Game leaves out are listed, with their
// evidence, in msm2_engine_init.cpp and docs/log/claude-standalone.md.
#pragma once
#include <cstdint>
#include <functional>

namespace tse {
class Msm2Program;
// Called after each of the Game's engine-init calls of a module function with its rva and first argument (the engine-init
// oracle, engine/src/msm2/engine_init_oracle.cpp).
using Msm2StepObserver=std::function<void(uint32_t rva,uint64_t rcx)>;
// Returns false where the phase fails (a subsystem initialiser failed), after the same failure calls.
// Msm2EngineInit: 35070e0 through 2af6060 (engine init 2a6b420's subsystems and 2af6060's tail).
bool Msm2EngineInit(Msm2Program&,const Msm2StepObserver& observer={});
// Msm2GameInit: the rest of 35070e0 (the application's game init, vf e8 374b30 ...) and 373cb0's tail.
bool Msm2GameInit(Msm2Program&);
// The NxApp runner 322dfa0 after the engine-init phase returned (322e9d2..322ea7e): with rendering, each user's
// input stack gets the runner's context c1de6e0 and its three bindings and 29e0590's entry.
void Msm2RunnerPostInit(Msm2Program&);
// One pass of the runner's frame loop 2af6590: the engine frame 2af6620(app), 3073a80 and the loop's exit test.
// False when the loop would end (the application asked to quit).
bool Msm2EngineFrame(Msm2Program&);
}  // namespace tse
