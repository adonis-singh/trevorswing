// MSM2's web strike on the host (Y at an enemy, from the air states' and the ground states' TM +0x260;
// docs/log/claude-gadgets.md): HTM +0x260 TransitionWebLineFire 0x110c8a0 (msm2/web_line_fire.h) requests
// HeroStateWebLineFire; its processor and Local (msm2/state_web_line_fire.h, state_web_line_fire_local.h) fire the line
// at the target, the Local's CheckTransitions takes TM +0x4f0 0x1122670 into HeroStateTraversalStrikeFlight, or TM
// +0x168 -> +0x198 0x110a0c0 into HeroStateWebRushToMelee (msm2/state_traversal_strike.h); both fly the hero to the
// target with the rush's motion (the TSF through its DriverUpdate, the parent class's batch A) and hand him to the
// melee move through TM +0x4f8 0x11227d0 -> TM +0x168 (Ported::meleeTransition: HeroStateMeleeSynced).
// Frame order (dev/gadgets-2): the requesting state's CheckTransitions takes TM +0x260, its OnExit, then the
// processor's OnEnter and the Local's OnEnter; later frames the Local's CheckTransitions, then the batches (Local
// batch A, processor update, Local batch B) after the graph advance.
// The line's far end on a ped is the ped's object +0x40 (its bounds centre, HostWam::boundsCenterHeight) through its
// matrix; the hero's ropes resolve HostWam actors (Ported::RopeEntities), so the far end follows the ped.
//
// The target is MSM2's: HostRangedTarget (rangedtarget.h) runs the HeroRangedTargetProcessor's pipeline over the peds each frame and the line fire reads the aim manager's
// pick of type 2 then 1 (0x10481a0) and the processor's record (0x10ddbd0), as the original does. Not MSM2 here, named STAND-IN in webstrike.cpp:
// - The camera calls (strike camera, hit pause, time dilation, rumble): not run.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/melee_transition.h"
#include "msm2/state.h"
#include "msm2/transition_window.h"
#include "traversal.h"

namespace msm2host {

class HostRangedTarget;
class HostTmInput;
class HostWam;
class SwingAnim;
struct KickWebWorld;

// What the states ask of the hero outside their own words; Ported answers.
struct WebStrikeHooks {
    virtual ~WebStrikeHooks() = default;
    // MoverStandard_Move 0x3509f40's facing part now and its translation as the frame's displacement.
    virtual void move(const Vec3& disp, const Vec3& face, bool turn) = 0;
    // HTM +0x168 0x1108c30 on the query buffer (HeroStateMeleeSynced and the other WAM states).
    virtual bool meleeTransition(const msm2::state::WamAttack& q) = 0;
    // A strike's hit on a ped (the HitReactGame packet 0xbe0e90 the line and the flight send).
    virtual void hit(const PedHit& h) = 0;
    // 0x11a0de0(drv, &w, -1, 0): the clip's anim transition window (0x119fb80 in the air, 0x11a0420 on the ground) with
    // the melee states' requests (Ported's KickHost); true when it took one.
    virtual bool animTransition(const msm2::state::TransitionWindow& w) = 0;
    // HTM +0x268 TransitionWebYank from the line fire's CheckTransitions on a ped (its matrix): true when a yank
    // state was requested (Ported's HostSyncedThrow).
    // held: the web yank button was down for MSM2's yank hold (0.26667 s) at some time in this line fire, whether or not it is still down.
    virtual bool yank(int ped, const Mat4& world, bool held) = 0;
    // The hero camera ([cache+0x108] HeroCameraManager) the strike states drive: FollowController forced mode slot 1
    // (0xf7df50; mode < 0: the current mode) and its clear 0xf7bfc0, the target mode / release (+0x80 / +0x84), the
    // web strike camera module (mode 0xb: target 0xf79810, timer 0xf797b0, release 0xf79850), override slot 0's
    // release 0x105c380(cm, 0, 0) and the Follower enable 0x1060870(cm, on, reset, 0).
    virtual void camForceMode(int32_t mode) = 0;
    virtual void camClearMode() = 0;
    virtual void camTargetMode(int32_t mode, int32_t release) = 0;
    virtual void camStrikeTarget(uint32_t id) = 0;
    virtual void camStrikeTimer(float t) = 0;
    virtual void camStrikeRelease() = 0;
    virtual void camClearSlot0() = 0;
    virtual void camFollower(bool on, bool reset) = 0;
};

struct WebStrikeFrame {
    double now = 0;
    float dt = 0;
    uint32_t frame = 0;                       // 0xc10e6f4 / 0xc10e708 (the frame clocks)
    Mat4 hero{};                              // the actor matrix (feet origin)
    uint8_t* mover = nullptr;                 // MoverStandard image [cache+0xf8]
    msm2::state::TransitionManager* tm = nullptr;
    HostTmInput* input = nullptr;            // HeroButtonCache [TM +0x60] (HostTmInput)
    Vec3 moverVel{};                          // GetVelocity 0x350f0e0(mover, 1)
    std::function<uint32_t()> stance;         // 0xfb9650([cache+0x1f0]): the combat location, read where MSM2 reads it
    Mat4 camera{};                            // rows X, Y (up), Z (forward), translation
    float stickAmount = 0;                    // TM +0x7d4
    World* world = nullptr;
    HostWam* wam = nullptr;
    HostRangedTarget* ranged = nullptr;       // the ranged target pick (HeroRangedTargetProcessor / aim manager)
    SwingAnim* anim = nullptr;
    KickWebWorld* ropes = nullptr;
    WebStrikeHooks* hooks = nullptr;
    // The ped the web throw holds on the kept lines (exit's intoYankBase), 0 without: its bounds centre is at heldAt, where this frame's step put it (the WAM's
    // transform of it is the frame's start, one frame behind: half a metre at the spin's speed).
    int heldPed = 0;
    Vec3 heldAt{};
};

class HostWebStrike {
public:
    HostWebStrike();
    ~HostWebStrike();
    // A new traversal: no state, no lines.
    void reset();
    // HTM +0x260 TransitionWebLineFire(0, 1) from a state's CheckTransitions: true when it requested
    // HeroStateWebLineFire (entered by enter() after that state's OnExit).
    bool transition(const WebStrikeFrame& f);
    void enter(const WebStrikeFrame& f);
    // HTM +0x198 TransitionWebRushToMelee 0x110a0c0 (from TM +0x168 inside the line fire's TM +0x168 call): the follow
    // move straight through TM +0x4f8, or HeroStateWebRushToMelee (the line fire's check() enters it).
    bool rushTransition(const msm2::state::WamAttack& q);
    // The exit a CheckTransitions took.
    enum class Next {
        None,
        Melee,  // TM +0x4f8 -> +0x168: Ported's melee request (HeroStateMeleeSynced)
        Fall,   // TM +0xb0 / +0x68: the fall
        Window, // the line fire clip's transition window took a request (Ported's KickHost: kickNext_)
        Yank,   // TM +0x268: the yank's state (Ported's HostSyncedThrow)
    };
    Next check(const WebStrikeFrame& f);
    void step(const WebStrikeFrame& f);
    // intoYankBase: the next state is a HeroStateWebYankBase (the web throw of a ped): the line fire's OnExit keeps its WebLineEventManager for it (0x1288350's
    // NextIs), so its lines stay on the target until linesEnd; every other hosted next state releases it and the lines stop.
    void exit(const WebStrikeFrame& f, bool intoYankBase = false);
    // The kept manager's removal (the yank state's end of its lines): they stop.
    void linesEnd(const WebStrikeFrame& f);
    // A clip event of the hero graph's last advance (StartWebLineEvent / StopWebLineEvent for the line's manager).
    void clipEvent(const WebStrikeFrame& f, const msm2::animgraph::ClipEvent& ev);
    void lineBatch(const WebStrikeFrame& f);  // WebShooterLine 0x1033490 on the strike's lines
    // [ours] A StartWebLineEvent of the given HandType (0 default, 1 right, 2 left, 3 both) on the kept manager, as a clip would send it (0x1032d90): the air throw's second hand.
    void startLine(const WebStrikeFrame& f, uint32_t hand);
    bool active() const;
    bool flight() const;  // in HeroStateTraversalStrikeFlight (else HeroStateWebLineFire)
    const char* stateName() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
