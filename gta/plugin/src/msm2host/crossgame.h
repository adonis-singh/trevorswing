// Cross-game contact rules (docs/cross-game.md) that need host code.
//
// GTA's physics does not pass momentum from the velocity-driven traversal ped to a vehicle it hits (measured:
// the ped stops, the car stays at rest). So the momentum the ped loses to GTA's collisions,
// kHeroMass * (velocity set last frame - velocity after collision), summed over the frames up to the touch
// GTA reports, goes to the touched vehicle as a GTA physics impulse at the ped's position (times
// kImpulseGain); GTA's vehicle physics does the rest. Peds (GTA ragdolls them itself),
// attachments, shocking events and the wanted level need no host code.
#pragma once
#include <vector>

#include "coords.h"

namespace msm2host {

inline constexpr float kHeroMass = 80.0f;  // kg; chosen, GTA exposes no ped mass
// APPLY_FORCE_TO_ENTITY's impulse moves a vehicle 1/30 as much as GTA's own collision with a ragdolled ped of
// the same momentum (Mule at 20 m/s, peak 0.020 vs 0.60 m/s, session cross7-20260930-205222); the gain makes
// the traversal ped's impact match GTA's.
inline constexpr float kImpulseGain = 30.0f;

class CrossGame {
public:
    // One traversal frame, GTA space: `cmdPrev` the velocity the host set last frame, `obs` the ped's velocity
    // after GTA's collision this frame, `vehicles` the vehicles near the ped.
    void tick(int ped, GVec cmdPrev, GVec obs, const std::vector<int>& vehicles);
    void reset() {
        pending_ = {};
        pendingAge_ = 0;
    }

    int impulses = 0;
    int lastVehicle = 0;
    GVec lastImpulse{};

private:
    GVec pending_{};  // momentum lost to collisions, not yet handed to a vehicle
    int pendingAge_ = 0;
};

}  // namespace msm2host
