// The hero in MSM2's own gameplay on the parked program (Msm2Program): the runner's engine frames from the boot to
// gameplay with the save the title screen's Continue loads (msm2_engine_init.h: Msm2SkipMovies, Msm2Continue), then
// the hero Actor the game spawned for it.
#pragma once
#include <cstdint>
#include <functional>

namespace tse {
class Msm2Program;
// The hero Actor: the live Actor (EntityManager's actor array [c0bec50], 0xc0 bytes each, [c0bec6c] of them, alive
// when its generation word +8 is nonzero) holding a HeroPointerCache component (ClassInfo b1f26d0, looked up as
// 0xf230a0 does without creating it). 0 while there is none; throws when there are several.
uint64_t Msm2HeroActor(Msm2Program&);
// Engine frames (Msm2EngineFrame) from the boot until the game has spawned the hero in gameplay after Continue:
// the movie player skipped, Continue issued once the lobby world runs. beforeFrame(frame) runs before each frame;
// frame counts the frames run. Returns the hero Actor; throws when the application quits or no hero comes within
// 3 minutes.
uint64_t Msm2FramesToHero(Msm2Program&,const std::function<void(long)>& beforeFrame,long& frame);
// One line on the hero Actor after an engine frame: its world position ([actor+0] -> matrix +0x30) and the game's
// frame counter c10e708.
void Msm2ReportHero(Msm2Program&,uint64_t actor,long frame);
}  // namespace tse
