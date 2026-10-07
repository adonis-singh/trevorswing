// MSM2 perch targeting on the host (HeroPerchTargeting, all port code in port/launch): the frame of
// msm2::launch::PerchTargetingFrame (resolve + target change, setup + markup candidates, gather + sweep issue) over
// LS LedgePaths (.tslp through tslp::LedgeWorld and a LedgePathHunter for its list 3) and World::sweep / World::ray.
// The point launch reads resolvedTarget(). Frame order as measured on dev/perch-issue-1 (hooks ptf_*, pi_lpupd,
// perch_target_get): update, LedgePathHunter update, setup, issue; the launch TM resolves before the update.
// Collision queries resolve at issue time over World (MSM2 reads them a frame later, in the next update).
// Configs come from a snapshot of MSM2 recordings (tools/perch_tuning.py).
//
// Range / angle data are the override or default list entries of the mode (LS has no region actors, so
// 0x107d590 / 0x107d480 skip their region step). Not MSM2 here (each marked STAND-IN in perch.cpp): the post
// filter's sphere test 0x1464c50 passes (it passed on all 7,216 calls of dev/launch-12), the alternate builder's
// ledge snap 0x1457b40 never snaps (14 of 600 on launch-12), hit kinds are 0 (the sand ray rejects kind 0x40),
// target change messages have no listener. LS has no ZipToPerchMarkup, CustomPointLaunch, LedgePathCylinderCrawl
// or BendableLine components and the hero never stands on a LedgePath; the paths that need them throw.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "msm2/launch_issue.h"
#include "msm2/ledge.h"
#include "traversal.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

// The hero's LedgePathHunter list 1: HeroTraversalConfig WallClimbSearchData (data/msm2/configs/core/traversal.txt:
// DistanceForward 3, DistanceSide 1, HeightMin 0.1, HeightMax 12), which the wall probe's contour 0 searches.
inline constexpr msm2::ledge::SearchLimits kWallClimbSearch = {3.0f, 1.0f, 0.1f, 12.0f};

// What the perch targeting reads from the hero and the camera this frame.
struct PerchFrame {
    const msm2::launch::TargetingView* view;  // HeroTraversalTargeting +0x54: the context snapshot 0x11414b0
    Vec3 heroPos;                             // Driver_ActorPosition 0x29ba760
    Vec3 moverVel;                            // MoverStandard GetVelocity, without platform motion
    Vec3 heroScale;                           // hero transform +0x70 (post filter)
    float heroRadius;                         // hero transform +0x4c (post filter)
    float dt;                                 // frame dt (the targeting's +0x18 time scale is applied here)
    uint32_t frame;                           // frame counter 0xc10e708
    msm2::ledge::Entry standing{};            // tracker +0x54, the standing ledge (post filter on the ground)
};

class HostPerch {
public:
    HostPerch(const std::string& tuningPath, tslp::LedgeWorld& ledges);
    ~HostPerch();
    // Fresh targeting from the snapshot's image and a fresh LedgePathHunter.
    void reset();
    // One frame in two calls with the web-zip targeting between them (it gathers from the hunter's list 2 and
    // writes the view): update = resolve + target change and the LedgePathHunter update, issue = setup + markup
    // candidates and gather + sweep issue.
    void update(const PerchFrame& f, World& w);
    void issue(const PerchFrame& f, World& w);
    const msm2::ledge::Hunter& hunter() const;
    // LedgePath components by entity handle - 1.
    const msm2::launch::LedgePathComponent* components() const;
    // The LedgePath component of entity id (0x28a8970 + ClassInfo 0xb1f8b70); null when the id is no path.
    const msm2::launch::LedgePathComponent* component(uint32_t id) const;

    // ResolvedTarget 0x10c0f10, as the launch TM asks for the target: resolves the sweeps of the last issue
    // when they were issued before `frame` (the next frame's update then finds nothing to resolve). Null: none.
    const msm2::launch::PerchRecord* resolvedTarget(uint32_t frame);
    // The launch state writes the lock fields (+0xf98 LockDelay, +0xf9c Lock) here.
    msm2::launch::PerchTargeting& targeting();

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
