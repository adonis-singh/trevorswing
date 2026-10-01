// HeroStateAirDiveLocal motion batch 0x12bd6e0 (MSM2 v1.131.0.0): the swing-fail dive's velocity blends from
// the entry to the exit velocity over the first 0.33 of the exit time.
#pragma once
#include "msm2/abilities_dive.h"

namespace msm2::airdive {

// dt: the batch dt; dtScale: driver +0x18; animTime: 0x28cc750([cache+0x50], 0). Returns the displacement the
// batch sends with the actor's forward in the move message 0x119f930.
Vec3 Motion(const abilities::AirDiveLocal& d, float dt, float dtScale, float animTime);

}  // namespace msm2::airdive
