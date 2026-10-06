// SwingPointHunter (port/attach) on the GTA host: one hunter, its InputHost over HunterFrame, its volume query
// over World::spheres and its line tests over World::ray. Contract: docs/re/attach-points.md section 2.
// Everything is MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/attach.h"
#include "dropoff.h"
#include "msm2/attach_point.h"
#include "traversal.h"

namespace msm2host {

// What UpdateInputState 0xf41830 reads from the engine this frame.
struct HunterFrame {
    Mat4 hero;                   // hero world matrix (rows X, Y, Z, translation)
    Mat4 camera;                 // gameplay camera, used when hasCamera
    bool hasCamera;
    Vec3 stick;                  // StickWorldDirection 0x144e060: world direction of the left stick
    float stickMag;              // its magnitude; below 0.05 the hunter uses the flat camera forward
    float camTurnActive, camTurnRate;  // FollowCameraMover stick_x / turn_vx; the rate counts when active > 0.01
    Vec3 moverVel;
    bool floorA;                 // MoverStandard +0x24c: its ground probe found ground at +0x1b8 (floorAY)
    float floorAY;
    bool floorB;
    float floorBY;
    bool dive;                   // HeroStateFallLocal +0x3a8 (set only in Fall)
    bool transitionDisabled;     // transition manager +0x7c0 < 0 || 0x11387c0()
    float setting5b;             // game setting 0x5b (stored, not read by the hunter)
    const msm2::attach::SwingPointParameters* params;  // HeroTraversalTracker+0x418
    float lenTweak, angTweak;    // tracker +0x37c, +0x380
    bool stickAssist;            // 0xf310d0(tracker, 0)
    const HostDropoff* dropoff;  // the hero's DropoffHunter after this frame's collect: floor probes 0xf0bb50
};

// Line tests over World::ray, evaluated at issue time. Handles follow MSM2's layout (generation << 16 | slot,
// slot < 0x1000); like the game's getter 0x2beea10, kNoLineTest, handle 0 and handles of reused slots read
// as clear.
class HunterLines final : public msm2::attach::LineTestService {
public:
    World* world = nullptr;
    uint32_t issue(const float from[3], const float to[3]) override;
    bool hit(uint32_t handle) const override;

private:
    static constexpr uint32_t kSlots = 0x1000;
    uint32_t next_ = 0;
    uint16_t gen_[kSlots] = {};
    bool hit_[kSlots] = {};
};

class HostHunter {
public:
    HostHunter();
    // Constructor 0xf40a30: a fresh hunter (no volumes, no queued tests).
    void reset();
    // hunter_frame: SelectBest on last frame's tests, UpdateInputState, SlopeBounds, gather, generate, issue.
    void frame(float dt, const HunterFrame& in, World& world);
    // 0xf475b0 at hero position H: the point TransitionSwing attaches to; false without one.
    bool attachPoint(const Vec3& H, msm2::attach::AttachPoint* out);
    // CommitHistory 0xf4a070: call when a swing starts from the attach point.
    void commit();
    const msm2::attach::Hunter& state() const { return *h_; }
    // 0xf4a6a0: the velocity override +0xfa78 = v, +0xfa84 = 0 (the traversal dodge's motion each frame).
    void velocityOverride(const msm2::Vec3& v) {
        h_->velOverride = v;
        h_->velOverrideOn = 0;
    }
    // 0xf41820: +0xfa84 = 1 (the traversal dodge's OnExit): the next input state takes the override once.
    void velocityOverrideOn() { h_->velOverrideOn = 1; }

private:
    std::unique_ptr<msm2::attach::Hunter> h_;
    HunterLines lines_;
};

}  // namespace msm2host
