// MSM2's Web Whip on the host: HeroStateWebYankAndThrow (kind 0x13) and its Local (port/state/web_yank_and_throw*.cpp, web_yank_virtuals.cpp, web_yank_base_enter.cpp,
// web_yank_local_base.cpp; recon docs/re/web-yank.md), requested by the web line fire's yank on an armed ped, with the ped's weapon taken from its hand at the
// state's hit frame. Frame order (MSM2's hero update, docs/log/claude-yankport.md "Order MSM2 runs the whip's functions"):
//   request frame: request() [HTM +0x268, TransitionWebYank with kind 0x13], after the current state's OnExit enter() [the data constructor's data, the Local's OnEnter
//                  0x12a28c0, the processor's OnEnter 0x1298330 with the perk clips and the entry tail], then step()
//   later frames:  check() [the Local's CheckTransitions 0x12a2a90], exit() when it took a transition, else step()
//   step():        the Local's batch A 0x12a3920, update 0x12a3070, the processor batch 0x1299db0 (the button latch, the phase step and the yank base's virtuals, whose
//                  line event hit test 0x1299360 takes the weapon) and the Local's batch B 0x12a3ae0, after the graph advance.
//   exit():        the Local's OnExit 0x12a2c60 (the launch), the processor's OnExit 0x12987a0.
// The weapon: taken from the ped's hand in the entry frame (the hit test's MiStart), carried and thrown by WhipWeapon (whipweapon.h: MSM2's rule, the pose's igLoc_RT_webEnd and the
// throw clip's release time, with named STAND-IN numbers), and its arrival at the ped is the move's final blow (MeleeGuests::weaponStrike); the ped is held in place from the
// take to the strike (MeleeGuests::weaponHold), as in the takes, where it does not move until the weapon hits.
//
// Every Env answer is either the host's (the hero's and the ped's matrices from the frame and the World; the hero's anim graph for the clip classes, times, rates,
// events, root motion and the transition window; the ported state machine's own bytes) or named STAND-IN in webwhip.cpp; the list (what MSM2 answers that the host
// does not, and what we do instead):
// - The anim graph is the hero's own (WebWhipFrame::anim): the state's requests, the clip config reads (the first event of a type: 0x3256ed0 / 0x3257000, as the other hosted
//   states read them), the clip clocks, the root motion and the window of the clip's AllowHeroTransition events are the graph's; the clips' lengths are the install's.
//   INFERRED (webwhip.cpp lineEnd): 0x11609d0 answers the clip's StopWebLineEvent time; STAND-IN: 0x1160790 (the line times of the base) answers "absent".
// - The perk component (WebWhipPitchPerk) is the install's skill config (LoadWebWhipPerk); the hero always owns the skill on the host.
// - The target's side: MSM2's MeleeInteractable / WebAttachedMotion are on the ped's weapon actor, not the ped (docs/re/web-yank.md "Round ten"); here they are plain blocks
//   (MeleeRecord) the state's calls fill, and the weapon's path is WhipWeapon's (the pose's right web end, the release time, a straight flight; STAND-IN where whipweapon.h says).
//   BotStateWebYankAndThrow and BehaviorWebYankAttached never ran in the takes: the ped is only held and then hit.
// - The reaction record (HitReactGame 0xadf08f0, the choice of kind 0x13): an armed ped answers kind 0x13 and the AndThrow descriptor.
// - The hero's config block (HeroConfig +0xc08 .. +0xd38: the spin's turns, the hit pause's time, the WAM entries) is zeros; the combat camera, the ability / target locks, the WAM
//   carry hand-over, the sound, the effects and the hit pause's time scale (the takes' dt drops to a fifth inside the throw): not hosted.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "msm2/transition_window.h"
#include "traversal.h"

namespace msm2::assets {
class Archives;
}

namespace msm2host {

class SwingAnim;

// The hero's Web Whip skill (configs/equipment/skill_web_whip_pitch.config, the top-level PerkPrius object, whose YankAttachScale 1 is what the takes' +0x378 holds): the clip
// classes the perk overrides (PerkYank 0x15a08f0, PerkThrow 0x15a08b0, PerkClip 0x15a08d0; the air variants), the rate scale (0x15a0890) and the yank attach scale (PerkSpeed
// 0x15a0910). Which field each accessor returns is inferred from the ports' use and the takes' clip classes (docs/log/claude-yankport.md "Round nine").
struct WebWhipPerk {
    uint32_t yank = 0, earlyThrow = 0, lateThrow = 0, yankAir = 0, earlyThrowAir = 0;
    float rateScale = 1.0f, attachScale = 1.0f;
    // The hero's YankThrowSpinData PerSpinData (configs/heromeleeconfig/heromeleeconfig.config, HeroMeleeConfig +0xd08), loaded with the skill: per spin count the entry's 0x18 bytes as the
    // exe's code reads them (+8 SpinDamageMultiplier, +0xc ThrowDamageMultiplier, +0x10 KineticMultiplier). A field the config leaves out is 1 (INFERRED: a multiplier; the install
    // omits ThrowDamageMultiplier / KineticMultiplier of entry 0, "0 is for pre-upgrade").
    std::vector<std::array<float, 3>> spins;
};
WebWhipPerk LoadWebWhipPerk(const msm2::assets::Archives& archives);

// The host's calls the state makes outside its own words (Ported).
struct WebWhipHooks {
    virtual ~WebWhipHooks() = default;
    // The clip's ground transition window over the host's states (0x11a0de0 / 0x11a0420).
    virtual bool groundWindow(const msm2::state::TransitionWindow& w, uint32_t mask) = 0;
    virtual void moverOr(uint32_t bits) = 0;    // MoverStandard +0x77c |= bits
    virtual void moverAnd(uint32_t keep) = 0;   // MoverStandard +0x77c &= keep
    virtual void move(const Vec3& disp) = 0;    // 0xf0cb50(actor, &v): the state's motion of the hero this frame (the clip's root motion, rotated into the world)
    virtual void face(const Vec3& facing) = 0;  // the heading the Local's update hands the driver (0x119fa30): the mover's facing
    // The Web Whip's button (Y) is down.
    virtual bool whipButtonDown() = 0;
};

struct WebWhipFrame {
    double now = 0;
    float dt = 0;
    Mat4 hero{};  // the actor matrix (feet origin, scale 1)
    World* world = nullptr;
    MeleeGuests* guests = nullptr;  // the ped's side (HostEnemies): held from the weapon's take, struck at its arrival; null: the ped is left to GTA
    WebWhipHooks* hooks = nullptr;
    // The hero's anim graph (heroGraph()) and its root motion: the owner advances it (frameStart) between the state's CheckTransitions / OnEnter and its step.
    SwingAnim* anim = nullptr;
    const WebWhipPerk* perk = nullptr;  // the hero's skill; null: no perk component (the exe's default clips)
};

class HostWebWhip {
public:
    HostWebWhip();
    ~HostWebWhip();
    void reset();
    // The state's request on an armed ped (HTM +0x268 with kind 0x13): true when the data is built (entered by enter()).
    bool request(const WebWhipFrame& f, int ped);
    void enter(const WebWhipFrame& f);
    // CheckTransitions 0x12a2a90: true when it took a transition (through the hooks).
    bool check(const WebWhipFrame& f);
    void step(const WebWhipFrame& f);
    void exit(const WebWhipFrame& f);
    // A hand-back to GTA mid-state: the state is gone without its OnExit.
    void drop(const WebWhipFrame& f);
    bool active() const;

    // What the state did, for the offline test (tests/host/webwhip_host.cpp) and the log.
    struct Words {                         // the state's words after a frame's step
        uint8_t phase = 0;                 // +0x2fc
        float yankDuration = 0, release = 0, releaseRamp = 0, rate = 0, speed = 0, f370 = 0, t2a4 = 0, t2a8 = 0;  // +0x344 +0x348 +0x374 +0x37c +0x378 +0x370 +0x2a4 +0x2a8
        uint32_t yankClip = 0, throwClip = 0;                                                                       // +0x2d4 +0x354
        float window[12]{};                // the Local's transition window (+0x344, 0x30 bytes)
        float clipTime = 0;                // layer 0's clip time
    };
    struct Trace {
        int frames = 0;                    // frames in the state (enter .. exit)
        std::vector<Words> words;          // after each frame's step
        std::vector<uint32_t> classes;     // the clip classes requested of the graph, in order
        int weaponFrame = -1;              // the frame (0 = the request frame) the weapon left the ped's hand, -1 none
        int releaseFrame = -1, strikeFrame = -1;  // the frames the weapon was thrown (the throw clip passed +0x348) and reached the ped, -1 none
        float flybackKinetic = 0, flybackThrowDamage = 0;  // FlybackReactionMod +0x48 / +0x4c the throw's release made (0xb2624b0: the hit ped's fly back scale), 0 until made
        std::vector<Vec3> weaponPos;       // the weapon's position after each frame's step (MSM2 space; the hand's until the weapon is taken)
        std::vector<uint8_t> weaponStage;  // WhipWeapon::Stage after each frame
    };
    const Trace& trace() const;

    struct Impl;  // the state's words and the stand-in objects (webwhip.cpp)

private:
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
