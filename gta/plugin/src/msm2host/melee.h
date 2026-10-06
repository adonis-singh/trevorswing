// MSM2's HeroStateMeleeSynced on the host (port/state/melee_synced.cpp, msm2/state_melee_synced.h): the ground combo,
// launchers, enders, ground pound landings and every WAM move whose HeroStateType is Synced or names no other state
// (TM +0x168 0x1108c30), with GTA peds as its targets. Frame order (MSM2's hero update):
//   request frame: begin() [vf10 0x1252b60, vf11 0x1252bb0 with vf22..vf29 on the request], then step()
//   later frames:  check() [HeroStateMeleeSyncedLocal vf12 0x1249e80], exit() when it took a transition, else step()
// step() runs batch A 0x1249490 (the motion), B 0x12497f0 and C 0x1249910 after the graph advance.
//
// Not MSM2 here, named STAND-IN in melee.cpp:
// - SyncedAnimManagerGame (0xb87e080, msm2/synced_anim.h): MSM2 builds it in vf25 from the move's guests and takes the
//   hero's motion from its anchor solve 0x36a25d0, which needs the guests' clips (the bots' synced reactions). The host
//   has no guest clips: its manager is a handle whose motion is the hero clip's frame root motion in the attack's
//   heading basis plus a horizontal warp that brings the hero to kContactDistance from the target at the clip's
//   impact time, facing the target as it was when the clip started; it is aligned from the start (no guest waits), and it sets the hero graph's
//   participant tag 0x93c5124a = 0x7ad14d6d (0x369ee00, entry 0 the host) so the hero class picks its host variety.
// - The bots' synced reaction: MSM2 sends the move start's damage packet (0x10b87a0) to each guest's HitReactGame,
//   whose synced reaction applies it. A GTA ped gets that packet (HostWam::takeStartHits) as World::hitPed at the
//   clip's impact time (+0x430: the first AnimImpactEvent range, else AnimDamageEvent; the clip start without both).
//   Step 3 (MSM2 hit reactions on peds) replaces this seam.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/dropoff.h"
#include "msm2/landing_predictor.h"
#include "msm2/mover.h"
#include "msm2/state_melee_land.h"
#include "msm2/state_melee_synced.h"
#include "kickcheck.h"
#include "traversal.h"
#include "wam.h"

namespace msm2host {

class SwingAnim;

// The host's calls the state makes outside its own words (Ported).
struct MeleeHooks {
    virtual ~MeleeHooks() = default;
    // HeroState_Move 0x119e880: MoverStandard_Move's facing part now (its turn sets the actor basis), its translation
    // as the frame's displacement (the mover job carries the body), as the zip's motion.
    virtual void move(const Vec3& disp, const Vec3& face, bool turn) = 0;
    // PredictTrajectory 0x1455380 on the state's result block (+0x188).
    virtual bool predict(msm2::predict::TrajectoryResult& r, const msm2::predict::PredictArgs& a) = 0;
    virtual void dodgeContinue() = 0;                 // HeroDodgeManager_Continue 0x1089220
    virtual void dropoffDirection(const Vec3& v) = 0;  // 0xf0cb50 (= 0xf0cb30 on the hero's DropoffHunter)
    virtual void hits(const std::vector<WamHit>& h) = 0;  // the peds' hits (World::hitPed)
};

// What the state reads from the hero this frame.
struct MeleeFrame {
    double now;
    float dt;
    Mat4 hero;                                     // the actor matrix (feet origin, scale 1)
    uint8_t* mover;                                // MoverStandard image
    msm2::mover::MoverWorld* moverWorld;           // the host mover (RiderRotation 0x35137d0)
    const msm2::dropoff::DropoffHunter* dropoff;   // the hero's DropoffHunter after this frame's collect
    float ceilMargin;                              // .data 0x99e81d0 (0x145a970's ceiling margin)
    HostWam* wam;
    SwingAnim* anim;                               // the hero graph and its clips' root motion
    MeleeHooks* hooks;
};

class HostMeleeSynced {
public:
    HostMeleeSynced();
    ~HostMeleeSynced();
    void begin(const MeleeFrame& f, const msm2::state::MeleeData& d);
    // CheckTransitions 0x1249e80 (HeroStateMeleeSyncedLocal: vf25 / vf26 true, vf27 false) on the state's window.
    bool check(const MeleeFrame& f, const KickCheckFrame& k, KickHost& h);
    void step(const MeleeFrame& f);
    void exit(const MeleeFrame& f);
    // vf40 / vf41 on a HeroDisableGravityEvent / HeroEnableGravityEvent of the hero graph.
    void gravityEvent(const MeleeFrame& f, const msm2::animgraph::Graph::Event& e);
    bool active() const;
    const msm2::state::MeleeSynced& state() const;

    // The host manager's contact distance (STAND-IN, see above): hero root to target root at the impact, as MSM2's
    // anchor solve left Peter at combo_ground_2's SyncedAnimImpactEvent (dev/combat-1 frame 3872: 0.56 m XZ).
    static constexpr float kContactDistance = 0.56f;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
