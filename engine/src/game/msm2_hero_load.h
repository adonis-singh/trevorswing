// The hero's Actor asset (BODY) loaded through MSM2's asset system on the parked program (Msm2Program): acquired from
// the Actor asset manager by path, then the engine frame's asset steps until the record and its references are loaded
// (SoundBank references excepted: they need the Wwise sound engine, which the Game does not start).
#pragma once
#include <cstdint>

namespace tse {
class Msm2Program;
enum class Msm2Hero {Peter,Miles};
// Returns the loaded Actor asset record (module memory); throws when the load fails or does not finish.
uint64_t Msm2LoadHeroBody(Msm2Program&,Msm2Hero);
// A native Actor from the loaded record, as MSM2's spawners make one (e.g. 3827e9): BuildCreation 28a7060, the identity
// transform 52f7e20 through SetCreationTransform 28a8c00, EntityManager acquire 2ce5240 (c0bd340), lookup 28a8970,
// create 28a53d0 (scene node, components) and activate 28a4120. Returns the Actor (module memory).
uint64_t Msm2CreateHeroActor(Msm2Program&,uint64_t bodyRecord);
}  // namespace tse
