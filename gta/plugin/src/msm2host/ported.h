// Traversal that runs the ported MSM2 hero states: HeroStateSwingLocal (CheckTransitions 0x1330070, UpdateMotion
// 0x133b2b0, Update 0x133bf70, OnEnter 0x132f260, OnExit 0x1330b80), the HeroStateSwing processor (OnEnter 0x1328600,
// animation update 0x132daf0, OnExit 0x1328fd0), TransitionSwing 0x1119d70 with the SwingPointHunter attach point
// 0xf475b0, and TransitionSwingJump 0x111a4b0. Per frame, in the order measured in testset/fall_rt170:
//   swing:  CheckTransitions -> UpdateMotion -> processor animation update -> Update
//   entry:  air CheckTransitions -> TransitionSwing -> OnEnter -> processor OnEnter -> UpdateMotion -> ... -> Update
//   exit:   CheckTransitions -> OnExit, processor OnExit (no motion that frame)
// Tuning (HeroTraversalTracker, HeroSwingConfig, release zones, jump windows) and the first-entry images of the
// driver and processor come from a snapshot of an MSM2 recording (tools/tuning.py).
//
// The airborne states (Jump, Fall, SwingJump) run the ported OnEnter, CheckTransitions, air motion vf41 0x12eb300
// and Update (air.h), with the tracker's fall speed update 0xf34660.
// Not MSM2 yet (marked STAND-IN in ported.cpp and air.h): the camera, the stick world direction 0x144e060,
// AutoRelease 0x1339930, the tracker's per-swing updates (momentum stages), the air states' anim graph answers,
// the ground jump's transition data (TransitionGroundJump), attaching to moving vehicles (attach handle 0: world
// points only).
// No GTA natives here: the standalone engine links this file too.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "msm2/anim.h"
#include "msm2/animgraph.h"
#include "traversal.h"

namespace msm2::state {
struct FallData;
struct SwingJumpRequest;
}

namespace msm2host {

// Hero answers of SwingProc_InitAnim 0x132b040 (msm2/anim_initanim.h).
struct InitAnimHero {
    uint32_t trackerState;  // HeroTraversalTracker JumpState 0xf2fcd0
    uint8_t tracker700;     // tracker +0x700
    float inputAxis;        // Input_Axis 0x348aad0(0x4453c00, 0.01)
    bool chase, indoors;    // 0x1138450, 0x11389b0
};

// The hero animation graph and the engine services of the swing processor's animation update 0x132daf0. Owned by
// the caller; must outlive the traversal.
class SwingAnim {
public:
    virtual ~SwingAnim() = default;
    virtual msm2::anim::AnimGraph& graph() = 0;
    virtual msm2::anim::SwingAnimEngine& engine() = 0;
    // 0x28db140: advances every graph layer clock by dt at the start of the frame, before the hero states run.
    virtual void frameStart(float dt) = 0;
    // The clip events of frameStart's advance (Graph::Events), for this frame's handlers (the game delivers an
    // advance's events at the start of the next frame). Valid until the next frameStart.
    virtual const std::vector<msm2::animgraph::Graph::Event>& events() const = 0;
    // 0x132b040 at processor OnEnter: the swing's classes and timings from the SwingAnimList.
    virtual void initAnim(msm2::anim::SwingAnimProc& p, const msm2::anim::SwingAnimIn& in, const InitAnimHero& hero) = 0;
    // 0x28f3b50: the hero's animation tag `key` (e.g. the fall mode 0xcf48f8a7 from the tracker) set to `value`.
    virtual void tag(uint32_t key, uint32_t value) = 0;
    // The hero graph runtime (HostLaunch requests, probes and reads its instances and clip events).
    virtual msm2::animgraph::Graph& heroGraph() = 0;
    // HeroStateJump_OnEnter 0x12db620's hero graph part (port/state/fall_proc_enter.cpp), at every Jump and Fall
    // entry: the request's flag variables, then its class (FallVf40 0x12d1d10: d.anim, else Fall_Cycle or Dive by
    // the tracker's jump state) on layer 0 unless layer 0 plays it.
    virtual void airEnter(const msm2::state::FallData& d, uint32_t trackerState) = 0;
    // The release-only predecessor of airEnter, until AirDriver::onEnter calls airEnter.
    virtual void jumpEnter(const msm2::state::SwingJumpRequest& r) = 0;
    // Whole-clip root translation of clip `key`: its root track's last sample minus its first, hero space. Throws on
    // a clip with no root track.
    virtual msm2::Vec3 clipRoot(uint32_t key) const = 0;
    // Layer 0's root velocity (graph +0x54c), hero space per second.
    virtual msm2::Vec3 rootVelocity() const = 0;
    // RootDelta 0x28cbdd0 of a heroGraph() instance between instance times t0 and t1 (Graph::RootMotion over the
    // clips' root tracks). Throws on a clip with no root track.
    virtual msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance& in, float t0,
                                                        float t1) const = 0;
};

std::unique_ptr<Traversal> makePorted(const std::string& tuningPath, SwingAnim& anim);

// STAND-IN until the ported animation graph runtime (port/animgraph) is hosted: every clip lasts 1 s, graph
// variables are dropped, joints are the identity, attach space is world space (attach handle 0 only).
std::unique_ptr<SwingAnim> makeSwingAnimStandIn();

}  // namespace msm2host
