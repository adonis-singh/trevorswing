// Cross-game contact rules (docs/cross-game.md) that need host code.
//
// While the traversal drives the ped it has no GTA collision (host.cpp enter): the ported mover is the only authority
// on where he goes, and it meets vehicles as entities through the host's answers (GtaWorld: GTA's shape test and the
// vehicle boxes). A vehicle the mover's body hits is pushed (MSM2's 0x3523060 -> 0x2a0aad0, GtaWorld::pushes); GTA's
// reaction to that push is a GTA physics impulse: on the first push of a contact episode the hero's momentum into the
// vehicle, kHeroMass * (velocity going into the step . the contact normal into the vehicle), goes to it at the
// hero's position (times kImpulseGain, shaped below); GTA's vehicle physics does the rest. Peds (GTA ragdolls them
// itself), attachments, shocking events and the wanted level need no host code.
#pragma once
#include <vector>

#include "coords.h"
#include "world.h"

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
    // One traversal step, GTA space: `cmdPrev` the hero's velocity going into it, `pos` his position after it,
    // `pushes` the vehicles his mover's body pushed in it.
    void tick(GVec cmdPrev, GVec pos, const std::vector<GtaWorld::Push>& pushes);
    // Every host frame, traversal active or not: applies the jolt's impulses that are due.
    void frame();
    void reset() {
        episode_ = 0;
        touching_.clear();
    }
    // The hero's melee impact (Output::strike), ours, not MSM2's (AGENTS.md "Phase 1 finishing scope": his attacks
    // "ruin and throw cars, objects ... in one hit"): every vehicle and loose object within reach of the point in front
    // of him is thrown along his facing and up, whatever its mass, and a vehicle is wrecked (engine and body health 0,
    // its body caved in at the contact, the glass of the struck face broken, the nearest door, hood or boot torn
    // off). A vehicle that was weakened before the strike (the user, 2026-10-11: an earlier kick counts) is thrown the
    // same way and explodes where it lands: an ordinary GTA explosion, the hero not exempt, no chance involved. `pos` the hero's origin, `forward` his facing, GTA space. Returns the vehicles struck.
    int strike(int hero, GVec pos, GVec forward);
    int strikes = 0;  // vehicles and objects thrown
    int explosions = 0;  // weakened vehicles that exploded at their landing
    // The web spin, ours, not MSM2's (AGENTS.md "Phase 1 finishing scope": "the same spin on people and vehicles
    // including tanks helicopters"): the entity on the hero's web rises and circles him at its grab distance, the
    // turn rate ramping up, and after kSpinTurns turns it is let go along `aim` when its path points there. A
    // vehicle is wrecked as it leaves. spinFrame runs every host frame; `hero` his position, `aim` a horizontal unit
    // vector, GTA space.
    void spinStart(int entity, GVec hero);
    void spinFrame(GVec hero, GVec aim, float dt);
    bool spinning() const { return spin_.entity != 0; }
    int spinEntity() const { return spin_.entity; }
    // The vehicle the camera looks at for a spin: the one nearest the view axis within kSpinReach metres and
    // kSpinCone of it, not the one `hero` is in; 0 without. `eye` the camera's position, `dir` its forward.
    static int aimedVehicle(int hero, GVec eye, GVec dir);
    int spins = 0;  // entities thrown from a spin
    // The vehicles the hero's body touched in the last step.
    const std::vector<int>& touching() const { return touching_; }

    // Jolt shape: impulse gain * J, split over the impact frame and the next, then -back * gain * J `delay` frames
    // after the impact frame at the same point;
    // the point is the hero's position in the vehicle frame times `lever` (0 = the vehicle origin).
    float gain = kImpulseGain, back = 0, lever = kImpulseLever;
    int delay = 0;

    int impulses = 0;
    int lastVehicle = 0;
    GVec lastImpulse{};
    GVec lastOffset{};  // hero position in the vehicle frame at the impulse (before `lever`)

private:
    struct Kick {
        int vehicle;
        GVec impulse, offset;
        int in;  // frame() calls to skip; frame() runs at the start of the host frame after the impact
    };
    std::vector<Kick> kicks_;
    struct Spin {
        int entity = 0;
        float radius = 0, angle = 0, turned = 0, time = 0, height = 0;
    } spin_;
    static void apply(const Kick& k);
    // Struck vehicles that were already weakened (strike): each explodes where it comes down.
    struct Fuse {
        int vehicle;
        int struckMs;       // GET_GAME_TIMER at the strike
        bool flew = false;  // it has left the ground since
    };
    std::vector<Fuse> fuses_;
    void fuseTick();
    std::vector<int> touching_;
    int episode_ = 0, episodeGap_ = 0;  // vehicle of the current contact episode (already got its impulse)
};

}  // namespace msm2host
