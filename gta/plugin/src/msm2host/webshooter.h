// MSM2's RB web shooter on the host (docs/re/web-shooter.md): the weapon transition HTM +0x688 0x112d0b0 with HTM
// +0x690, HeroStateStationaryFire and its Local (port/state/weapon_fire_tm.cpp, stationary_fire.cpp) on the hero, the
// HeroWeaponManagerLocal words they read (port/state/weapon_manager.cpp) and the web shots' flight (HomingShotMotion
// vf53, port/shot). Frame order (MSM2's hero update):
//   request frame: a ground state's CheckTransitions asks transition(); after its OnExit enter() [vf10 / vf11 of the
//                  processor and the Local], then step()
//   later frames:  check() [HeroStateStationaryFireLocal vf12 0x13720e0], exit() when it took a transition, else
//                  step() [batches 0x13717b0, 0x1372400, 0x13726d0 after the graph advance]
//   every frame:   weapon() before the hero state's CheckTransitions (the recharge, the Firing state's end); shots() after its motion: the weapon's poll and the
//                  Firing request (MSM2's weapon states run after the hero's transitions), then the Firing state's shot and the shots' flight.
// In the air the same weapon requests HeroStateAirFire (HTM +0x698 0x112d360, port/state/weapon_fire_tm.cpp), which runs in the air
// driver (air.h: AirDriver::enterAirFire) as a HeroStateJump with the overrides of port/state/air_fire.cpp; this class is its weapon
// side (AirFireWeapon: the manager words, the Firing entry, the charges counter). Frame order, as dev/airfire-1 has it: a Jump or Fall
// CheckTransitions asks transitionAir() (TM +0x688 flags 2); the request is entered after that state's OnExits: the Local's vf10 and
// OnEnter, the processor's OnEnter, then the weapon's HeroWeaponStateFiring entry (AirFireWeapon::entered); the same frame's batch A
// runs the Local's step and the Jump motion with vf60. Later frames: CheckTransitions (vf25 first), batch A. The shot leaves two frames
// after the Firing entry (three after a re-entry by a later tap), its WeaponFiredEvent reaches the Local's listener (weaponFired).
//
// The weapon between the button and the Firing state is MSM2's (msm2/weapon_poll.h, msm2/weapon_web_shooter.h; docs/re/web-shooter.md "Round seventeen"): each
// frame the weapon states' poll 0x146dd50 asks the web shooter's triggers (WeaponGame vf21 0x1858060 over the try-fire vf22) on the install's trigger definitions;
// the triggers are kSingleShotTap, read through the hero's button cache (WeaponGame vf92 0x1859a30): an RB press is a shot when RB is up again after at most
// TapMaxHoldTime (0.25 s: the exe's embedded settings text, read from the install). 0x146e350 turns the answer into HeroWeaponStateFiring's request inside a fire state of the hero's, and else stores it in the manager
// (+0x910 ..), where the hero's weapon transition reads it on the next frame. The Firing entry clears the stored request and consumes the button's press.
// Not MSM2 here, named STAND-IN in webshooter.cpp:
// - In that path: the hand pick 0x115bae0 (the hands take turns), WeaponBase's can-fire 0x3734bc0 (true), the charges (one per shot out of the host's counter:
//   MaxAmmo, RechargeDelay and RechargeRate from the install; the ammo object and its recharge are not ported), the manager's forced fire 0x115df10 / 0x115de80
//   (none), the base input read 0x3734fa0 of a trigger without a button (none: the perfect dodge shots), and how long
//   a stored request no fire state took lives (the tap's 0.2 s window; MSM2: until the manager may not fire).
// - HeroWeaponStateFiring is MSM2's (msm2/weapon_firing.h: the init, OnEnter with its timers, the update with the fire, the Local's CheckTransitions): the shot
//   leaves when the phase's time has reached HeroGadgetConfig's DefaultFireTime and the state asks for IdleReady at its length, both from the install. The host's
//   answers in it (webshooter.cpp FiringEnvImpl / CheckEnv): the weapon's own fire time is none, the weapon's fire vf24 / vf43 0x1886dd0 is the host's shot. The state's
//   animation side is MSM2's (msm2/weapon_firing.h FiringAnim*, AnimEnv): the fire animation of the hand (Dual_Fire_Right layer 4, _Left layer 3, additive) is requested on the hero
//   graph, kept by the batches and let go by OnExit; GTA's player plays layer 0's clips only (anim.h), so it does not show it (fireAnimStatus: the status line's fire_anim).
// - The shot between its creation and its hit: created at the firing hand toward the ranged target's aim point at
//   FlightSpeed; HomingShotMotion vf53 steers it (ported); its move and the test of this frame's segment are the
//   host's own ray (BasicShotMotion::IssueCollision is ported but its query results' handler is not).
// - The target's side of a hit (the web status,
//   react, the wrapped state, the wall stick). The web status itself is MSM2's: each hit's DamageEvent goes, a frame
//   later, to the ped's StatusEffectTrackerWebbed (port/status: the amount, its decay, the limit, the resistance, the
//   refresh of a webbed ped), whose values are the install's for the Kraven melee hunter. At the tracker's effect
//   start the bot host plays the react graph's answer to the StatusWebbedImpact event (MeleeGuests::webImpact: the
//   knock-back React_ImpactWeb), and inside that reaction's wall window the bot's wall check decides
//   (BehaviorBotReactGraph 0x4b2810, msm2/wall_hit.h) on what the bot's WallHitTrajectoryCheck reports
//   (msm2/wall_trajectory.h: seed, IssueCollision, results and query ported; its sweeps are World::sweep): a wall
//   on the shot's line sticks the ped there as kind 5 (a low obstacle) or 6 (a wall): the check's builder 0x4bd5f0
//   (msm2/wall_hit.h, ported) makes BotStateWallStuck's request and the bot host enters the ported state with it
//   (MeleeGuests::webWall, wallstuck.h). When the check is asked is MSM2's: the update of the reaction's kind
//   (0x4bfa40, msm2/wall_hit.h ReactKindUpdate, ported) asks it on every update that starts no pending reaction,
//   after the window's countdown; the trajectory check is kept across the window and seeded once by the event's
//   distance, later frames take its default seed (the bot's own motion), and its probes are read the frame after
//   their issue (dev/webopen-1's order). The host's own in it: the reaction's wall type (the takes' words), the
//   mover's and the chest joint's values of a GTA ped, the mover's velocity (the ped's move over the last step),
//   the update's steps other than the pending reaction and the wall check (none takes), the builder's answers for
//   a GTA ped (webshooter.cpp `WallStick`). Without a bot host the ped is handed to World::webbed; a hit goes to World::webImpact (the
//   stand-ins in world.cpp).
// - HeroStateStationaryFire itself has no end of its own, in MSM2 as here.
// OURS: under the one-hit rule a ped webbed without a wall takes its final blow there (webbed down is the knock-out).
// The air shot's slow motion is MSM2's (msm2/hero_timescale.h, ported with an oracle): the air fire's listener asks the melee system's air assist
// (0x10b9400(.., 1, -1)), which starts record 4 of the hero's time scale manager with HeroMeleeConfig.AirAssistFireGadget from the install (the world at 0.5 and
// the hero at 0.85 of real time for 0.35 s of the hero's time, blends of 0.1 s of real time, channel 19). Each frame the manager's update sets the channel's scale
// on the time scale system (FinisherFeel's: the resolve moves the global scale, the host gives it to GTA) and the match component sets the hero actor's own scale to
// hero / world (1.7): Ported::step multiplies the hero's dt by it, so HeroWeaponStateFiring's clock, the firing-over test 0x115e000 and the air fire's vertical
// motion (vf60's undo) run as in MSM2 and the state ends by its own ported length.
// Not MSM2 here in the air, named STAND-IN in webshooter.cpp (in addition to the above):
// - Record 3's target, HeroWAMUser's +0x16c bit 2 (record 5's rule) and a delayed start (0x10b9400 with a time of 0 or more: the melee air states') are not
//   hosted; the other states' 0x10b6c30 at their exits do not end the air assist. (The slow motion's place in the frame is MSM2's: the manager's update and
//   the system's resolve after the hero's states, the match component at the next frame's start: Ported::timeScaleFrame, dev/airslow-1.)
// - Of what Ported::step runs, only the shots' flight takes the world's dt while the hero's scale is not 1; the threats' frame and the web status' timers take
//   the hero's (0.5 s at 1.7 times the world's).
// - The counter HeroWAMUser +0x11c (its listener 0xfba320: +1 per Firing entry, the window 2 s restarted by each) picks the step row;
//   the window's decay is the host's own.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "msm2/state_idle.h"
#include "msm2/state_weapon_fire.h"
#include "msm2/transition_window.h"
#include "traversal.h"

namespace msm2::weapon {
struct WebShooterConfig;
}
namespace msm2::status {
struct WebbedConfig;
}

namespace msm2::animgraph {
class Graph;
}
namespace msm2host {

// The web shooter's fire animations on the hero graph (HeroWeaponStateFiring: Dual_Fire_Left on layer 3, Dual_Fire_Right on layer 4) with their blend weights: "L0.83,R0.12", "-"
// without. The graph holds them whatever GTA plays (anim.h plays layer 0's clips only): the plugin's status line shows it as fire_anim=.
std::string fireAnimStatus(const msm2::animgraph::Graph& graph);

class AirFireWeapon;
class HostRangedTarget;
class HostTmInput;
class HostWam;
class SwingAnim;

// The host's calls the state makes outside its own words (Ported).
struct WebShooterHooks {
    virtual ~WebShooterHooks() = default;
    // 0x11a0420(driver, window, mask, &request): the clip's ground transition window over the host's states.
    virtual bool groundWindow(const msm2::state::TransitionWindow& w, uint32_t mask,
                              const msm2::state::AnimTransitionRequest& q) = 0;
    virtual bool idle(const msm2::state::TransitionIdleArgs& a) = 0;  // TM +0x68
    virtual bool moverActive() = 0;  // MoverStandard +0x150
    virtual void moverHold() = 0;    // 0x3514aa0(mover)
    // The WeaponFiredEvent (WeaponBase vf95 0x37362e0) a shot's creation posts: HeroStateAirFireLocal's listener 0x1222150.
    virtual void weaponFired() = 0;
};

struct WebShooterFrame {
    double now = 0;
    float dt = 0;            // the hero actor's: the world's times the actor's time scale (heroActorScale)
    float worldDt = 0;       // the world's (the shots are the world's actors)
    uint32_t frame = 0;      // 0xc10e708
    Mat4 hero{};             // the actor matrix (feet origin, scale 1)
    Mat4 camera{};           // rows X, Y (up), Z (forward), translation
    bool onGround = false;   // MoverStandard +0x6dc >= 0
    HostTmInput* input = nullptr;  // the hero's button cache (after HostTmInput::frame): the weapon's input read
    uint32_t attitude = 0;   // the hero's Attitude +0x50 (its mode)
    uint8_t aimType = 0;     // HeroAimManager +0x68
    HostRangedTarget* ranged = nullptr;  // the aim manager's picks (rangedtarget.h)
    World* world = nullptr;
    HostWam* wam = nullptr;
    SwingAnim* anim = nullptr;
    WebShooterHooks* hooks = nullptr;
    MeleeGuests* guests = nullptr;  // the GTA peds' MSM2 reactions (HostEnemies)
    // For a request in the air (TM +0x698): the mover words it reads ([cache+0xf8] +0x2d4 / +0x304 / +0x3c4 / +0x44c / +0x6e0), the hero
    // gravity 0xf2fcf0 and HTM +0x801.
    msm2::state::AirFireMover airMover{};
    float heroGravity = 0;
    uint8_t tm801 = 0;
};

// A web shot in flight, for the renderer (webshot.h): the last frame's segment, which shot it is, the hand it left, its direction, and on its last frame whether it
// hit a ped (hitPed, the scene's handle) or the map.
struct WebShot {
    Vec3 from{}, pos{};
    uint32_t id = 0;
    Vec3 origin{}, dir{};
    bool ended = false;
    int hitPed = 0;
    bool right = true;  // the hand that fired
};

class FinisherFeel;

class HostWebShooter {
public:
    HostWebShooter(const msm2::weapon::WebShooterConfig& config, const msm2::status::WebbedConfig& webbed);
    ~HostWebShooter();
    // A new traversal: no state, no shots, full charges.
    void reset();
    // The weapon's frame: the button, the charges, the fire request.
    void weapon(const WebShooterFrame& f);
    // HTM +0x688 TransitionWeapon(flags, 0, 0) from a state's CheckTransitions: true when it requested
    // HeroStateStationaryFire (entered by enter() after that state's OnExit).
    bool transition(const WebShooterFrame& f, uint32_t flags);
    void enter(const WebShooterFrame& f);
    // CheckTransitions 0x13720e0: true when it took a transition (through the hooks).
    bool check(const WebShooterFrame& f);
    void step(const WebShooterFrame& f);
    void exit(const WebShooterFrame& f);
    // HTM +0x688 TransitionWeapon(flags, 0, 0) from a state in the air (flags 2: the Jump family's): true when it requested HeroStateAirFire,
    // whose data is airRequest().
    bool transitionAir(const WebShooterFrame& f, uint32_t flags);
    const msm2::state::AirFireData& airRequest() const;
    // The weapon side of the running HeroStateAirFire (air.h).
    AirFireWeapon& airWeapon();
    // A hand-back to GTA mid-state: the state is gone without its OnExit.
    void drop();
    // The shots' frame: flight, hits.
    void shots(const WebShooterFrame& f);
    // The hero's time scale (msm2/hero_timescale.h): HeroTimeScaleManager's update on the time scale system before its resolve (`heroDt` the hero actor's dt,
    // `worldDt` the world's), the match component's update after it under the resolved global scale, and the actor's time scale they leave (the next frame's).
    void heroTimeScale(float heroDt, float worldDt, FinisherFeel& feel);
    void heroTimeScaleMatch(float heroDt, float global);
    float heroActorScale() const;
    bool active() const;
    const std::vector<WebShot>& flying() const;
    // The peds the shots stuck to a wall whose wall state created its web patch since the last call (BotStateWallStuck's late update 0x16cd010: the frame after the
    // state's enter in the takes; here the shooter hears of it one frame later), each with the request's wall normal and point (the web-to-wall's blanket,
    // webblanket.h). The point is where the body's pivot is pinned (kind 5: the bot's root + 1.0 along its up, 0.165 off the wall). MSM2's web patch is not centred
    // there but on the root object's bound: its local centre (+0x40) in world space, the radius its largest extent times its scale.
    struct WallStick {
        int ped;
        Vec3 normal;
        Vec3 point;
    };
    std::vector<WallStick> takeWallSticks();
    // The peds webbed without a wall since the last call (the tracker's effect started and no wall took them): the blanket of a ped webbed down (webblanket.h).
    std::vector<int> takeWebbedOpen();
    // The peds a web shot hit since the last call, with the point it hit (the impact web on the body, webblanket.h).
    struct WebHit {
        int ped;
        Vec3 at;
    };
    std::vector<WebHit> takeWebHits();
    // The web shell's test (StatusEffectTrackerWebbed's update 0x16e7c60, webblanket.h): false when the ped's tracker is kept and has no build-up
    // (+0x54) above 0 and no effect applied (+0x48); true otherwise, also for a ped without a tracker (dead or gone: the host drops it).
    bool shellHeld(int ped) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
