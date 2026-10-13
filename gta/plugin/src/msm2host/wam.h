// MSM2's WAM combat components on the host (docs/re/wam.md, wam-picker.md, wam-targets.md, wam-user.md,
// melee-start.md): the hero's WAMGraphAttackPicker [cache+0x208] (port/wam, msm2/wam_picker.h) running Peter's WAM
// graph snapshot (wam_peter.twam, gta/plugin/tools/wam_graph.py), the WAMGraphSystem move pool, the HeroWAMUser
// [cache+0x1f0] with its combo tag tracker (port/wamuser), the HeroWAMTargetPicker [cache+0x1e8] (port/wamtarget)
// over the world's peds, and the HeroMeleeManager [cache+0x178] (port/melee: the move start 0x10b87a0, the hit
// 0x10b7ff0). Ported calls frame() and update() once per hero frame before the hero states (the components' updates);
// the states call query() (TM +0x170 0x1108b50 and the anim transition windows' combat queries), start() (the melee
// states' move start) and deliverDamage() (the hit). The hits a ped took are hits().
//
// The MSM2 objects keep their byte layouts. Answers that come from MSM2 systems the host does not have are named
// where they are given (wam.cpp); calls no recording reached throw.
//
// STAND-INS of the impact component's target hit (round three of the active finisher, docs/log/claude-finisher.md): the
// SyncedAnimManagerGame is a byte image of two participants (hero, first target) whose gate/offset/weight answers put the
// participants at their anchors (the range gate 0xaf9be0 passes); the impact records' payloads come from the clip's events
// with guessed defaults and sync index 1; the DamageRequest is a zeroed image the port fills (no 0xfb8d00 defaults, no hit
// effect, no properties, no target nudges 0x42dee0 / 0x5ea5b0 / BehaviorHost / 0xc248be0) and its send records the move's
// packet for that ped (requestHits()) instead of damaging; a move with a special state type (0xb6f463c9) still throws.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "msm2/anim_impact.h"
#include "msm2/anim_rate_window.h"
#include "msm2/buttons.h"
#include "msm2/hit_effects.h"
#include "msm2/hit_pause.h"
#include "msm2/just_frame.h"
#include "msm2/melee_manager.h"
#include "msm2/melee_swing_hunter.h"
#include "msm2/melee_transition.h"
#include "finisher_host.h"
#include "msm2/animgraph.h"
#include "msm2/state_melee_air.h"
#include "msm2/state_melee_land.h"
#include "msm2/wam_graph.h"
#include "msm2/wam_picker.h"
#include "msm2/wam_target.h"
#include "msm2/wam_user.h"
#include "traversal.h"

namespace msm2host {

// What the WAM components read from the hero this frame (Ported).
class WamHero {
public:
    virtual ~WamHero() = default;
    virtual Mat4 matrix() = 0;                              // the actor matrix (feet origin, scale 1)
    virtual msm2::input::ButtonCache& buttons() = 0;        // HeroButtonCache [cache+0x68] (HostTmInput)
    virtual float stickAmount() = 0;                        // 0x1136cb0: TM +0x7d4
    virtual Vec3 stickDirection() = 0;                      // 0x1136c70: TM +0x760
    // 0x1137d30(TM, 0, -1): TM +0xb60 not before the previous frame: 0.2 ([0x99e7aac]); else max(TM +0x9c, 0.2).
    virtual float inputWindow() = 0;
    virtual uint32_t tmFrame() = 0;                         // TM +0xb60
    virtual float animTime() = 0;                           // 0x28cc750([cache+0x50], 0): layer 0's time
    virtual uint8_t combatState() = 0;                      // [[cache+0x148]+0x48]: CombatTracker's state
    virtual bool abilityLocked(uint32_t lock) = 0;          // HeroAbilityLock vf14 0x33cf2b0
    virtual const uint8_t* mover() = 0;                     // MoverStandard [cache+0xf8] (+0x2bc .. +0x6e0)
    virtual Vec3 moverVelocity() = 0;                       // GetVelocity 0x350f0e0(mover, 1)
    virtual bool trackerSprint() = 0;                       // HeroTraversalTracker +0x770 bit 1
    virtual msm2::hunter::Hunter& hunter() = 0;             // MeleeSwingPointHunter (HostKickWeb)
    virtual msm2::hunter::HunterEngine& hunterEngine() = 0;
    virtual bool swingAttachPoint(const Vec3& from) = 0;   // SPH_GetAttachPoint 0xf475b0([cache+0x280], from, ...)
    virtual uint32_t* rng() = 0;                            // Xorshift128 0x307ec20's state (image 0xc149df8)
    // The hero graph's anim component (the move start's 0xfbe120 / 0xfc5e30 / 0xfc5a00 and the hit's 0x10b6d60).
    virtual uint32_t currentAnim() = 0;                     // Handle_Get 0x28d2480(anim comp +0x70)
    virtual uint32_t probeAnim(uint32_t cls) = 0;           // 0x28ce180(comp, &out, cls, 0): an instance's handle
    virtual void releaseAnim(uint32_t h) = 0;               // 0x28cc150(comp, h)
    virtual float animDuration(uint32_t h) = 0;             // the instance's clip +0x400
    virtual uint32_t animClass(uint32_t h) = 0;             // the instance's class (the registry entry's first word)
    // EntityConfig_Float 0x3256e90 / _Range 0x3257000 of an instance's clip: its first event of that type, -1 none.
    virtual float animEvent(uint32_t h, uint32_t hash) = 0;
    virtual float animParam(uint32_t hash) = 0;             // 0x28d2a10(graph+0x70, &v = 0, hash, 1)
    // EntityConfig_Begin(hero, an instance's clip asset, 0, 0x7149f2ca): the times of its events of a type, in order.
    virtual std::vector<float> animEvents(uint32_t h, uint32_t hash) = 0;
    // The same events' payloads ({name CRC, value}), in the same order.
    virtual std::vector<std::vector<std::pair<uint32_t, uint32_t>>> animEventData(uint32_t h, uint32_t hash) = 0;
    // 0x28cc1a0(graph, cls): the current instance of the first layer whose current has class cls, null without.
    virtual const msm2::animgraph::Instance* currentOf(uint32_t cls) = 0;
    // 0xfb9650's reads (the combat location) and the swing tracker [cache+0x250] calls of the attack tags 0xfbb590.
    virtual bool macro(uint32_t mask) = 0;                  // HeroMacroState [cache+0xa8] vf+0x60(mask)
    virtual const uint8_t* beamIdle() = 0;                  // the hero's HeroStateBeamIdle component, null without
    virtual bool wallGrasp() = 0;                           // the hero's HeroStateWallGrasp component exists
    virtual void trackerFallMode0() = 0;                    // Tracker_SetFallMode 0xf329f0(tracker, 0, 0, 0)
    virtual void trackerF146() = 0;                         // 0xf32b40: tracker +0x146 = 1
    // The hit reaction the hero's own components run (HeroHealth / HitReact on the hero: not hosted, see wam.cpp).
};

// The ranged target's answers the WAM target context reads (rangedtarget.h implements them): the aim manager's pick of a type (0x10481a0), the processor's visible
// candidates (0x10dd760), its occlusion value for a target (0x10ddb10) and the collider slot's clear-line bytes (0x10d2f20).
struct WamRanged {
    virtual ~WamRanged() = default;
    virtual uint32_t collTarget(uint32_t type) = 0;                    // a ped handle, 0 none
    virtual uint32_t visibleTargets(uint32_t* out, uint32_t max) = 0;  // ped handles
    virtual float value(uint32_t handle) = 0;
    virtual bool record(uint32_t handle, uint8_t b[4]) = 0;            // the slot's +0x95, +0xb5, +0xd5, +0xf5; false without a slot
};

// The lead of the impact manager's fire 0xaf8cb0: an impact at T fires in the frame whose clip time t has T <= t + lead ([0x993a0c8] 0.1 of the frame's step, at most
// 0.01 s). The hosts' own clocks of a hit (the packets' release, the guests' join) allow the same lead, so they come in the fire's frame and not after the hit pause.
inline float ImpactFireLead(float dt, float rate) {
    const float a = dt * 0.1f * rate;
    return a < 0.01f ? a : 0.01f;  // vminss 0x3c23d70a
}

// A hit the melee manager sent a ped (0x69bdc0's packet) this frame.
// A ped's WAMTarget state flags (+0x108) as the host derives them from its WorldPed (in the air, on the ground, down).
uint32_t PedTargetFlags(const WorldPed& p);

struct WamHit {
    int ped;                          // the GTA ped (World::peds)
    msm2::melee::DamagePacket packet;
};

// The moves the hero's WAM started since the last call, one line each ("move=<handle> path=<node>,<node>,..": the
// graph handlers' nodes run before the start, newest last, at most 32), for the plugin's log (evt wam_start).
std::vector<std::string> takeWamStarts();

class HostWam : public WamObjects {
public:
    // twam: Peter's WAM graph snapshot; meleeCfg: his HeroMeleeConfig image (0xf88, gta/plugin/tools/wam_config.py).
    HostWam(const std::string& twam, const std::string& meleeCfg, WamHero& hero, const FinisherInstall& finisher);
    ~HostWam();
    // A new traversal (the hero components' activation): picker, user, tags, target picker, pool and melee manager as
    // constructed.
    void reset(double now);
    // The frame's clocks (0xc10e6f8 the input clock, 0xc10e6e0 the game clock, 0xc10e6e8 dt, 0xc10e6a0 rate 1) and the
    // peds within reach (World::peds).
    void frame(double inputNow, double now, float dt, std::vector<WorldPed> peds);
    // The hero's component updates: HeroWAMUser 0xfbc640 / 0xfbc870 (dt * +0x18) and 0xfbade0, then the attack
    // picker's 0xfcb280.
    void update();
    // The AnimImpactEventManager batch 0xaf4b70 and the just-frame tick, after the frame's graph advance: MSM2's fire reads the clip time of the frame's own
    // advance (dev/hitaudio-1 4154: the solve of the impact's frame shows the clip at its impact time, the frame before 0.026 s short of it).
    void impactBatch();
    // 0xfc5590(&q) and 0xfc7740([cache+0x208], &q, 0, 0, 0, 0, 0): true with a move in q.
    bool query(msm2::state::WamAttack& q);
    // The web strike's queries (HostWebStrike): 0xfc5590(&q) and 0xfc7740([cache+0x208], &q, kind, button, actor,
    // flags, 0) (TM +0x4f0's (1, 2, target, 0x20)); true with a move in q.
    bool queryTarget(msm2::state::WamAttack& q, int32_t kind, int32_t button, uint64_t actor, uint32_t flags);
    uint32_t nextMove(uint32_t move);               // 0xfc8c70([cache+0x208], &out, move): the move's follow-up
    // 0xfc6450([cache+0x208], 0.0): the buffered press is dropped and its slot marked taken (the aim manager while the aim trigger is held and at
    // an aim mode's entry, HeroStateAimModeIdle's OnEnter).
    void clearBuffered();
    uint32_t pedHandle(int ped) const;              // a listed ped's handle, 0 for one the WAM does not hold
    const WorldPed* pedInfo(uint64_t actor) const;  // a ped actor's WorldPed, null for the hero
    const uint8_t* meleeConfig() const { return meleeCfg_.data(); }  // the HeroMeleeConfig image (0x10b7370)
    // 0xfbe2c0: the move of a handle, null for a stale or 0 handle.
    msm2::wam::WamMove* move(uint32_t handle);
    // 0x10b87a0([cache+0x178], move, flags): the melee manager's move start (the picker's 0xfca200 and the WAMUser's
    // 0xfba4f0 inside); false when the handle has no move.
    bool start(uint32_t move, uint32_t flags);
    // 0x10b7ff0([cache+0x178]): the current move's hit; the peds' packets go to hits().
    void deliverDamage();
    // 0x10b81f0([cache+0x178]): the current move ends (the melee states' OnExit); removes the impact component.
    void endMove();
    // A stealth takedown's begin / end (0x10f87d0 / 0x10f83c0, the melee manager's StartMove and hit window): the hero is invulnerable from
    // the start to the hit window; true between them.
    bool takedownActive() const { return takedown_; }
    const std::vector<WamHit>& hits() const { return hits_; }
    // The target picks (0xfc8320) of this frame's queries, for the plugin log: their number, the last one's query type
    // and kind, the halo A count it saw and the handle it picked.
    struct PickLog {
        uint32_t calls = 0, halo = 0, handle = 0;
        int32_t type = -1, kind = -1;
    };
    const PickLog& pickLog() const { return pickLog_; }
    void clearHits() { hits_.clear(); }
    // The packets the last start() sent the peds (0x10b87a0's 0x69bdc0: a bot's synced reaction starts on it), taken
    // by the synced melee state (HostMeleeSynced), which hands them to the peds at the attack's impact.
    std::vector<WamHit> takeStartHits() { return std::move(startHits_); }
    // The move's HeroStateType ([[move+0x90]+0x258] vf+0x8) and its WAMHeroStateType_Air object (vf+0x40).
    uint32_t stateType(uint32_t move);
    const msm2::state::MeleeAirStateType* airStateType(uint32_t move);
    // An object of the graph's defs (the HeroStateType, the damage application) IsA typeHash (vf+0x40).
    bool isA(const void* object, uint32_t typeHash) const override;
    uint32_t typeOf(const void* object) const;  // vf+0x8: its type hash

    // The ranged target (HostRangedTarget) the target context asks; without one the picks are empty (the offline tests).
    void setRanged(WamRanged* ranged) { ranged_ = ranged; }
    // [ours] Whether a ped can play a react class (MeleeGuests::canPlay): a move whose react class the answer refuses is not picked (every anim plug asks, wam.cpp's constructor).
    // Every (hero class, react class) pair of the graph's actions and varieties with a react class (the anim plugs at an action's +0x110 and a variety node's +0x40).
    std::vector<std::pair<uint32_t, uint32_t>> animPairs() const;
    void setGuestPlayable(std::function<bool(uint32_t)> playable) { guestPlayable_ = std::move(playable); }
    // The WAMCollisionFinder's world (what its sweeps hit). Without one the finder does not run and every target's record keeps
    // location type 0 (no wall or drop behind it), so no WAMHeroStateType_IntoCollision move is picked.
    void setFinderWorld(World* world) { finderWorld_ = world; }
    // The location type of the finder's record of a ped (0 none, 1 wall, 2 drop, 3 low obstacle; 4 without a record).
    int32_t finderLocation(int ped) const;

    msm2::state::WamPicker& picker() { return *picker_; }
    msm2::wamuser::HeroWAMUser& user() { return user_; }
    msm2::melee::MeleeManager& meleeManager() { return mgr_; }
    HostFinisher& finisher() { return *fin_; }
    msm2::melee::MeleeEnv& meleeEnv();
    // Actors: 0 none; the hero's handle; a ped's handle and transform (MSM2's [actor] object).
    uint32_t heroHandle() const;
    uint64_t actorOf(uint32_t handle) const;
    int pedOf(uint32_t handle) const;
    // An actor event of the stealth takedown's component (0x10f87d0 / 0x10f83c0) to each ped of the move's target list (count at +8, handles from +0): the ped's own
    // Conduits answer it (actor_events.h EnemyActorEvent).
    void sendToTargets(const uint8_t* list, uint32_t hash) const;
    void sendFinisherVictim(uint32_t handle, uint32_t hash, uint8_t b) const;
    const msm2::wamtarget::Transform* transformOf(uint64_t actor) const;
    // MSM2's bounds centre height of an actor (its object +0x40 y above the feet): a ped's, else the hero's standing.
    float boundsCenterHeight(uint64_t actor) const;
    const uint8_t* wamTargetOf(uint64_t actor) const;  // a ped's WAMTarget image (+0x108 / +0x10c flags), null the hero
    // 0xfbb590(user, target actor, &dir, move, noStance): the attack's graph tags on the hero graph g.
    void userAttack(msm2::animgraph::Graph& g, uint64_t target, const uint8_t* dir, uint32_t move, bool noStance);
    // The melee manager's hit window: 0x10b85f0 from window start[1], 0x10b8180 from its end.
    void hitWindowStart();
    void hitWindowEnd();
    // The hero's AnimImpactEventManager (0xae905c0, msm2/anim_impact.h): 0xaf7d50(c, 1); its words as MeleeImpact
    // (false without); its image (null without).
    void impactWindow();
    // AnimImpactEventManager::ApplySounds 0xaf6ac0 for the impact component's impact i (HostWam::requestSent).
    void impactSound(uint32_t i);
    // The damage requests the impact component sent (the move's packet for the target ped, with the request's code (1 the
    // no-target hit, 2 an impact) and the impact index, -1 for none): since the last start().
    struct RequestHit {
        int ped;
        msm2::melee::DamagePacket packet;
        int32_t code, impact;
    };
    const std::vector<RequestHit>& requestHits() const { return requestHits_; }
    uint32_t attackFailed() const { return attackFailed_; }
    void requestSent(const uint8_t* req, int32_t code, int32_t impact, const uint8_t* target);
    // The hit pause of docs/re/hit-pause.md: the hero's HitPause component (the countdown on the real frame time, set from the caller's clock each frame) and the
    // pending list of the targets his hits listed (0xaf64e0). The hero's anim holds while heroHitPaused(); the running move's guests are the peds whose synced reaction
    // answers the hit after the animation solve of the impact's frame (the pause is applied then); any other target answers at once (applied before the solve). The hit
    // peds ask their share through the HitPauseShare interface (EnemyHero::share).
    void setRealDt(float realDt) { realDt_ = realDt; }
    void setGuests(std::vector<int> guests) { guests_ = std::move(guests); }
    bool heroHitPaused() const { return msm2::hitpause::IsPaused(heroPause_); }
    // The hero's AnimRateWindowController (msm2/anim_rate_window.h): the timed sections of a move's clip, from the move start's request (0x3b5da0's 0x108
    // bytes: the anim class, the count, eight sections). It sets the clip's rate every frame before the advance (system 0x3b6d10); the state that plays the
    // move steps it (HostMeleeSynced, the air melee), right before the synced manager's pre-update. The actor has the component from a request (0x3b5da0:
    // 0x28a42c0 when Actor_FindComponent 0x29bd860 finds none) until an update finds no section or another class playing and removes it (0x29ba570: vf8,
    // 0x28a5bb0(actor, component), the handle 0x2ce80c0); the states' lookups then find none, so a move without sections (KnockUp_Attack) gets the rate 1 at
    // its hold, not an earlier move's stored rate (dev/jumptoair-1 5847 .. 5900: the launcher's clip steps 0.0167 s a frame on both sides of its impact,
    // straight after a Combo_Ground_1 with sections).
    void rateWindowStep(msm2::animgraph::Graph& graph, float dt);
    float rateWindowHold();     // the lookup of HeroStateMeleeBase's batch B 0x12497f0: hold = 1 and the stored rate; 1 without the component
    bool rateWindowUnhold();    // the lookups of 0x1248fc0 and vf34 0x1248310: hold = 0; false without the component
    HitPauseShare* pauseShare() { return &share_; }
    bool impact(msm2::state::MeleeImpact* out);
    const uint8_t* impactComponent() const { return impact_ ? impact_->data() : nullptr; }
    // The melee manager's CombatCameraStart (0x103a570) of the move that started: its camera driver key (the move def's +0x394, else the variety's +0x14: the
    // CRC32 of the graph class name, e.g. Kill_v11) and whether the combat camera is forced (the request 0x103bb90 runs). Taken once; the host's finisher
    // camera (anim_camera.h) starts from it.
    struct CameraStart {
        uint32_t driver;
        bool force;
    };
    // The time scale channels the melee manager cleared since the last call (0x2daf240 at a move's start and end: channels 0 and 21).
    std::vector<uint32_t> takeTimeScaleClears() { return std::exchange(timeScaleClears_, {}); }
    // The current move's WAMDamageProperties.KillsTarget (0x10b7090 reads it for the time scale events' channel); false without a move.
    bool moveKills() const;
    // The melee manager's WebLineEventManager component (0x28a42c0 at a move's start, 0x29bd730 at its end), in order since the last call: a start with
    // the move's first two targets (handles, at most 2) or an end.
    struct WebLineOp {
        bool start;
        uint32_t targets[2];
        int32_t count;
    };
    std::vector<WebLineOp> takeWebLineOps() { return std::exchange(webLineOps_, {}); }
    // The same CombatCameraStart for the camera's hit effects (hit_effects.h; 0x103a570 starts them only for a move with a target that resolves), the manager's
    // CombatCameraMoveEnd (0x103b000), and an impact's vibration event 0xaf6f70 and camera shake 0xaf6870 (the impact component's hit confirmation), in order.
    struct HitFxOp {
        enum class Kind : uint8_t { Start, End, Vibration, Shake } kind;
        uint32_t move = 0;             // Start: the move's handle
        const uint8_t* def = nullptr;  // Start: its def (WAMCameraProperties at +0x348)
        uint64_t selector = 0;         // Start: its selector tags
        uint32_t clipClass = 0;        // Start: the hero graph's current instance's class
        msm2::hitfx::StartIn in;       // Start: the clip's events (the camera side is the caller's)
        uint32_t level = 0;            // Vibration: the event's ImpactLevel; Shake: 1..4 the camerashake_meleeimpact config
    };
    std::vector<HitFxOp> takeHitFx() { return std::exchange(hitFx_, {}); }
    // Hero::HeroJustFrameTracker (msm2/just_frame.h, the melee manager's +0x54 component): the timed impacts judged so far. Each one sends the hero
    // HeroTimedImpactEvent (actor_events.h: his Conduits play the perfect-hit sweetener) and marks the impact (0xaf8410). Not hosted, MSM2's: the suit
    // flash (WAMUserConfig.JustFrameMaterial on Spider-Man's suit material) and the web strike's condition 18 (0xfc2f60 on the hero and the target).
    uint32_t timedImpacts() const { return timedImpacts_; }
    bool takeCameraStart(CameraStart* out) {
        if (!cameraStart_) return false;
        *out = *cameraStart_;
        cameraStart_.reset();
        return true;
    }

    struct Engine;
    struct TargetWorld;
    struct UserHost;
    struct Melee;
    struct Impact;

private:
    friend struct Engine;
    friend struct TargetWorld;
    friend struct UserHost;
    friend struct Melee;
    friend struct Impact;
    struct Actor;
    Actor* actor(uint32_t handle) const;
    WamHero& hero_;
    std::array<uint8_t, 0x108> rateRequest_{};  // the move start's request, until the controller takes it
    bool rateRequested_ = false;
    msm2::anim::RateWindows rateWin_{};
    bool rateOn_ = false;  // the actor has the component
    WamRanged* ranged_ = nullptr;
    std::function<bool(uint32_t)> guestPlayable_;
    msm2::wam::Graph graph_;
    std::vector<uint8_t> meleeCfg_;                  // the HeroMeleeConfig image the context's +0x18 points at
    msm2::wamtarget::MeleeConfig meleeConfig_{};     // its ranges and input accuracy for the target picker
    std::unordered_map<const void*, const uint8_t*> typeInfo_;  // def objects -> their type info (base chain)
    bool takedown_ = false;  // the takedown component's +0x15a0 bit 0 (HostWam::Melee::StealthTakedownStart / End)
    std::vector<std::unique_ptr<uint8_t[]>> defaultStateTypes_;  // the default HeroStateType (Synced) of the actions that author none
    std::optional<CameraStart> cameraStart_;  // the last CombatCameraStart not yet taken
    std::vector<HitFxOp> hitFx_;              // the hit effects' starts, ends, vibration events and shakes not yet taken
    void hitFxStart(uint32_t move, const msm2::wam::WamMove& m);
    void impactFx(uint32_t impact);
    std::vector<WebLineOp> webLineOps_;       // the melee manager's WebLineEventManager starts and ends not yet taken
    uint32_t webLineHandle_ = 0, webLineSerial_ = 0;
    std::vector<uint32_t> timeScaleClears_;   // the manager's TimeScaleClear channels not yet taken
    std::unique_ptr<Engine> engine_;
    std::unique_ptr<TargetWorld> targets_;
    std::unique_ptr<UserHost> userHost_;
    std::unique_ptr<Melee> melee_;
    std::unique_ptr<msm2::wam::Instance> inst_;
    std::vector<msm2::wam::Instance::Step> trace_;  // inst_'s handler trace (takeWamStarts)
    std::unique_ptr<msm2::wam::WamSystem> sys_;
    std::unique_ptr<msm2::state::WamPicker> picker_;
    msm2::wamuser::HeroWAMUser user_{};
    msm2::wamuser::ComboTagTracker tags_{};
    std::unique_ptr<HostFinisher> fin_;              // the peds' finisher trackers and the hero's focus bars
    std::unique_ptr<msm2::wamtarget::Picker> tpick_;
    std::vector<uint8_t> finder_;                    // WAMCollisionFinder [picker +0x50] (records +0x50, 8 x 0x1b0)
    World* finderWorld_ = nullptr;
    struct FinderJob {
        bool hit;
        float fraction;
        RayHit at;
    };
    std::unordered_map<uint32_t, FinderJob> finderJobs_;  // the finder's sweeps by handle, from their issue to the next frame's read
    uint32_t nextFinderJob_ = 1;
    struct FinderEngine;
    void finderRead();
    void finderIssue();
    msm2::melee::MeleeManager mgr_{};
    std::unique_ptr<Impact> impactEnv_;
    std::unique_ptr<msm2::animimpact::Component> impact_;  // added by a move start's 0x10b6d60, removed by the next
    uint32_t impactHandle_ = 0, impactSerial_ = 0;
    std::vector<WamHit> hits_;
    std::vector<WamHit> startHits_;
    std::vector<WamHit> moveHits_;          // the packets the current move's start sent (a copy of startHits_)
    std::vector<RequestHit> requestHits_;
    uint32_t attackFailed_ = 0;
    alignas(8) std::array<uint8_t, msm2::justframe::kSize> justFrame_{};
    uint32_t timedImpacts_ = 0;
    struct JustFrameEnv;
    void justFrameTick();
    PickLog pickLog_;
    bool delivering_ = false;  // inside deliverDamage (0x10b7ff0): its packets are the peds' hits
    double now_ = 0, inputNow_ = 0;
    float dt_ = 0, realDt_ = 0;
    msm2::hitpause::Component heroPause_;  // 0x342a450's component of the hero
    msm2::hitpause::Component stagedPause_;  // the pause of a synced impact, applied to heroPause_ at the start of the next frame
    // Impacts on targets that are no synced guest, answered at the next frame's update (the target's own state answers before that frame's anim solve,
    // dev/hitpause-1 3571): the impact and the target's handle.
    std::vector<std::pair<uint32_t, uint32_t>> lateAnswers_;
    void answer(uint32_t impact, const Actor& target);
    msm2::hitpause::Pending pausePending_;   // the manager's list of hit targets waiting for their share (mgr +0x118c)
    std::vector<int> guests_;                // the running synced move's guest peds
    uint32_t pauseStamp_ = 0;                // the frame counter 0xc10e6f4 the pending list stamps
    void hitPause(uint32_t impact, const Actor& target);
    struct Share final : HitPauseShare {
        explicit Share(HostWam& o) : o(o) {}
        float take(int ped) override;
        HostWam& o;
    } share_{*this};
    std::vector<std::unique_ptr<Actor>> actors_;     // [0] the hero, then this frame's peds
    std::unordered_map<int, uint32_t> pedHandles_;   // a ped keeps its handle while it is listed
    std::unordered_map<int, msm2::wamuser::ComboTagTracker> pedTags_;  // the peds' WAMComboTagTrackers
    uint32_t nextHandle_ = 2;
    uint32_t markerSerial_ = 0;                      // the lock markers' effect ids (SpawnMarker)
};

}  // namespace msm2host
