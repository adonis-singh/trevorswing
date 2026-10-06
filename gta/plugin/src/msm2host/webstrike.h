// MSM2's air web strike on the host (Y in the air at an enemy; docs/log/claude-gadgets.md): HTM +0x260
// TransitionWebLineFire 0x110c8a0 (msm2/web_line_fire.h) requests HeroStateWebLineFire; its processor and Local
// (msm2/state_web_line_fire.h, state_web_line_fire_local.h) fire the line at the target while the hero hangs, the
// Local's CheckTransitions takes TM +0x4f0 0x1122670 into HeroStateTraversalStrikeFlight (msm2/state_traversal_strike.h),
// which flies the hero to the target on the move's strike clip and hands it to the melee move through TM +0x4f8
// 0x11227d0 -> TM +0x168 (Ported::meleeTransition: HeroStateMeleeSynced).
// Frame order (dev/gadgets-2): the requesting state's CheckTransitions takes TM +0x260, its OnExit, then the
// processor's OnEnter and the Local's OnEnter; later frames the Local's CheckTransitions, then the batches (Local
// batch A, processor update, Local batch B) after the graph advance.
//
// Not MSM2 here, named STAND-IN in webstrike.cpp:
// - HeroRangedTargetCollider / HeroRangedTargetProcessor ([cache+0x128] / [cache+0x138], 0x10481a0 / 0x10ddbd0, not
//   ported): the target is the nearest enemy ped within kRangedTargetRange of the camera's forward line (cone
//   kRangedTargetCone), the one the WAM knows (within its 16 m ped radius); the processor record is the camera's
//   forward (+0..+8), the stick amount (+0xc) and the camera yaw (+0x14).
// - The camera calls (strike camera, hit pause, time dilation, rumble): not run.
// - The flight's motion: MSM2 moves the hero on the strike clip's root motion (HeroWebStrikeTargetEvent's receivers
//   are not located); the host moves him from the processor's start to its destination along the clip's root motion
//   progress, facing the target.
// - The line's far end on a ped: the ped's position 1 m up (no ped joints).
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/melee_transition.h"
#include "msm2/state.h"
#include "msm2/transition_window.h"
#include "traversal.h"

namespace msm2host {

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
    uint32_t stance = 0;                      // 0xfb9650([cache+0x1f0]): the combat location
    Mat4 camera{};                            // rows X, Y (up), Z (forward), translation
    float stickAmount = 0;                    // TM +0x7d4
    const std::vector<WorldEnemy>* enemies = nullptr;
    World* world = nullptr;
    HostWam* wam = nullptr;
    SwingAnim* anim = nullptr;
    KickWebWorld* ropes = nullptr;
    WebStrikeHooks* hooks = nullptr;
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
    // The exit a CheckTransitions took.
    enum class Next {
        None,
        Melee,  // TM +0x4f8 -> +0x168: Ported's melee request (HeroStateMeleeSynced)
        Fall,   // TM +0xb0 / +0x68: the fall
        Window, // the line fire clip's transition window took a request (Ported's KickHost: kickNext_)
    };
    Next check(const WebStrikeFrame& f);
    void step(const WebStrikeFrame& f);
    void exit(const WebStrikeFrame& f);
    // A clip event of the hero graph's last advance (StartWebLineEvent / StopWebLineEvent for the line's manager).
    void clipEvent(const WebStrikeFrame& f, const msm2::animgraph::ClipEvent& ev);
    void lineBatch(const WebStrikeFrame& f);  // WebShooterLine 0x1033490 on the strike's lines
    bool active() const;
    bool flight() const;  // in HeroStateTraversalStrikeFlight (else HeroStateWebLineFire)
    const char* stateName() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

// STAND-IN parameters of the ranged target (HeroRangedTargetCollider is not ported).
constexpr float kRangedTargetRange = 16.0f;   // the WAM's ped radius (Ported kWamPedRadius)
constexpr float kRangedTargetCone = 0.5f;     // cos of the half angle around the camera's forward

}  // namespace msm2host
