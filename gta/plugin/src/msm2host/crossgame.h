// Cross-game contact rules (docs/cross-game.md) that need host code.
//
// GTA's physics does not pass momentum from the velocity-driven traversal ped to a vehicle it hits (measured:
// the ped stops, the car stays at rest). So on the first frame of an impact, the ped's momentum along the velocity
// it lost, kHeroMass * (velocity set last frame . lost direction), goes to the vehicle it touches as a GTA physics
// impulse at the ped's position (times kImpulseGain, shaped below), once per contact episode; GTA's vehicle
// physics does the rest. Peds (GTA ragdolls them itself), attachments, shocking events and the wanted level need
// no host code.
#pragma once
#include <vector>

#include "coords.h"

namespace msm2host {

inline constexpr float kHeroMass = 80.0f;  // kg; chosen, GTA exposes no ped mass
// Gain on APPLY_FORCE_TO_ENTITY's impulse (kg m/s in free fall, gta/NOTES.md; a parked vehicle's tyres absorb
// most of it) so a traversal impact displaces a vehicle as much as GTA's own collision with a ragdolled ped
// thrown the same way. Parked Mule at 20 m/s, peak speed / displacement: native 0.55-0.65 m/s / 0.014-0.016 m;
// gain 1 -> 0.020 / 0.004, 4 -> 0.062 / 0.017, 12 -> 1.71 / 0.074, 30 -> 2.05 / 0.135 (sessions cross7-cross10).
inline constexpr float kImpulseGain = 4.0f;

class CrossGame {
public:
    // One traversal frame, GTA space: `cmdPrev` the velocity the host set last frame, `obs` the ped's velocity
    // after GTA's collision this frame, `vehicles` the vehicles near the ped.
    void tick(int ped, GVec cmdPrev, GVec obs, const std::vector<int>& vehicles);
    // Every host frame, traversal active or not: applies the jolt's impulses that are due.
    void frame();
    void reset() { episode_ = 0; }

    // Jolt shape: impulse gain * J, split over the impact frame and the next, then -back * gain * J `delay` frames
    // after the impact frame at the same point;
    // the point is the ped's position in the vehicle frame times `lever` (0 = the vehicle origin).
    float gain = kImpulseGain, back = 0, lever = 1;
    int delay = 0;

    int impulses = 0;
    int lastVehicle = 0;
    GVec lastImpulse{};
    GVec lastOffset{};  // ped position in the vehicle frame at the impulse (before `lever`)

private:
    struct Kick {
        int vehicle;
        GVec impulse, offset;
        int in;  // frame() calls to skip; frame() runs at the start of the host frame after the impact
    };
    std::vector<Kick> kicks_;
    static void apply(const Kick& k);
    int episode_ = 0, episodeGap_ = 0;  // vehicle of the current contact episode (already got its impulse)
};

}  // namespace msm2host
