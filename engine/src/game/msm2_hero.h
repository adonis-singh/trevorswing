// The hero's Actor asset (BODY) in MSM2's asset system on the parked program (Msm2Program). The shipped game requests it
// in its third engine frame, as a reference of the global configs its asset step resolves (2af6884 295ea30 ->
// 2960a78 -> 295faba -> 29d8770 -> 2964f50; native recording dev/standalone-order1): the Game's engine frames do the
// same, and the Game looks the record up by its path. SoundBank references need the Wwise sound engine, which the
// Game does not start.
#pragma once
#include <cstdint>
#include <functional>

namespace tse {
class Msm2Program;
enum class Msm2Hero {Peter,Miles};
// The BODY's record in the Actor asset manager (28a7760 by the path's AssetId), 0 while nothing has requested it.
uint64_t Msm2HeroBodyRecord(Msm2Program&,Msm2Hero);
// True once the record and its references are loaded (SoundBanks excepted); prints the reference states when they
// change; throws when the load failed.
bool Msm2HeroBodyLoaded(Msm2Program&,uint64_t record);
// A native Actor from the loaded record, as MSM2's spawners make one (e.g. 3827e9): BuildCreation 28a7060, the identity
// transform 52f7e20 through SetCreationTransform 28a8c00, EntityManager acquire 2ce5240 (c0bd340), lookup 28a8970,
// create 28a53d0 (scene node, components) and activate 28a4120. Returns the Actor (module memory).
uint64_t Msm2CreateHeroActor(Msm2Program&,uint64_t bodyRecord);
// The runner's engine frames (Msm2EngineFrame, after game init and the runner's post-init) until the hero BODY and
// its references are loaded, then the hero Actor (Msm2CreateHeroActor). beforeFrame(frame) runs before each frame;
// frame counts the frames run. Throws when the application quits or the BODY is not loaded within 180 s of frames.
uint64_t Msm2FramesToHeroActor(Msm2Program&,Msm2Hero,const std::function<void(long)>& beforeFrame,long& frame);
// One line per engine frame on the hero Actor after that frame.
void Msm2ReportHeroActor(Msm2Program&,uint64_t actor,long frame);
}  // namespace tse
