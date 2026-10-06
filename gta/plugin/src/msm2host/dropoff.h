// DropoffHunter (port/dropoff) on the GTA host: the hero's forward sweep and downward floor probes over
// World::sweep / World::ray, and the two floor point queries other systems read: 0xf0bb50 (SwingPointHunter's
// floor probes) and 0xf0baa0 (swing physics). Contract: docs/re/dropoff-hunter.md. Everything is MSM2 space;
// call inside GameMxcsr.
#pragma once
#include "msm2/ground_motion.h"
#include <cstdint>

#include "msm2/dropoff.h"
#include "traversal.h"

namespace msm2host {

// What AsyncRequestCollision 0xf0af60 reads from the engine this frame.
struct DropoffFrame {
    Mat4 hero;        // hero world matrix (rows X, Y, Z, translation)
    bool suspended;   // HeroMacroState bits & 0x14004, set in MSM2's wall-run states: no probes this frame
    bool swinging;    // HeroMacroState bits & 0x10001000, set in HeroStateSwing: probes start 3 m up, reach 40 m down
    Vec3 velocity;    // MoverStandard::GetVelocity(excludePlatform = 1)
};

// Sweeps and rays over World, evaluated at issue time, so every handle is ready when collected. Handles follow
// MSM2's layout (generation << 16 | slot, slot < 0x1000); kNoProbe and handles of reused slots are not ready.
class DropoffProbes final : public msm2::dropoff::ProbeService {
public:
    World* world = nullptr;
    uint32_t sweep(const float from[3], const float to[3], float radius) override;
    uint32_t ray(const float from[3], const float to[3]) override;
    bool ready(uint32_t handle) const override;
    bool hit(uint32_t handle, float pos[3]) const override;

private:
    uint32_t store(bool hit, const Vec3& pos);
    static constexpr uint32_t kSlots = 0x1000;
    uint32_t next_ = 0;
    uint16_t gen_[kSlots] = {};
    bool hit_[kSlots] = {};
    Vec3 pos_[kSlots] = {};
};

class HostDropoff {
public:
    // Constructor 0xf0ad20.
    HostDropoff();
    // Constructor and activation 0xf0a980 with the hero's world matrix: call when the hero enters the host.
    void reset(const Mat4& hero);
    // MSM2's frame order (dev/dropoff-1, every frame): collect, hero update, swing physics (nearest), hunter
    // input update (highest at 16 m and 8 m), issue on a job thread. Probes are evaluated at issue time here, so
    // what a collect reads is the world at the previous frame's issue, as in MSM2.
    // Batch 0xf0abd0 (start points of the probes being read), then 0xf0c700: forward distance, floor points, first
    // drop-off. `hero` = hero world matrix this frame.
    void collect(const Mat4& hero);
    // AsyncRequestCollision 0xf0af60: the probes the next collect reads.
    void issue(const DropoffFrame& in, World& world);
    // 0xf0bb50(D, &out, maxDist, minDistSq) at hero position `hero`: highest floor point, zero vector if none.
    Vec3 highest(const Vec3& hero, float maxDist, float minDistSq) const;
    // 0xf0baa0 / 0xf0b700: nearest floor point to `a`.
    bool nearest(const Vec3& a, Vec3* out) const;
    const msm2::dropoff::DropoffHunter& state() const { return d_; }
    // 0xf0cb30: a state's requested direction (+0x438, its time +0x444), which the next issue probes along.
    void requestDirection(const Vec3& v) { msm2::dropoff::RequestDirection(d_, v); }
    // +0x490 / +0x49c: a state's direction override (HeroStateRoll), which the next issue probes along; HTM 0x11396f0
    // clears it at every state change.
    void overrideDirection(const Vec3& v) {
        d_.dirOverride = v;
        d_.dirOverrideOn = 1;
    }
    void clearOverride() { d_.dirOverrideOn = 0; }

private:
    msm2::dropoff::DropoffHunter d_;
    DropoffProbes probes_;
};

}  // namespace msm2host
