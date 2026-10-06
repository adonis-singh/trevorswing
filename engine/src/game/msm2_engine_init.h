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
// The movie player 9f16e80 (Bink, not translated; decision 2026-10-06: the boot movie and the title screen are skipped)
// plays nothing: its open 2b69d50 gives no slot (0xffff, its own failure value at 2b6a253) and its stream status
// 2b69250 of that slot is 3, past playing. The movie sequencer 15273d0 then ends the movie as for a slot that is gone
// (states 5 -> 6 -> 7, 2b6bd20 and the other player calls return at once for 0xffff): the boot movie
// movies/BootSequence/BootSequence_PC_4k.movie is over in its first frames.
void Msm2SkipMovies(Msm2Program&);
// The application's game mode (app+0x900: 0 Boot, 1 DebugFrontend, 2 Lobby, 3 Loading, 4 Gameplay,
// 5 FullscreenMovie; the RTTI names of the mode objects registered by 375870).
int32_t Msm2GameMode(Msm2Program&);
// The title screen's Continue (the frontend handler d1a990..d1aa8f, Coherent UI left out): once the lobby world runs
// in Gameplay mode and the save system has finished the lobby's slot scan, the only present slot (1614d70 == 1;
// 1614d30, as the menu picks it at d1b9ae) is loaded with SaveSystemGame::LoadSlot 16154f0(save, &slot, 0, &-1, 0x80,
// -1). False while not yet possible; throws on what the menu would handle otherwise (no slot, several slots, a
// language reload).
bool Msm2Continue(Msm2Program&);
}  // namespace tse
