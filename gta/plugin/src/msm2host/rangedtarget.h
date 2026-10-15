// MSM2's hero ranged target on the host: the HeroRangedTargetProcessor's per-frame pipeline (port/rangedtarget, msm2/ranged_target.h) and the aim manager's update and
// pick (0x1049290, 0x10481a0) over the GTA world, replacing the nearest-ped stand-in the web strike used (docs/log/claude-rangedtarget.md "sixth round").
//
// Per frame (update(), once per hero frame before the hero states): the peds the host lists become MSM2 actors with the components the pipeline reads (TargetData
// kBot | kThrowable | kHeadTrackTarget 0x840002 as HostWam gives its WAMTarget, Health, WAMTarget state flags, a MoverStandard, a HitReactGame, one TargetLocation at the
// ped's bounds centre); the hero's matrix, mover, velocity, the camera's frame and projection (the host's FOV), the move stick and the clocks come from the Frame; the
// processor is MSM2's (InitProcessor, the install's selection config), the occlusion pass runs first (it reads the previous frame's query list, as MSM2's batch does), then
// AimUpdate runs the pipeline. The picks are the processor's results: pick(type) is 0x10ddba0, aimTarget(type) 0x10481a0, record() 0x10ddbd0.
//
// Not MSM2 here, named STAND-IN (rangedtarget.cpp):
// - The collider (HeroRangedTargetCollider 0x2bbf0): its slots, cached frame, issue passes and resolver are MSM2's (port/rangedtarget/collider.cpp); a job is a World
//   sweep or ray (no actor is hit), the swing collider's frame is the hero's transform, the joint groups' masks (request bits 0x40 / 0x80) are the host's ray from the camera
//   (rangedtarget.cpp lists each at resolveCollider).
// - The candidate sources (the eight halo queries: every listed ped through the first), the peds' components and their TargetLocation (MSM2's authored per-bot target
//   locations), the camera object (the projection rebuilt from the host's FOV at 16:9), the move stick (the HTM's direction and amount instead of 0x144e060), the
//   hero's macro state (no bit set), the configuration pair of stage 4 (NamedFloat 0), the aim manager's own slots (0x104eaa0 not run).
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "msm2/assets.h"
#include "traversal.h"
#include "wam.h"

namespace msm2host {

// [ours] How much farther than MSM2's own the web strike's pick reaches (the user, 2026-10-14, after a play session: "please increase the distance where I can web zip to
// others with triangle or swing them, the range is too little"; 2026-10-15: "the range for grabbing and swinging is still too low"). It multiplies (1) the web strike's pick range
// read from the install's HeroRangedTargetUserConfig (DefaultRangesXZ / Y: WebStrikeRange, 30 m) where HostRangedTarget loads it (the constructor's reachScale: Ported passes
// this), and (2) with kWebStrikeMsm2Range gives the radius of the peds the host lists for the WAM and the pick (kWebPedListRadius): the pick cannot see a ped the list lacks,
// whatever the config says. The reach is 30 m x 2 = 60 m (it was 31 m, the list's 32 m, after the first change; MSM2's own is 30 m).
inline constexpr float kWebStrikeReachScale = 2.0f;
inline constexpr float kWebStrikeMsm2Range = 30.0f;  // the install's WebStrikeRange (read at run time; this only sizes the list)
// [ours] The peds Ported lists for the WAM and the pick: the pick's range and a margin for a ped's height (the list is a 3-D radius, the pick's ranges are XZ and Y).
inline constexpr float kWebPedListRadius = kWebStrikeMsm2Range * kWebStrikeReachScale + 4.0f;

class HostRangedTarget final : public WamRanged {
public:
    // A ped the pipeline may pick: its WAM handle (HostWam::pedHandle), the matrix of its WorldPed, its state.
    struct Ped {
        int entity = 0;
        uint32_t handle = 0;
        Mat4 m{};
        Vec3 velocity{};
        bool dead = false, ragdoll = false, inAir = false;
        bool rider = false;       // in or on a vehicle: not a candidate
        float boundsY = 0.88f;    // the bounds centre above the feet
        uint32_t targetFlags = 0; // the ped's WAMTarget state flags (PedTargetFlags)
    };
    struct Frame {
        double now = 0, inputNow = 0;
        float dt = 0, inputDt = 0;
        Mat4 hero{};                   // the actor matrix (feet origin)
        uint32_t heroHandle = 0;
        const uint8_t* mover = nullptr;  // MoverStandard image [cache+0xf8] (+0x6dc, +0x6e0)
        Vec3 moverVelocity{};
        Mat4 camera{};                 // rows X, Y (up), Z (forward), translation
        float cameraFov = 1.2f;        // MSM2's horizontal FOV (radians) at 16:9
        Vec3 stickDirection{};         // TM +0x760: the stick as a world direction
        float stickAmount = 0;         // TM +0x7d4
        std::vector<Ped> peds;
        World* world = nullptr;
        std::function<bool(uint32_t)> abilityLocked;  // HeroAbilityLock vf14 0x33cf2b0 (ids of enum 0x41032d7a); none locked without it
        std::function<double(uint32_t)> buttonHold;  // HeroButtonCache 0x1056340: seconds since a button (by name hash) was pressed, 0 when not held
    };
    // reachScale ([ours], kWebStrikeReachScale for the plugin): the factor on the install's WebStrikeRange; 1 is MSM2's own.
    explicit HostRangedTarget(const msm2::assets::Archives& archives, float reachScale = 1.0f);
    ~HostRangedTarget();
    // A new traversal: the processor and collider as the engine constructs them.
    void reset();
    void update(const Frame& f);
    // 0x10ddba0: the ped handle the pick of `type` chose this frame (0 none).
    uint32_t pick(uint32_t type) const;
    // 0x10481a0(aim, type, 1): the same pick through the aim manager (its slot rules); the ped handle, 0 none.
    uint32_t aimTarget(uint32_t type) const;
    // WamRanged: the target context's reads (wam.h).
    uint32_t collTarget(uint32_t type) override { return aimTarget(type); }
    uint32_t visibleTargets(uint32_t* out, uint32_t max) override;
    float value(uint32_t handle) override;
    bool record(uint32_t handle, uint8_t b[4]) override;
    // 0x10ddbd0(processor, out, 1): the stick direction (out[0..2]), amount (3), held amount (4) and angle (5) the line fire takes.
    void stickRecord(float out[6]) const;

    // The score the pick of `type` gave each of its candidate locations in the last frame (the winner has the lowest; the callback is the pick record's: for the log and the
    // tests), as {ped handle, location, score}; locations the pick did not rate (wrong type bit, rejected) have a negative score.
    struct Score {
        uint32_t handle;
        int32_t location;
        float score;
    };
    std::vector<Score> scores(uint32_t type) const;
    // The processor's and the collider's images (MSM2's layouts, docs/re/ranged-target.md), for the tests and the log.
    const uint8_t* processorImage() const;
    const uint8_t* colliderImage() const;

    struct Impl;

private:
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
