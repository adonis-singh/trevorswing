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
// Jolt defaults, calibrated against GTA's own collision with a ragdolled ped thrown at a parked Mule at 20 m/s
// (gta/harness/impulse_cal.py, sessions cal5-cal11, docs/cross-game.md): native peak 0.73-1.02 m/s (mean 0.93),
// 0.17-0.21 rad/s. Gain 9 at half the lever arm: peak 0.70 and 1.20 m/s (mean 0.95), 0.18 and 0.27 rad/s. The
// rule's runs spread by the frame phase at which the flight meets the vehicle, about +-25%.
inline constexpr float kImpulseGain = 9.0f;
inline constexpr float kImpulseLever = 0.5f;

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
    float gain = kImpulseGain, back = 0, lever = kImpulseLever;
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
