// MSM2's HeroStateMeleeSynced on the host (port/state/melee_synced.cpp, msm2/state_melee_synced.h): the ground combo,
// launchers, enders, ground pound landings and every WAM move whose HeroStateType is Synced or names no other state
// (TM +0x168 0x1108c30), with GTA peds as its targets. Frame order (MSM2's hero update):
//   request frame: begin() [vf10 0x1252b60, vf11 0x1252bb0 with vf22..vf29 on the request], then step()
//   later frames:  check() [HeroStateMeleeSyncedLocal vf12 0x1249e80], exit() when it took a transition, else step()
// step() runs batch A 0x1249490 (the motion), B 0x12497f0 and C 0x1249910 after the graph advance.
//
// The SyncedAnimManagerGame (0xb87e080) is MSM2's own (port/syncanim, melee_manager.h): vf25 creates it from the move's Prius, the hero's Start
// runs at once, a guest joins when its synced reaction starts (HostEnemies), the manager's tick runs before the state's batches, the hero's
// motion is the manager's 0x369f210 and the guest's transform its placement. Not MSM2 here, named STAND-IN where it is:
// - A guest's preview before its join: the guest class requested on a private graph (HostEnemies::syncPreview) where the engine's guest graph
//   holds the instance; the clip variant that graph draws is not the bot's.
// - The weapon user's tag link (0xfb9900) takes the hero graph's tag values; a HeroStateType that leaves tags off it (+0xd0) is not hosted.
// - FaceTarget's edge guard has no synced anim: the manager's guest height query 0x369ffe0 is not ported.
// - SAAMFixedDistance (CarryUp's anchor modifier: port/syncanim/modifier.cpp, HostSyncedAnim::addFixedDistance) is MSM2's; SAAMAlignToTargetLocation is not
//   hosted (no move of the install names it). Ground components (0xb87e170 ...), the manager's own event handlers
//   (the SetAnchorType event delivery 0x36a0cf0 and the gravity-event pair 0x16ed460 / 0x16ed4a0 are ported in port/syncanim/init.cpp but the
//   host does not deliver the events to them), and a third participant are not hosted.
// - The start packets go to the guests at the move start (MeleeGuests::moveStart: the peds' MSM2 reactions); GTA's
//   damage of a start packet is World::hitPed at the clip's impact time (+0x430: the first AnimImpactEvent range, else
//   AnimDamageEvent; the clip start without both).
//
// HeroStateMeleeIntoCollision (the punch that drives the target into the wall the WAMCollisionFinder found behind it; port/state/melee_into_collision.cpp,
// MeleeIntoCollisionOnBase) runs on the same host: the same driver (HeroStateMeleeBaseLocal's CheckTransitions), the same manager class with the anchor
// the state pins at the wall (prius kind 1, mode 4), the target as its guest. Frame order: batch 0 (A), the state's update (the base's batch 2, the
// anchor's direction), batch 3 (B). Its own answers ([ours], docs/log/claude-combatfix.md "Round four"): nothing a ped stands on moves (the ground
// object's handle is 0), the hero's WAMComboTagHelperWallThrash component (0xfc2a60) is not hosted, vf20 is not hosted.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/dropoff.h"
#include "msm2/landing_predictor.h"
#include "msm2/mover.h"
#include "msm2/state_melee_into_collision.h"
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
    MeleeGuests* guests;                           // the GTA peds' reactions (HostEnemies)
};

class HostMeleeSynced {
public:
    HostMeleeSynced();
    ~HostMeleeSynced();
    void begin(const MeleeFrame& f, const msm2::state::MeleeData& d);
    void begin(const MeleeFrame& f, const msm2::state::MeleeIntoCollisionData& d);  // HeroStateMeleeIntoCollision
    bool intoCollision() const;  // the active state is HeroStateMeleeIntoCollision
    // CheckTransitions 0x1249e80 (HeroStateMeleeSyncedLocal: vf25 / vf26 true, vf27 false) on the state's window.
    bool check(const MeleeFrame& f, const KickCheckFrame& k, KickHost& h);
    void step(const MeleeFrame& f);
    void exit(const MeleeFrame& f);
    // A hand-back to GTA mid-move (Trevor died, a fatal hand-back): the state is gone without its OnExit; the next
    // entry starts a fresh hero.
    void drop();
    // The synced attack the guests follow (Output::enemy); attack false while the state is not active or has no guest.
    EnemyHero enemy(const MeleeFrame& f) const;
    // The running move's guest peds (empty without a synced guest class): their reactions are synced, so their confirmation of the hero's hit comes after the animation
    // solve (the hit pause's staged apply, docs/re/hit-pause.md).
    std::vector<int> guests() const;
    // The running move's guest class (the React_... class its guests play; 0 without one): its clip carries the guest's own events (webblanket.h).
    uint32_t guestClass() const;
    // True on the frame the move's clip reaches its impact (+0x430), once per move: the host's own strike on what is
    // no MSM2 target (vehicles, objects: Output::strike).
    bool struck(const MeleeFrame& f);
    // The driver's handler 0x124bad0 on an EnableJumpToAirTargetEvent of the hero graph: TM +0x138 may be taken.
    void jumpToAirEvent(const msm2::animgraph::Graph::Event& e);
    // vf40 / vf41 on a HeroDisableGravityEvent / HeroEnableGravityEvent of the hero graph.
    void gravityEvent(const MeleeFrame& f, const msm2::animgraph::Graph::Event& e);
    // The manager's handler for a SyncedAnimSetAnchorTypeEvent of the hero graph during play (0x36a0cf0). Of the install's 184 kill, multi-kill and finisher
    // hero classes only seven carry the event (the multi-kill moves with two targets, Stealth_Kill_Beast, WAM_Kill_Phin_Miles); the one-target kills' anchor
    // kind and mode changes in the takes are the solve's own rewrites (the request stays 1, 2). NOT checked against a take: none has such a move.
    void anchorEvent(const MeleeFrame& f, const msm2::animgraph::Graph::Event& e);
    // The finisher camera's anchor while the manager lives: the manager's sync anchor of the hero participant (0x36a0340, SyncAnchor), with the hero's matrix as it is
    // now. It is NOT the solved anchor +0xc08 (dev/finisher-feel-4: 124 camera calls, 0x36a0340 gives the hero's clip-backed transform, +0xc08 the guest's).
    bool managerAnchor(Mat4* out, const Mat4& hero) const;
    // What a cine web prop's SyncedAnimPropAlign reads of the manager (cineweb.h) for participant `index` (1 or 2): its sync locator (0x36a0c00(sync, id, 0)), its
    // placed transform (the guest's object matrix: the host places the ped there) and 0x36a0db0(sync, the hero, 4). False without a manager or that participant.
    bool propAlign(int index, Mat4* target, Mat4* guest, bool* fromGuest) const;
    std::string anchorNote() const;  // the manager's anchor settings and the move's anchor modifier, for the finisher camera's log line
    bool active() const;
    // Right before the hero's graph advances by dt: the manager's step there (MeleeManager::preAdvance).
    void preAdvance(float dt);
    const msm2::state::MeleeSynced& state() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
