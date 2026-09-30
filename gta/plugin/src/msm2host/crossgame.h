// Cross-game contact rules (docs/cross-game.md) that need host code.
//
// GTA's physics does not pass momentum from the velocity-driven traversal ped to a vehicle it hits (measured:
// the ped stops, the car stays at rest). So at contact onset the momentum the ped lost to GTA's collision,
// kHeroMass * (velocity set last frame - velocity after collision), goes to the vehicle as a GTA physics
// impulse at the ped's position; GTA's vehicle physics does the rest. Peds (GTA ragdolls them itself),
// attachments, shocking events and the wanted level need no host code.
#pragma once
#include <vector>

#include "coords.h"

namespace msm2host {

inline constexpr float kHeroMass = 80.0f;  // kg; chosen, GTA exposes no ped mass

class CrossGame {
public:
    // One traversal frame, GTA space: `cmdPrev` the velocity the host set last frame, `obs` the ped's velocity
    // after GTA's collision this frame, `vehicles` the vehicles near the ped.
    void tick(int ped, GVec cmdPrev, GVec obs, const std::vector<int>& vehicles);
    void reset() { touching_.clear(); }

    int impulses = 0;
    int lastVehicle = 0;
    GVec lastImpulse{};

private:
    std::vector<int> touching_;
};

}  // namespace msm2host
