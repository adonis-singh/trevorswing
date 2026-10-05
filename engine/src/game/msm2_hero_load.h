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
}  // namespace tse
