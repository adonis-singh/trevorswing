// STAND-IN ped physics: the engine's player ped until GTA's ped physics and locomotion are ported (gta-re,
// docs/re-gta/locomotion.md). NOT GTA code. The traversal host sets the ped's velocity and GTA collides it; here a
// velocity step is collided with LOS probes: walls stop the horizontal motion at the ped radius, the ground holds
// the feet (1 m below the origin, as GTA's ped origin), and gravity applies while GTA would own the ped.
#pragma once
#include "engine_world.h"

namespace tse {

struct StandInPed {
    static constexpr float kOriginHeight = 1.0f, kRadius = 0.35f, kGravity = 9.8f;
    Vec3 pos{}, vel{};  // GTA space; pos is the ped origin
    float heading = 0;  // GTA degrees
    bool grounded = false;

    // Moves by vel * dt with collision; gravity when `gravity`.
    void step(const EngineWorld& w, float dt, bool gravity);
    // Height of the origin above the ground below it (large when there is none within 500 m).
    float heightAboveGround(const EngineWorld& w) const;
};

}  // namespace tse
