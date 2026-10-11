// MSM2's RB web shooter on the host (docs/re/web-shooter.md): the weapon transition HTM +0x688 0x112d0b0 with HTM
// +0x690, HeroStateStationaryFire and its Local (port/state/weapon_fire_tm.cpp, stationary_fire.cpp) on the hero, the
// HeroWeaponManagerLocal words they read (port/state/weapon_manager.cpp) and the web shots' flight (HomingShotMotion
// vf53, port/shot). Frame order (MSM2's hero update):
//   request frame: a ground state's CheckTransitions asks transition(); after its OnExit enter() [vf10 / vf11 of the
//                  processor and the Local], then step()
//   later frames:  check() [HeroStateStationaryFireLocal vf12 0x13720e0], exit() when it took a transition, else
//                  step() [batches 0x13717b0, 0x1372400, 0x13726d0 after the graph advance]
//   every frame:   weapon() before the hero state's CheckTransitions, shots() after its motion.
//
// Not MSM2 here, named STAND-IN in webshooter.cpp:
// - The weapon between the button and the hero state: WeaponWebShooter vf22 0x1886870 / WeaponBase vf22 0x3732fd0
//   (the try-fire decision), HeroWeaponStateIdleReady / Firing, the fire vf43 0x1886dd0 and the ammo recharge are
//   not ported. The host's weapon asks for a shot on an RB press while a charge is left (MaxAmmo, RechargeDelay and
//   RechargeRate from the install) and fires it two frames into the hero state (dev/webshot-2).
// - The shot between its creation and its hit: created at the firing hand toward the ranged target's aim point at
//   FlightSpeed; HomingShotMotion vf53 steers it (ported); its move and the test of this frame's segment are the
//   host's own ray (BasicShotMotion::IssueCollision is ported but its query results' handler is not).
// - The ranged target (HeroRangedTargetCollider, as webstrike.h) and the target's side of a hit (the web status, the
//   react, the wrapped state, the wall stick). The web status itself is MSM2's: each hit's DamageEvent goes, a frame
//   later, to the ped's StatusEffectTrackerWebbed (port/status: the amount, its decay, the limit, the resistance, the
//   refresh of a webbed ped), whose values are the install's for the Kraven melee hunter; the tracker's effect start
//   with a wall within kWallProbe behind the ped along the shot sticks it there (MeleeGuests::webWall: MSM2's wall
//   clips; the probe is the host's ray, MSM2's 0x4c1640 is not ported), else it is handed to World::webbed, a hit to
//   World::webImpact (the stand-ins in world.cpp).
// The air shot (HTM +0x698, HeroStateAirFire) is not hosted: in the air the transition declines.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "msm2/state_idle.h"
#include "msm2/transition_window.h"
#include "traversal.h"

namespace msm2::weapon {
struct WebShooterConfig;
}
namespace msm2::status {
struct WebbedConfig;
}

namespace msm2host {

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
};

struct WebShooterFrame {
    double now = 0;
    float dt = 0;
    uint32_t frame = 0;      // 0xc10e708
    Mat4 hero{};             // the actor matrix (feet origin, scale 1)
    Mat4 camera{};           // rows X, Y (up), Z (forward), translation
    bool onGround = false;   // MoverStandard +0x6dc >= 0
    bool fireDown = false;   // the fire button (RB) is down
    uint32_t attitude = 0;   // the hero's Attitude +0x50 (its mode)
    uint8_t aimType = 0;     // HeroAimManager +0x68
    const std::vector<WorldEnemy>* enemies = nullptr;
    World* world = nullptr;
    HostWam* wam = nullptr;
    SwingAnim* anim = nullptr;
    WebShooterHooks* hooks = nullptr;
    MeleeGuests* guests = nullptr;  // the GTA peds' MSM2 reactions (HostEnemies)
};

// A web shot in flight, for the renderer.
struct WebShot {
    Vec3 from{}, pos{};  // the last frame's segment
};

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
    // A hand-back to GTA mid-state: the state is gone without its OnExit.
    void drop();
    // The shots' frame: flight, hits.
    void shots(const WebShooterFrame& f);
    bool active() const;
    const std::vector<WebShot>& flying() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
