// The RB web shooter on the host (webshooter.h).
#include "webshooter.h"

#include <utility>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "actor_events.h"
#include "air.h"
#include "coords.h"
#include "finisher_feel.h"
#include "msm2/hero_timescale.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/pose.h"
#include "msm2/shot_motion.h"
#include "msm2/state_direction.h"
#include "msm2/state_air_fire.h"
#include "msm2/state_stationary_fire.h"
#include "msm2/state_weapon_fire.h"
#include "msm2/status_tracker.h"
#include "msm2/buttons.h"
#include "msm2/weapon_firing.h"
#include "msm2/weapon_manager.h"
#include "msm2/weapon_poll.h"
#include "msm2/weapon_web_shooter.h"
#include "msm2/web_shooter_config.h"
#include "ported.h"
#include "msm2/wall_hit.h"
#include "msm2/wall_trajectory.h"
#include "rangedtarget.h"
#include "tminput.h"
#include "wam.h"
#include "webstrike.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace sh = msm2::shot;
namespace st = msm2::state;
namespace wp = msm2::weapon;
namespace tsc = msm2::timescale;
namespace ws = msm2::status;

namespace {
// The stand-in's range (the WAM's ped radius, Ported kWamPedRadius) and the cosine of its half angle around the camera's forward.

constexpr uint32_t kTargetWebbedEvent = 0x83b14904;  // TargetWebbedEvent (enm_aud_shared: WPN_Web_FullyWebbed)
// The shot's own sounds (docs/log/claude-audio-combat.md round nine; the shot actor's Conduit, dev/rbaudio-1): ProjectileFlyingStartEvent at the shot's creation
// (WPN_gdgt_webShooter_bullet_shoot), HeroGadgetVibrationEvent on the hero a frame later (HAP_Hero_WPN_Web_Shoot_Switch, the hand's pan switch), and at the hit's
// delivery (the frame after the hit, with the damage event) WebShooterSplashZoneEvent on the third hit in a row at one enemy (Splash, Burst) then
// WebProjectileHitEvent (WPN_gdgt_webShooter_bullet_impact with the surface's Material; kNone on an enemy).
constexpr uint32_t kProjectileFlyingStartEvent = 0x80f6a3ca, kHeroGadgetVibrationEvent = 0x2c44349e, kWebProjectileHitEvent = 0x1690ac31, kWebShooterSplashZoneEvent = 0x796ffa85;
constexpr uint32_t kFireTypeWebShooter = 3;  // enum 0x9f5570f1 (kWebShooter)
constexpr int kSplashHits = 3;               // WebShooterSplashZonePerk::RegisterHit 0x159f8a0 raises its event on the third consecutive hit at one target (docs/re/web-shooter.md)
constexpr uint32_t kStationaryTypeId = 0x9e52a28e;  // u32 global 0xb25242c, as dev/webshot-3's requests have it
constexpr uint32_t kCombatLocation = 0x3b8958d4;    // the graph tag 0xfbb0a0 sets
constexpr uint32_t kWeaponHandle = 1;               // the host's one weapon (the web shooter) and its object
constexpr uint64_t kWeapon = 1;
constexpr uint64_t kFiring = 1;                     // the HeroWeaponStateFiring component while a fire runs
constexpr uint32_t kButtonCacheClass = 0xb21fc70, kManagerLocalClass = 0xb224210, kFiringClass = 0xb2639b0;
constexpr uint32_t kAirFireTypeId = 0x2d98316e;  // u32 global 0xb23935c, as dev/airfire-1's requests have it
// HeroWAMUser +0x120: the window of the Firing-start counter +0x11c (listener 0xfba320).
constexpr double kChargeWindow = 2.0;
// HomingShotMotion's values on the first web shot of dev/webshot-2 (the motion's +0x358 and +0x37c at vf51): the
// class's own, not authored in the install's config.
constexpr float kBreakoffAngle = 45.0f, kTurnRate = 30.0f;
// The aim point in the target's frame of the same shots (motion +0x338): the head.
constexpr Vec3 kAimOffset{0.03f, 1.28f, -0.06f};

[[noreturn]] void unhosted(const char* what) {
    throw std::logic_error(std::string("HeroStateStationaryFire: ") + what + " is not hosted");
}

Vec3 point(const Mat4& m, Vec3 p) {
    return {m.r[0].x * p.x + m.r[1].x * p.y + m.r[2].x * p.z + m.r[3].x,
            m.r[0].y * p.x + m.r[1].y * p.y + m.r[2].y * p.z + m.r[3].y,
            m.r[0].z * p.x + m.r[1].z * p.y + m.r[2].z * p.z + m.r[3].z};
}

constexpr uint32_t kHeroSource = 1;      // the hero's HeroCharacter +0x1c: the source id of his hits
constexpr uint32_t kStatusWebbedImpact = 0xda8cf860;  // the damage hash of the web status's impact event (the reaction the wall check belongs to)
constexpr uint32_t kFirstEffect = 0x1000;  // the web effects' handles count from here
constexpr float kNeverWebbed = -100.0f;    // the tracker's +0x428 before its first effect (dev/webshot-3)
// The wall check of the web impact's reaction, as BehaviorBotReactGraph 0x4aecf0 sets it up for a light wall type (read; not ported):
// - the distance: the bot config's ImpactWebDistToWallStuck when the type allows the stick and the bot is webbed, at least the event's WallStickDistance (0xbe0a00: the
//   shot's custom data 0xe4844dab, ShotWebShooterPrius.WallStickDistance), "without the body radius, which is added" (0x4aefe0, not read). The install authors that
//   distance for the charged blast (2.5) and not for the plain shot, whose event carries 1.0 in the takes: ShotWebShooterPrius's SetDefaults value. The takes'
//   feature carries the velocity 21.97 m/s, 1.45 m over the check's look-ahead of 0.066 s: kBodyRadius is that 1.45 less the 1.0, a STAND-IN for the radius, used
//   as the mover's radius word (+0x78) of the probes too;
// - the window +0x3b8: the type's MaxDuration, or 0.1 s (the constant 0x52f7de8) when it has none; its Delay +0x3b4 (0). The hunter's react graph authors no
//   WallHitReactionType on its StatusWebbedImpact knock-back node (the holder at +0xf0 of the node's definition is null), so the type is the class's own: light, the
//   stick allowed, no delay, the 0.1 s window (the takes: types 1 / 0 / 1, delay 0, 0.083 s left at the call).
// - the call: the wall check 0x4b2810 is the second step of the reaction kind's update (0x4bfa40 -> the behavior's vf12 0x4a8e00, ported: msm2/wall_hit.h
//   ReactKindUpdate) on every update of the behavior, after the step that starts a pending reaction (vf14) and only when that started none. dev/webshot-4 frames
//   3996 -> 3998 and dev/webshot-5 4117 -> 4119: on the effect's frame E the shot's own event starts a BotStateHitReactGame; on E + 1 the update's vf14 starts
//   the StatusWebbedImpact reaction (react_pick -> react_exec answers 1: the wall words' setup), so that update asks no wall check; on E + 2 vf14 starts nothing
//   and the check comes with one dt of the window spent, and its wall stick request moves the bot to BotStateWallStuck on that frame. The takes have no
//   reaction whose first check finds no wall: that MSM2 asks again on every later update of the window is the disassembly's, not a take's.
constexpr float kBodyRadius = 0.45f;
constexpr float kLookAhead = 0.066f;   // the f32 global 0x991f9c8 (its value in the image): the trajectory check's look-ahead time
constexpr float kChestHeight = 1.2f;   // STAND-IN where the World has no igLoc_chest bone for the ped
const uint32_t kChestLocator = msm2::assets::NameHash("igLoc_chest");  // 0x33e832a0
// OURS (the one-hit rule, AGENTS.md; the lead, 2026-10-13): a web shot is never the hit that kills, MSM2's shot only webs (no damage, the status amount). A web's knock-out is
// the webbed state, at the tracker's effect start: a ped webbed with a wall behind it is BotStateWallStuck's, whose OnEnter queues MSM2's own kill (0x896610); a ped webbed
// with no wall is webbed down and takes the final blow there (World::hitPed after World::webbed: GTA has no knocked-out ped; in MSM2 it struggles free when the effect's
// 4 s end, which one_hit 0 keeps).

// The actor record the ported code reads in place: +0 its object (the world matrix: the facing at +0x20, the position
// at +0x30), +8 / +0xc the handle's parts (PackHandle), +0x58 the component list, +0x88 the selector (0: the list).
void actorRecord(uint8_t* rec, const Mat4* object, uint32_t handle) {
    std::memset(rec, 0, 0x90);
    std::memcpy(rec, &object, 8);
    const uint16_t hi = uint16_t(handle >> 20 & 0x7ff);
    const uint32_t lo = handle & 0xfffff;
    std::memcpy(rec + 8, &hi, 2);
    std::memcpy(rec + 0xc, &lo, 4);
}

// A ped's web status: MSM2's StatusEffectTrackerWebbed (port/status) and the objects it reads.
struct WebTarget {
    ws::Tracker t{};                  // first: the env finds the target from its tracker
    alignas(8) uint8_t actor[0x90]{}; // its actor record
    Mat4 object{};
    alignas(8) uint8_t bot[0x20]{};   // its Bot component
    // The StatusEffectWebbed it has (+0x1c its handle, +0x48 the source, +0x50 the time left, +0x54 its length).
    // STAND-IN: the effect's own code (vf16 0x16e6510 and the effect) is not ported; the host keeps its end.
    alignas(8) uint8_t effect[0x60]{};
    double effectEnd = -1.0;
    // The web impact's reaction on the bot (BehaviorBotReactGraph's kind 8) while its wall window is open. kStarting: the bot host started it with the effect;
    // MSM2's behavior starts it in its next update (vf14 runs the result the StatusWebbedImpact event's react graph run left), the update that asks no wall check.
    enum class React : uint8_t { kNone, kStarting, kRunning } react = React::kNone;
    float wallDelay = 0.0f, wallWindow = 0.0f;  // the reaction's wall words (behavior +0x3b4 / +0x3b8) as 0x4aecf0 sets them and the update's head counts them down
    uint8_t wallTypes[3]{};           // behavior +0x3b0 .. +0x3b2 of that setup (light, heavy, the light type's AllowWallStick)
    // The bot's WallHitTrajectoryCheck (msm2/wall_trajectory.h), kept while the wall window is open as MSM2 keeps the component: the reaction's setup seeds it by
    // distance, the behavior's per-frame call after its update issues the probes (with the default seed, the bot's own motion, on a frame nothing seeded), and
    // the probes' answers are read at the start of the next frame (dev/webopen-1: traj_results, the behavior's update with the query, traj_update with
    // traj_default and traj_issue, in that order on every frame of a window).
    alignas(8) uint8_t finder[0x748]{};
    struct Probe {
        bool hit;
        float fraction;
        Vec3 normal, pos;
    };
    std::vector<Probe> probes;        // a collision query's handle is its index + 1
    Vec3 lastPos{}, vel{};            // the ped's place on the last status frame and its move since, per second (the default seed's velocity)
    bool placed = false;
    int ped = 0;
    Vec3 dir{};                       // the last shot's direction
};

// A queued DamageEvent (delivered on the next frame, as MSM2's queue does) with its status entries.
struct WebEvent {
    sh::DamageEvent e{};              // first: the env finds the entries from the event
    alignas(8) uint8_t entries[2][0x38]{};
    int ped = 0;
};

// A shot in flight: HomingShotMotion's words (the ported step reads them in place) and the shot's position.
struct Shot {
    alignas(8) uint8_t motion[sizeof(sh::HomingMotion)]{};
    Vec3 pos{}, from{}, origin{};
    bool right = true;    // the hand that fired (the drawer's start point is that hand's web shooter)
    uint32_t id = 0;      // the number the renderer knows it by (webshot.h); also its sound object (ActorEvent::shot)
    int target = 0;       // the ped it homes on (0: none)
    bool created = true;  // on its creation frame: steered (vf53), not moved (MSM2's first homing_update 0x3625d60 is the frame after: dev/webshot-5 4108 -> 4109)
    float travelled = 0;  // metres
    float status = 0;     // the hit's StatusAmount
    sh::HomingMotion& m() { return *reinterpret_cast<sh::HomingMotion*>(motion); }
};

}  // namespace

struct HostWebShooter::Impl {
    std::vector<HostWebShooter::WallStick> wallSticks;  // HostWebShooter::takeWallSticks
    std::map<int, HostWebShooter::WallStick> pendingSticks;  // requested; the blanket's record follows when the wall state creates its web patch
    std::vector<int> webbedOpen;                        // HostWebShooter::takeWebbedOpen
    std::vector<HostWebShooter::WebHit> webHits;        // HostWebShooter::takeWebHits
    // The shots' sounds (the shot's sound object is its id, Shot::id): the hand's vibration due a frame after the shot, the hits whose sounds go with the next frame's events, the splash perk's
    // consecutive hits (the target and the count).
    int vibrationDue = 0;
    bool vibrationLeft = false;
    struct HitSound {
        uint32_t shot;
        Vec3 at;
        int material;  // the Material enum (the surface's; 0 kNone on an enemy)
        int ped;       // the enemy struck, 0: the map
    };
    std::vector<HitSound> hitSounds;
    int splashPed = 0, splashHits = 0;
    wp::WebShooterConfig cfg;
    wp::WeaponManager mgr{};
    st::WeaponTmWords tmWords{};
    st::StationaryFireProc proc{};
    st::StationaryFireLocal local{};
    const WebShooterFrame* f = nullptr;
    bool active = false, requested = false;
    st::StationaryFireData request{};
    double entered = 0;     // the state's entry time (0x3673d70's base)
    // STAND-IN (webshooter.h): the weapon's `ammo` charges and the last shot's time.
    float ammo = 0;
    double lastShot = -1e9;
    // The weapon as the ported poll reads it (msm2/weapon_poll.h): its object's words (the trigger slots' states from +0x188, all idle: the fire's own slot state 3 is
    // set and left between two polls in dev/webtap-1; +0x5bc its handle; +0x6d8 the burst counter, 0: bursts of one), the install's trigger definitions as MSM2's
    // objects hold them, and the driver's three words.
    alignas(8) uint8_t weaponObj[0x700]{};
    std::vector<std::array<uint8_t, 0xa8>> modes;
    // HeroWeaponStateFiring (msm2/weapon_firing.h): whether the component exists, its 0x1a0 bytes, its entry time (the state's own clock, 0x3673d70), the Local's
    // words (the poll's three among them) and the fire animation's entity as the state reads and writes it (+8 flags, +0x404 the rate).
    bool firing = false;
    alignas(8) uint8_t firingState[wp::kFiringSize]{};
    double firingEntered = 0;
    wp::FiringLocal firingLocal{};
    wp::PollWords& poll = firingLocal.words;
    // The animations' entities the ported animation code reads and writes (msm2/weapon_firing.h FiringAnimEnv), as images of the hero graph's instances by handle.
    std::unordered_map<uint32_t, std::array<uint8_t, 0x440>> entities;
    bool rightHand = true;
    std::vector<Shot> shots;
    std::vector<WebShot> flying;
    uint32_t nextShot = 0;
    // HeroStateAirFire's weapon side: the request, whether the state runs, HeroWAMUser's counter and its window's end, and the last frame given (the state
    // calls reach the weapon between the frames' own calls).
    st::AirFireData airData{};
    bool airRequested = false, airAllowed = false, airActive = false;
    double chargeUntil = -1;
    // The hero's time scale (msm2/hero_timescale.h): HeroTimeScaleManager [cache+0xb0] (every record off and +0x220 = -1, as 0x11002f0 / 0x1100440 / 0x1100670
    // leave it: those are not read further), the melee system's air assist words, the ActorTimeScaleMatchRealTime component while it exists, and the hero actor's
    // requested (+0x94) and applied (+0x90) time scale. The system is FinisherFeel's, known from the frame's heroTimeScale() on.
    alignas(16) tsc::HeroManager heroTime{};
    tsc::AirAssist airAssist{};
    alignas(16) tsc::Match match{};
    bool matchLive = false, watchStarted = false;
    float actorRequested = 1.0f, actorScale = 1.0f;
    FinisherFeel* feel = nullptr;
    void resetHeroTime() {
        const int32_t channel = heroTime.at<int32_t>(tsc::HeroManager::kChannel);
        if (feel && channel >= 0) feel->channelClear(uint32_t(channel));  // a slow motion cut off: its channel back at 1
        // The channel watcher's memory (0x11009b0, +0x13c .. +0x21c) outlives a reset: a channel still slowed announced its fall already. STAND-IN: its first
        // state (the constructor's, not read) is every channel's scale 1.0 with no announcement, the state of a system at rest.
        constexpr size_t kWatch = tsc::kWatchBase, kWatchEnd = kWatch + 8 * tsc::kChannels;
        uint8_t watch[kWatchEnd - kWatch];
        std::memcpy(watch, heroTime.b + kWatch, sizeof watch);
        std::memset(heroTime.b, 0, sizeof heroTime.b);
        if (watchStarted) std::memcpy(heroTime.b + kWatch, watch, sizeof watch);
        else
            for (int c = 0; c < tsc::kChannels; ++c) heroTime.at<float>(kWatch + 8 * size_t(c)) = 1.0f;
        watchStarted = true;
        heroTime.at<int32_t>(tsc::HeroManager::kChannel) = -1;
        airAssist = {};
        matchLive = false;
        actorRequested = actorScale = 1.0f;
    }
    // HeroTimeScaleManager's engine calls. STAND-INs: HeroWAMUser's +0x16c bit 2 (what sets it is not read) is clear; record 3 (a target's) is never started.
    struct HeroTimeEnv final : tsc::HeroManagerEnv {
        Impl& o;
        float worldDt;
        HeroTimeEnv(Impl& i, float world) : o(i), worldDt(world) {}
        float ActorScale() override { return o.actorScale; }
        double SimDt() override { return worldDt; }
        bool Target3Gone(uint32_t) override { unhosted("HeroTimeScaleManager's record 3"); }
        uint8_t UserFlags() override { return 0; }
        bool MatchSet(float hero, bool atLeastOne) override {
            if (!o.matchLive) return false;
            o.match.at<float>(tsc::Match::kScale) = hero;
            o.match.b[tsc::Match::kAtLeastOne] = atLeastOne;
            return true;
        }
        // The component from its prius (vf0 0x3368270 over 0x3367d90; the prius' defaults 0x3823f50: MaxTime -1, BlendOutTime 0).
        uint32_t MatchCreate(float hero, bool atLeastOne) override {
            std::memset(o.match.b, 0, sizeof o.match.b);
            o.match.at<float>(tsc::Match::kMaxTime) = -1.0f;
            o.match.at<float>(tsc::Match::kScale) = hero;
            o.match.b[tsc::Match::kAtLeastOne] = atLeastOne;
            o.matchLive = true;
            return 1;
        }
        // 0x29bd730: the component goes, its release vf3 0x3367dd0 gives the actor 1.0 (that the handle is cleared is assumed, not read).
        void MatchRemove() override {
            o.matchLive = false;
            o.heroTime.at<uint32_t>(tsc::HeroManager::kMatch) = 0;
            tsc::SetActorTimeScale(&o.actorRequested, 1.0f);
        }
        void ChannelClear(uint32_t channel) override { o.feel->channelClear(channel); }
        void ChannelSet(uint32_t channel, float scale, int32_t type) override { o.feel->channelSet(channel, scale, type); }
    };
    uint32_t chargeCount = 0;
    WebShooterFrame cur{};
    // The peds' web status and the hero as the trackers see him.
    const ws::WebbedConfig& webbedCfg;
    std::map<int, std::unique_ptr<WebTarget>> targets;
    std::vector<std::unique_ptr<WebEvent>> queued;
    alignas(8) uint8_t heroActor[0x90]{};
    Mat4 heroObject{};
    alignas(8) uint8_t heroComp[0x20]{};  // his HeroCharacter: +0x10 the actor, +0x1c the source id
    uint32_t nextEffect = kFirstEffect;
    uint32_t rng = 0x2545f491u;

    // The frame of the running call: the hooks re-enter (the window's TM +0x688 asks transition() inside check()).
    struct Use {
        Impl& m;
        const WebShooterFrame* prev;
        Use(Impl& i, const WebShooterFrame& f) : m(i), prev(i.f) { m.f = &f; }
        ~Use() { m.f = prev; }
    };

    Impl(const wp::WebShooterConfig& c, const ws::WebbedConfig& w) : cfg(c), webbedCfg(w) {
        if (cfg.shots.empty() || !(cfg.shots[0].flightSpeed > 0.0f) || !(cfg.maxAmmo > 0.0f))
            throw std::runtime_error("web shooter: the install's config has no default shot, FlightSpeed or MaxAmmo");
        ammo = cfg.maxAmmo;
        for (const wp::WebShooterTrigger& t : cfg.triggers) modes.push_back(t.Image());
        resetWeapon();
    }
    void resetWeapon() {
        std::memset(weaponObj, 0, sizeof weaponObj);
        for (size_t i = 0; i < modes.size(); ++i) weaponObj[0x188 + i * 0x38] = 1;
        const uint32_t handle = kWeaponHandle;
        std::memcpy(weaponObj + 0x5bc, &handle, 4);
        const float noFireTime = -1.0f;  // the weapon's own fire time: none, so HeroWeaponStateFiring takes HeroGadgetConfig's (STAND-IN: the takes' 0.0333 s)
        std::memcpy(weaponObj + 0x6bc, &noFireTime, 4);
        poll = {0, 0, 0xffffffffu};
        mgr = {};
        mgr.mode = 3;  // the manager's idle mode: the weapon transition asks for it (0x112d0b0: WeaponMode == 3) and the fire states' batch sets it back
        mgr.f858 = mgr.f85c = 1.0f;  // the two hands' cooldowns as running: 0x115db00 hands the stored trigger out as it is (its switch to the other hand's trigger is not hosted)
    }

    ag::Graph& g() { return f->anim->heroGraph(); }
    st::TransitionWindow& window() { return *reinterpret_cast<st::TransitionWindow*>(local.timer); }
    Vec3 heroPos() const { return row(f->hero, 3); }

    // The shot's target is the aim manager's pick of type 3 (kGadget) on MSM2's pipeline (rangedtarget.h): the pick HTM +0x5b0 / +0x5b8 (the wall crawl's fire transitions
    // 0x1126ca0 / 0x1126e50) read through 0x10481a0(aim, 3, 1). Where the ground and air shots' message gets its target (WeaponWebShooter vf43 0x1886dd0) is not traced, and
    // the aim modes' picks (0x10daec0 / 0x10dba30: LT held) are not ported: the host's pipeline always runs in aim mode 0.
    const WorldPed* rangedTarget() {
        const uint32_t handle = f->ranged->aimTarget(3);
        const uint64_t a = handle ? f->wam->actorOf(handle) : 0;
        const WorldPed* p = a ? f->wam->pedInfo(a) : nullptr;
        return p && !p->dead ? p : nullptr;
    }
    const WorldPed* ped(int entity) {
        const uint32_t handle = f->wam->pedHandle(entity);
        const uint64_t a = handle ? f->wam->actorOf(handle) : 0;
        return a ? f->wam->pedInfo(a) : nullptr;
    }
    // The point a shot is aimed at: the target's aim point, else 20 m along the camera's forward from the hero's chest.
    Vec3 aimPoint(const WorldPed* t) {
        if (t) return point(t->m, kAimOffset);
        const Vec3 fwd = row(f->camera, 2), h = heroPos();
        return {h.x + fwd.x * 20.0f, h.y + 1.3f + fwd.y * 20.0f, h.z + fwd.z * 20.0f};
    }
    // igLoc_RT_webEnd / igLoc_LF_webEnd of the hero's pose (the web lines' hand points, host.cpp handLocators).
    Vec3 hand(bool right) {
        const msm2::pose::Pose* pose = f->anim->ikPose();
        if (!pose) unhosted("a shot before the hero graph's first pose");
        const uint32_t loc = msm2::assets::NameHash(right ? "igLoc_RT_webEnd" : "igLoc_LF_webEnd");
        return row(msm2::Mul(pose->Locator(f->anim->heroRig(), loc), f->hero), 3);
    }

    // ---- HeroWeaponManagerLocal's engine calls
    struct ManagerEnv final : wp::WeaponManagerEnv {
        Impl& o;
        explicit ManagerEnv(Impl& i) : o(i) {}
        uint64_t WeaponOf(uint32_t handle) override { return handle == kWeaponHandle ? kWeapon : 0; }
        // The web shooter's slots are of one kind and are not stepped (0x115db00's cooldown branch needs +0x858 / +0x85c
        // at 0 and a second compatible slot).
        bool SlotKind(uint64_t, uint32_t, uint32_t*) override { return false; }
        uint32_t SlotCount(uint64_t) override { return 1; }
        bool SlotsCompatible(uint64_t, uint32_t, uint32_t) override { return false; }
        uint32_t Frame() override { return o.f->frame; }
        uint64_t TimeBits() override { return __builtin_bit_cast(uint64_t, o.f->now); }
        bool HasObj60() override { return false; }   // no HeroAbilityLock veto 0x13 on the host's fire
        bool Obj60Vf70(uint32_t) override { return false; }
        bool HasObj120() override { return false; }
        uint32_t Obj120F68() override { return 0; }
        uint64_t FiringComp() override { return o.firing ? kFiring : 0; }
        uint8_t FiringF194(uint64_t) override { return o.firingState[0x194]; }
        float FiringF17c(uint64_t) override {
            float over;
            std::memcpy(&over, o.firingState + 0x17c, 4);
            return o.active || o.airActive ? over : 0.0f;
        }
        float FiringTime(uint64_t) override { return float(o.f->now - o.firingEntered); }
    };

    // ---- the weapon between the button and the Firing state: the trigger loop (WeaponGame vf21 0x1858060), the try-fire (WeaponWebShooter vf22 0x1886870 / WeaponBase
    // vf22 0x3732fd0), the input read (vf92 0x1886a60 / 0x1859a30), can-fire (vf87 0x1857a80) and the charge test (vf50 0x1857c40), all ported; the host's answers below.
    struct InputEnv final : wp::WeaponInputEnv {
        Impl& o;
        explicit InputEnv(Impl& i) : o(i) {}
        const msm2::input::ButtonCache& cache() { return o.f->input->cache(); }
        const uint8_t* User() override { return o.heroActor; }
        const uint8_t* FindComponent(const uint8_t*, uint32_t cls) override {
            if (cls == kButtonCacheClass) return reinterpret_cast<const uint8_t*>(&cache());
            if (cls == kManagerLocalClass) return reinterpret_cast<const uint8_t*>(&o.mgr);  // +0x934 bit 4 (the gadget buttons' poll) is read
            if (cls == kFiringClass) return o.firing ? reinterpret_cast<const uint8_t*>(&o.mgr) : nullptr;  // only its presence is read
            unhosted("a component of the weapon's user");
        }
        // The weapon manager's forced fire (0x115df10 / 0x115de80 on the component of weapon +0x5c8) is not ported: STAND-IN, none, so byte 0 is the button's.
        const uint8_t* ManagerComponent(const uint8_t*) override { return nullptr; }
        uint32_t ManagerSlot(const uint8_t*, uint64_t) override { unhosted("the weapon manager's slot"); }
        bool ManagerFiresA(const uint8_t*, uint32_t) override { unhosted("the weapon manager's forced fire"); }
        bool ManagerFiresB(const uint8_t*, uint32_t) override { unhosted("the weapon manager's forced fire"); }
        bool Pressed(const uint8_t*, uint32_t button, float window, bool sinceDown) override { return o.f->input->pressed(button, window, false, sinceDown); }
        bool Held(const uint8_t*, uint32_t button, float minHold, float maxAge) override {
            return msm2::input::ButtonHeld(cache(), button, minHold, maxAge, false, false, o.f->input->now());
        }
        bool Tapped(const uint8_t*, uint32_t button, float window, float maxHold) override { return o.f->input->tapped(button, window, maxHold); }
        float TapMaxHold() override { return o.cfg.tapMaxHoldTime; }  // WeaponSettings.TapMaxHoldTime (.data 0xc27a008), from the install
        // WeaponBase vf92 0x3734fa0 (a trigger without a button: the perfect dodge shots, fired by code) is not ported: STAND-IN, no input.
        void BaseReadInputs(uint8_t out[4], const uint8_t*, float, const uint8_t*) override { std::memset(out, 0, 4); }
    };
    struct TriggerEnv final : wp::FireAllEnv, wp::TryFireEnv, wp::WeaponGameEnv {
        Impl& o;
        wp::PollButton* table = nullptr;
        explicit TriggerEnv(Impl& i) : o(i) {}
        const uint8_t* mode(uint32_t i) { return o.modes.at(i).data(); }
        static uint32_t u32(const uint8_t* p, size_t off) {
            uint32_t v;
            std::memcpy(&v, p + off, 4);
            return v;
        }
        // FireAllEnv
        bool HasManager() override { return true; }
        // 0x115bae0 (the hand by the side the aim point is on, or the other hand than the last within a time; not ported): STAND-IN, the hands take turns.
        uint32_t Hand() override { return o.rightHand ? 0u : 1u; }
        bool HasConfig() override { return true; }
        uint32_t ModeCount() override { return uint32_t(o.modes.size()); }
        uint8_t ConfigF140() override { return 0; }  // read only for a slot in a state above 2: the host's slots stay idle
        uint32_t TriggerKind(uint32_t i) override { return u32(mode(i), 0xc); }  // vf62 0x3734490: the definition's TriggerType
        const uint8_t* ModeDef(uint32_t i) override { return mode(i); }
        bool TryFire(uint64_t input, float f, uint32_t i, uint32_t out[2]) override { return wp::WebShooterTryFire(o.weaponObj, input, f, i, out, *this); }
        uint32_t ModeTotal() override { return ModeCount(); }
        const uint8_t* Mode(uint32_t i) override { return mode(i); }
        int32_t ChargedIndex(bool, uint32_t) override { unhosted("the charged trigger's index (vf106)"); }
        void ChargedEvent(int32_t) override { unhosted("the charged trigger's event"); }
        // TryFireEnv
        void ReadInputs(uint8_t out[4], uint64_t input, float f, const uint8_t* mode) override {
            // WeaponWebShooter's own read 0x1886a60 answers only for a burst's later shots (the counter +0x6d8, 0 here), else it is WeaponGame's.
            struct Own final : wp::WebShooterInputEnv {
                Impl& o;
                uint8_t* out;
                const uint8_t* input;
                float f;
                const uint8_t* mode;
                Own(Impl& i, uint8_t* b, const uint8_t* in, float w, const uint8_t* m) : o(i), out(b), input(in), f(w), mode(m) {}
                uint64_t User() override { return 1; }
                uint64_t ManagerComponent(uint64_t) override { return 1; }
                bool ComponentVf108(uint64_t) override {
                    ManagerEnv me(o);
                    return wp::CanFire(o.mgr, me);
                }
                double Now() override { return o.f->now; }
                void BaseReadInputs(uint32_t*) override {
                    InputEnv ie(o);
                    wp::WeaponGameReadInputs(o.weaponObj, out, input, f, mode, ie);
                }
            } own(o, out, reinterpret_cast<const uint8_t*>(input), f, mode);
            uint32_t word = 0;
            wp::WebShooterReadInputs(*reinterpret_cast<wp::WebShooterTap*>(o.weaponObj), u32(mode, 8), &word, own);
            if (o.weaponObj[0x6d8] != 0) std::memcpy(out, &word, 4);
        }
        bool CanFire(const uint8_t* mode) override { return wp::WeaponGameCanFire(mode, *this); }
        void Refused(const uint8_t*) override {}   // vf85 0x1859ed0 (the refused shot's feedback), not ported
        bool ChargeTest(float amount, uint32_t index) override { return wp::WeaponGameChargeTest(o.weaponObj, amount, index, *this); }
        void ChargeRefused(uint32_t) override {}   // vf89 0x1859800 (the empty shooter's feedback), not ported
        void Cancel(uint32_t) override {}          // vf26 0x3733600: nothing of a charge-up to cancel here
        bool Vf76(bool) override { unhosted("a multipress trigger"); }
        bool Vf77() override { unhosted("a multipress trigger"); }
        bool Vf79(uint8_t) override { unhosted("a charge-up trigger"); }
        bool Vf80(uint8_t, uint8_t, uint8_t) override { unhosted("a charge-up trigger"); }
        bool Vf81(uint8_t, uint8_t) override { unhosted("a charge-up trigger"); }
        bool FireDisabled() override { return false; }
        void SetSlotState(uint32_t, uint8_t) override { unhosted("a charge-up trigger's slot state"); }
        // WeaponGameEnv. STAND-INs: the aim mode component of weapon +0x688 (asked only for triggers with the aim mode flags: none here); WeaponBase's can-fire
        // 0x3734bc0 (not ported; it answers 1 on every call of the weapon in dev/webtap-1); the charges: one per shot (0x185a720 with AmmoConsumption -1) out of
        // the host's counter (vf49; the ammo object and its recharge are not ported). WeaponSettings.InfiniteAmmo (0xc27a004) is 0 in the take.
        const uint8_t* UserComponent() override { return nullptr; }
        bool BaseCanFire(const uint8_t*) override { return true; }
        float ChargeNeeded(float amount, uint32_t) override { return amount; }
        bool HasAmmo() override { return true; }
        bool ChargeTestOff() override { return false; }
        float ChargeOf(uint32_t) override { return o.ammo; }
    };
    struct PollEnv final : wp::WeaponPollEnv, wp::FiringRequestEnv {
        Impl& o;
        alignas(8) uint8_t mover[0x460]{};
        explicit PollEnv(Impl& i) : o(i) {
            // the mover's words the poll copies into the weapon (its motion for the shot; nothing hosted reads them back): the two positions and the dt
            const st::AirFireMover& m = o.f->airMover;
            std::memcpy(mover + 0x2d4, &m.pos, 12);
            std::memcpy(mover + 0x3c4, &m.prevPos, 12);
            std::memcpy(mover + 0x44c, &m.dt, 4);
        }
        // The hero's weapons: the web shooter in the manager's slot 0 (0x146dd50 asks slot 3's weapon, then slot 0's unless a volume the hero stands in forbids it,
        // 0x1451e00: none in GTA; which of the two slots MSM2's web shooter has is not established). No gadget weapons (slots 6 .. 9), so the manager's gadget bit
        // (+0x934 bit 4, 0x115e770) is never set and the web shooter is asked every frame, RB down or not.
        uint8_t* SlotWeapon(uint32_t slot) override { return slot == 0 ? o.weaponObj : nullptr; }
        uint64_t Device() override { return 0; }
        const uint8_t* Mover() override { return mover; }
        bool MoverActor(uint32_t*) override { return false; }
        void TryFireAll(uint8_t* w, wp::PollButton* input, float f, uint32_t out[2]) override {
            TriggerEnv te(o);
            wp::WeaponGameTryFireAll(w, uint64_t(input), f, out, te);
        }
        void Aim(uint8_t*) override {}  // the weapon's vf130 (+0x410), not ported: the shot is aimed at its creation (Impl::fire)
        bool GadgetsBlocked() override { unhosted("the gadget buttons' poll"); }
        bool Slot0Blocked() override { return false; }
        void GadgetTaken() override { unhosted("the gadget buttons' poll"); }
        bool ManagerCanFire() override {
            ManagerEnv me(o);
            return wp::CanFire(o.mgr, me);
        }
        const uint8_t* ModeOf(uint64_t, uint32_t index) override { return index < o.modes.size() ? o.modes[index].data() : nullptr; }
        // FiringRequestEnv
        void WeaponVf24(uint64_t, uint32_t) override { unhosted("a passive trigger"); }
        void WeaponCancel(uint64_t, uint32_t) override {}
        void WeaponVf78(uint64_t) override { unhosted("a multipress trigger"); }
        uint32_t HeroF_b70() override { return o.tmWords.fb70; }
        // The shots' user states ([config + 0xc8] of them, announced through 0x113a320) are not read from the install: none, as the triggers' UserStateIndex kNone needs.
        uint32_t ShotCount(uint64_t) override { return 0; }
        uint32_t ShotClass(uint64_t, uint32_t) override { unhosted("a trigger's user state"); }
        void ShotAnnounce(uint64_t, uint32_t) override { unhosted("a trigger's user state"); }
        void RequestInit(uint8_t*) override {}
        // The manager's vf58 with HeroWeaponStateFiring's request: the state's entry (its Local's OnEnter 0x14713b0 clears the manager's stored request, startFiring).
        // Asked only inside a fire state of the hero's (0x115df30); the entry that comes with the hero state's own is enter() / AirFireWeapon::entered().
        bool RequestFiring(const uint8_t* request) override {
            if (!o.active && !o.airActive) return false;
            o.startFiring(request);
            return true;
        }
    };
    // HeroWeaponStateFiring's animation side on the hero graph (msm2/weapon_firing.h FiringAnimEnv; docs/re/web-shooter.md "Round twenty-one"): the requests, the
    // entity words and the graph's calls are the graph's own (port/animgraph). STAND-INs: the stance's aim driver table (AimAnimNames: the aim driver of a main
    // driver other than the stationary fire's Dual_Aim_Full, which the hero is in here) and AimDefaultAnimName (not authored in the install: hash 0, no base
    // request), the actor component's flags (false), the mirror (the manager's +0x8f1 bit 3 is never set) and the probes; each aborts the host if reached.
    struct AnimEnv final : wp::FiringAnimEnv {
        Impl& o;
        explicit AnimEnv(Impl& i) : o(i) {}
        ~AnimEnv() override { flush(); }
        // The rate the ported code wrote into an entity's image (+8 bit 0 set, +0x404) goes to the instance.
        void flush() {
            for (auto& [handle, b] : o.entities) {
                uint32_t bits;
                std::memcpy(&bits, b.data() + 8, 4);
                const ag::Instance* in = o.g().ByHandle(handle);
                float rate;
                std::memcpy(&rate, b.data() + 0x404, 4);
                if ((bits & 1) != 0 && in && in->rate != rate) o.g().SetInstanceRate(handle, rate);
            }
        }
        uint8_t* image(const ag::Instance* in) {
            if (!in) return nullptr;
            auto [it, fresh] = o.entities.try_emplace(in->handle);
            uint8_t* b = it->second.data();
            if (fresh) {
                std::memset(b, 0, it->second.size());
                std::memcpy(b + 0x404, &in->rate, 4);
            }
            const uint32_t cls = in->cls->hash(), flags = in->flags, identity = in->identity;
            std::memcpy(b, &cls, 4);
            std::memcpy(b + 4, &flags, 4);
            b[0x1e] = uint8_t(in->layer);
            std::memcpy(b + 0x3c8, &identity, 4);
            std::memcpy(b + 0x3f4, &in->phase, 4);
            std::memcpy(b + 0x400, &in->duration, 4);
            std::memcpy(b + 0x42c, &in->handle, 4);
            return b;
        }
        const ag::Instance* instance(const uint8_t* entity) {
            uint32_t handle;
            std::memcpy(&handle, entity + 0x42c, 4);
            return o.g().ByHandle(handle);
        }
        uint32_t Request(uint32_t cls) override {
            if (!o.g().data().classes.count(cls)) return 0;  // a class the animset does not have gives no handle
            flush();
            return o.g().Request(cls, -1.0f);
        }
        uint8_t* Entity(uint32_t handle) override {
            flush();
            return handle ? image(o.g().ByHandle(handle)) : nullptr;
        }
        float EventTime(uint8_t* entity, uint32_t event) override {
            const ag::Instance* in = instance(entity);
            return in ? o.f->anim->eventRange(*in, event) : -1.0f;
        }
        void NotAdditive() override {}  // the warning "Non-Additive animation played for Additivie Fire Anim" (a data fault)
        float TimeInState() override { return float(o.f->now - o.firingEntered); }
        void SetVar(uint32_t name, float v) override { o.g().SetVar(name, v); }
        void Release(uint32_t handle, float scale) override {
            if (scale != 1.0f) unhosted("a scaled blend out of the fire states' animations");
            if (handle) o.g().Release(handle);
        }
        float LayerRate() override {
            const ag::Instance* in = o.g().Current(0);
            return in ? in->rate : 1.0f;
        }
        float LayerPhase() override { return o.g().LayerPhase(0); }
        void SetPhase(uint8_t* entity, float phase) override {
            uint32_t handle;
            std::memcpy(&handle, entity + 0x42c, 4);
            o.g().SetInstancePhase(handle, 0, phase);
        }
        uint8_t* CurrentOf(uint32_t cls) override { return image(o.g().CurrentOf(cls)); }
        uint32_t Tag(uint32_t key) override { return o.g().Tag(key); }
        uint32_t Playing() override {
            const ag::Instance* in = o.g().Current(0);
            return in ? in->handle : 0;
        }
        const uint8_t* Config() override { return o.cfg.heroGadget.data(); }
        const uint8_t* AimAnim(uint32_t) override { unhosted("the aim driver table of HeroWeaponStateFiring"); }
        bool ActorFlag(uint32_t) override { return false; }
        uint32_t Probe(uint32_t) override { unhosted("HeroWeaponStateFiring's probe of the base animation"); }
        uint32_t Ready(uint8_t*) override { unhosted("HeroWeaponStateFiring's probe of the base animation"); }
        void ProbeFree(uint32_t) override { unhosted("HeroWeaponStateFiring's probe of the base animation"); }
        void EntityFlag(uint8_t* entity, uint32_t name, bool on) override {
            uint32_t handle;
            std::memcpy(&handle, entity + 0x42c, 4);
            if (o.g().HandleInstance(handle)) o.g().SetInstanceFlag(name, on);
        }
        void EntityPin(uint8_t* entity, uint32_t name) override {
            uint32_t handle;
            std::memcpy(&handle, entity + 0x42c, 4);
            if (o.g().HandleInstance(handle)) o.g().PinTag(name, true);
        }
        bool EntityInt(uint8_t*, uint32_t, int32_t*) override { unhosted("the fire animation's mirror"); }
        bool EntityBound(uint8_t*, uint32_t) override { unhosted("the fire animation's mirror"); }
        void EntitySetInt(uint8_t*, int32_t, uint32_t) override { unhosted("the fire animation's mirror"); }
        void EntitySetFloat(uint8_t*, uint32_t, float) override { unhosted("the fire animation's mirror"); }
        void GraphFloat(uint32_t, float*) override { unhosted("the fire animation's mirror"); }
        void BaseExit() override {}
        uint8_t* Weapon(uint32_t handle) override { return handle == kWeaponHandle ? o.weaponObj : nullptr; }
        void WeaponExit(uint8_t*) override {}  // 0x185a6f0: not read
        bool HandWeaponFlag() override { return false; }
    };

    // HeroWeaponStateFiringLocal's CheckTransitions 0x1471710 on the host. STAND-INs: the hero's state is never of the class 0xb2503d0 and the slot has no other
    // weapon (0x146e150 never asks); the charge-up kinds' releases and fire are not hosted.
    struct CheckEnv final : wp::FiringCheckEnv {
        Impl& o;
        PollEnv& pe;
        ManagerEnv& me;
        CheckEnv(Impl& i, PollEnv& p, ManagerEnv& m) : o(i), pe(p), me(m) {}
        uint8_t* Weapon(uint32_t handle) override { return handle == kWeaponHandle ? o.weaponObj : nullptr; }
        // The manager's vf58 with HeroWeaponStateIdleReady: the Firing state is gone (its OnExit 0x146ea70).
        bool RequestIdleReady(uint8_t) override {
            AnimEnv ae(o);
            wp::FiringExit(o.firingState, o.mgr, false, ae);  // OnExit 0x146ea70: the animations let go, the manager's hand weights
            o.firing = false;
            return true;
        }
        bool ManagerCanFire() override { return wp::CanFire(o.mgr, me); }
        int32_t SlotOf(uint32_t handle) override { return handle == kWeaponHandle ? 0 : -1; }
        void WeaponVf25(uint8_t*, uint32_t) override { unhosted("a charge-up trigger's release"); }
        void WeaponVf26(uint8_t*, uint32_t) override { unhosted("a charge-up trigger's release"); }
        void Fire() override { unhosted("a charge-up trigger's fire"); }
        bool FiringRequest() override { return wp::WeaponFiringRequest(o.poll, o.mgr, pe, me); }
        bool HeroStateIsA() override { return false; }
        const uint8_t* SlotObject(int32_t) override { return nullptr; }
        bool ManagerVf32() override { unhosted("the weapon change's request"); }
        bool ManagerVf54() override { unhosted("the weapon change's request"); }
        bool ManagerVf35() override { unhosted("the weapon change's request"); }
    };
    // The frame's poll and the weapon state's transition (0x146dd50, then CheckTransitions: IdleReadyLocal 0x1472050's 0x146e350, or FiringLocal 0x1471710).
    void pollFrame() {
        PollEnv pe(*this);
        ManagerEnv me(*this);
        wp::WeaponPoll(poll, mgr, pe, me);
        const bool answered = poll.result != 0 && mgr.kind == 0;  // a trigger's answer clears the stored request (0x115d980); a request handed back leaves it
        if (firing) {
            CheckEnv ce(*this, pe, me);
            wp::FiringCheck(firingLocal, firingState, mgr, ce);
        } else {
            wp::WeaponFiringRequest(poll, mgr, pe, me);
        }
        // STAND-IN: a request no fire state of the hero's has taken lives as long as the tap answers (the read's 0.2 s window). MSM2 keeps it stored until the
        // manager may not fire (vf33: the ability lock's veto 0x13, not hosted), which is what drops it in a state that has no weapon transition.
        if (!answered && !active && !airActive && !requested && !airRequested) mgr.slot = 0, mgr.kind = 0;
    }

    // ---- HTM +0x688 / +0x690
    struct TransitionEnv final : st::WeaponTransitionEnv, st::StationaryRequestEnv, st::AirFireRequestEnv {
        Impl& o;
        ManagerEnv me;
        explicit TransitionEnv(Impl& i) : o(i), me(i) {}
        bool TrackerBlocked() override { return false; }  // [[cache+0x250]+0x770] bit 1: no hosted state sets it
        int32_t WeaponMode() override { return wp::WeaponMode(o.mgr); }
        bool HasManager() override { return true; }
        bool ManagerReady() override { return wp::Ready(o.mgr, me); }
        bool ManagerVf108() override { return wp::CanFire(o.mgr, me); }
        bool RequestState(uint64_t, const uint8_t*) override { unhosted("a caller's own request on HTM +0x688"); }
        uint32_t Stance() override { return o.f->onGround ? st::kStanceStationary : st::kStanceAir; }
        void SelectedSlot(uint32_t* slot, uint32_t* handle) override {
            uint64_t q = 0;
            wp::SelectedSlot(o.mgr, &q, handle, me);
            *slot = uint32_t(q);
        }
        void SelectedSlot(uint64_t* q, uint32_t* handle) override { wp::SelectedSlot(o.mgr, q, handle, me); }
        uint64_t WeaponOf(uint32_t handle) override { return me.WeaponOf(handle); }
        // The web shooter's WeaponSlot +0x74 (a clip the slot names) is not read from the install yet: none, so the
        // state picks its clip (vf11's defaults).
        bool WeaponSlotF74(uint64_t, uint32_t, uint32_t*) override { return false; }
        bool TmVf70() override { unhosted("HTM +0x70 from the weapon transition"); }
        bool RequestStationaryFire() override { return st::TransitionStationaryFire(kStationaryTypeId, *this); }
        // Only the air callers ask (transitionAir): a ground state's own request stays HeroStateStationaryFire.
        bool RequestAirFire() override {
            return o.airAllowed && st::TransitionAirFire(o.f->tm801, row(o.f->hero, 3), kAirFireTypeId, *this);
        }
        bool TmVf6a0() override { return false; }
        // AirFireRequestEnv (HasManager, SelectedSlot and WeaponOf are the ones above)
        st::AirFireMover Mover() override { return o.f->airMover; }
        // Weapon vf +0x418 (WeaponGame 0x1858a20, not ported): STAND-IN as ProcEnv::WeaponAim, the direction from the hero to the aim point.
        Vec3 WeaponAim(uint64_t, uint32_t, const Vec3& from) override { return normalized(o.aimPoint(o.rangedTarget()) - from); }
        float JumpGravity() override { return o.f->heroGravity; }
        bool AssistMode() override { return false; }  // 0x1138d30: HTM +0xaf8 / +0xb00 (the air trick's), no hosted state sets it here
        bool Request(const st::AirFireData& d) override {
            o.airData = d;
            o.airRequested = true;
            return true;
        }
        void ManagerDone() override { wp::FireDone(o.mgr, me); }
        bool Request(const st::StationaryFireData& d) override {
            o.request = d;
            o.requested = true;
            return true;
        }
    };

    // ---- the processor
    struct ProcEnv final : st::StationaryProcEnterEnv, st::StationaryProcExitEnv, st::StationaryBatchEnv {
        Impl& o;
        ManagerEnv me;
        explicit ProcEnv(Impl& i) : o(i), me(i) {}
        void StateOnEnter() override {
            o.proc.stateFlags = 1;
            o.proc.dtScale = 1.0f;
            o.entered = o.f->now;
        }
        void OwnerMode(uint32_t m) override { wp::SetState(o.mgr, uint8_t(m)); }
        void OwnerMode1() override { wp::SetOverride(o.mgr, 1, me); }
        uint64_t WeaponOf(uint32_t handle) override { return me.WeaponOf(handle); }
        void ActorFrame(Vec3* forward, Vec3* position) override {
            *forward = row(o.f->hero, 2);
            *position = row(o.f->hero, 3);
        }
        // Weapon vf +0x418 (WeaponGame 0x1858a20, not ported): STAND-IN, the direction from the hero to the aim point.
        Vec3 WeaponAim(uint64_t, uint32_t, const Vec3& position) override {
            return normalized(o.aimPoint(o.rangedTarget()) - position);
        }
        // 0x28daca0 pins a tag on the layer's entity so the request keeps it; the host graph's requests keep the
        // graph's tags (ground.cpp ClipDirection).
        uint64_t GraphEntity() override { return 0; }
        void EntityPin(uint64_t, uint32_t) override {}
        void SetTag(uint32_t var, uint32_t tag) override { o.f->anim->tag(var, tag); }
        void DirectionTag(const Vec3& dir) override {
            const msm2::Mat3 rows{{row(o.f->hero, 0), row(o.f->hero, 1), row(o.f->hero, 2)}};
            o.g().SetTag(st::kDirection, st::DirectionTag(st::DirectionLocal(dir, rows), false, true, 0.707f));
        }
        void SetStance(uint32_t s) override { o.f->anim->tag(kCombatLocation, s); }  // 0xfbb0a0 (and +0x124)
        uint32_t StanceValue() override { return o.g().Tag(kCombatLocation); }
        void StanceSet2(uint32_t) override {}  // 0xfbb0e0: HeroWAMUser's second stance word, unread on the host
        bool WeaponSlotF74(uint64_t, uint32_t, uint32_t*) override { return false; }  // TransitionEnv's
        uint32_t CharacterF50() override { return o.f->attitude; }
        uint32_t GraphVar(uint32_t var) override { return o.g().Tag(var); }
        uint32_t RequestClip(uint32_t clip) override { return o.g().Request(clip, -1.0f); }
        bool ClipRange(uint32_t handle, float* range) override {
            const ag::Instance* in = o.g().ByHandle(handle);
            if (!in) return false;
            const auto e = o.g().FirstEvent(*in, 0x3bff28c9);
            *range = e ? e->time : -1.0f;
            return true;
        }
        bool HasCache98() override { return false; }
        void Cache98Set() override {}
        bool Cache2c8Test() override { return false; }
        // The aim IK chains [cache+0x318] / [cache+0x310] (the arm toward the target) are not hosted.
        bool HasIk() override { return false; }
        void IkBlend(uint32_t, uint8_t, uint8_t, float, float, uint32_t) override {}
        void IkEnable() override {}
        void IkDisable() override {}
        bool HasIk2() override { return false; }
        void Ik2Target(uint32_t, uint32_t) override {}
        // exit
        void StateOnExit() override { o.proc.stateFlags = 0; }
        void IkTarget(uint32_t, uint32_t) override {}
        void IkReset() override {}
        bool HasOwner() override { return true; }
        void OwnerClear() override { wp::ClearOverride(o.mgr, me); }
        // batch
        bool HasGraph() override { return true; }
        bool ClipEntity(uint32_t handle, float* f400, float* f3f4) override {
            const ag::Instance* in = o.g().ByHandle(handle);
            if (!in) return false;
            *f400 = in->Time();
            *f3f4 = 1.0f;  // the entity's +0x3f4 scales +0x400 to the clip's seconds; Instance::Time is in seconds
            return true;
        }
        void DriverUpdate(float) override {}
        uint8_t GraphFlagsA0() override { return o.g().Current(0) ? 1 : 0; }
        uint8_t GraphFlagsA8() override { return o.g().NearEnd(0.0f, 0) ? 1 : 0; }
        bool HasMover() override { return true; }
        uint8_t MoverF150() override { return o.f->hooks->moverActive(); }
        void MoverUpdate() override { o.f->hooks->moverHold(); }
        float TimeInState() override { return float(o.f->now - o.entered); }
        bool OwnerFlag() override { return wp::FiringActive(me); }
        uint8_t OwnerState() override { return o.mgr.state; }
        void OwnerSetMode(uint32_t m) override { wp::SetMode(o.mgr, int32_t(m), me); }
    };

    // ---- the Local
    struct LocalEnv final : st::StationaryLocalEnv {
        Impl& o;
        ManagerEnv me;
        ProcEnv pe;
        explicit LocalEnv(Impl& i) : o(i), me(i), pe(i) {}
        void InitDriver() override {}
        uint64_t MessageClass(const char*) override { return 0; }  // the host sends no state messages
        void TimerSet(float v) override { st::TransitionWindowInit(o.window(), v); }
        void DriverOnEnter() override {}
        void WeaponLookup(uint32_t) override {}
        Vec3 ActorForward() override { return row(o.f->hero, 2); }
        void PickerSet() override {}       // [cache+0x208] 0xfc6630(1, 0, 0): the lock-on, not hosted (ground.cpp)
        void GraphFlagsClear() override {}
        void BaseOnExit() override {}
        bool HasCache208() override { return false; }
        void Cache208Exit() override {}
        bool HasManager() override { return true; }
        void ManagerExit() override { wp::ClearF928(o.mgr); }
        bool HasGraph() override { return true; }
        void GraphFlagsSet() override {}
        uint8_t WeaponState() override { return o.mgr.state; }
        uint32_t ProcAnim() override { return o.proc.anim; }
        // 0x14563e0(actor, window, 0): the window from layer 0's clip events (ground.cpp fillWindow).
        bool TimerStart() override {
            const ag::Instance* c = o.g().Current(0);
            if (!c) return st::TransitionWindowFill(o.window(), nullptr, false);
            const auto range = [&](uint32_t key) {
                const auto e = o.g().FirstEvent(*c, key);
                return e ? e->time : -1.0f;
            };
            st::TransitionWindowClip clip{range(0x3bff28c9), range(0x74afcc3f), range(0xcfa2c928), range(0x07eff416),
                                          c->duration, {}};
            for (const auto& e : o.g().EventsOf(*c, 0xad5d536a)) {  // AllowHeroTransitionEvent
                const auto* mask = e.ev->Field(0x6b90827d);
                if (!mask) unhosted("AllowHeroTransitionEvent without AllowedTransitions");
                clip.events.push_back({*mask, e.time});
            }
            return st::TransitionWindowFill(o.window(), &clip, false);
        }
        // HTM +0x6f8 / +0x700 / +0x6f0 (the gadget and aim-fire requests beside the weapon's): not hosted, declined.
        bool TmVf6f8() override { return false; }
        bool TmVf700() override { return false; }
        bool TmVf6f0(const uint8_t*) override { return false; }
        void ProcessorLookup() override {}
        bool ManagerA() override { return wp::FiringStarted(me); }
        bool ManagerOver() override { return wp::FiringOver(me); }
        bool GroundChecks(uint32_t mode, const uint8_t* query) override {
            st::AnimTransitionRequest q;
            q.flags = query[0x24];
            return o.f->hooks->groundWindow(o.window(), mode, q);
        }
        void GadgetConfig() override {}
        bool ProcRestore() override { return o.proc.restore != 0; }
        bool AnimDone() override { return o.g().NearEnd(0.0f, 0); }
        bool ClipReached() override { return st::StationaryClipReached(o.proc, pe); }
        bool HasCache128() override { return true; }
        uint32_t Cache128F68() override { return o.f->aimType; }
        uint32_t CharacterF50() override { return o.f->attitude; }
        bool TmIdle(bool a, uint32_t b) override {
            return o.f->hooks->idle({false, false, false, a, b, nullptr, 1.0f, false, true, false, false, 0.0f, false});
        }
        // The batches' messages: the Update message (batch B: the aim's yaw 0x3cb31d7d and pitch 0x3ecc7218) goes to
        // the processor's vf15 0x1371660, which sets the graph's blend variables. The Action message (batch A: the
        // actor's forward and the graph's aim) has no reader on the host: its fields are not kept.
        float yaw = 0, pitch = 0;
        bool hasYaw = false, hasPitch = false;
        bool ActorTransform(Mat4*, float*) override { return false; }
        Vec3 GraphAim() override { return {}; }
        void MessageBegin() override { hasYaw = hasPitch = false; }
        uint32_t MessageIndex(uint32_t hash) override { return hash; }
        void MessageSet(uint32_t index, const void* data, uint32_t size) override {
            if (size != 4) return;
            if (index == 0x3cb31d7d) std::memcpy(&yaw, data, 4), hasYaw = true;
            if (index == 0x3ecc7218) std::memcpy(&pitch, data, 4), hasPitch = true;
        }
        void MessageSend() override {
            struct Msg final : st::StationaryProcMsgEnv {
                LocalEnv& l;
                explicit Msg(LocalEnv& e) : l(e) {}
                void BaseMessage() override {}
                bool MessageFloat(uint32_t hash, float* out) override {
                    if (hash == 0x3ecc7218 && l.hasPitch) return *out = l.pitch, true;
                    if (hash == 0x3cb31d7d && l.hasYaw) return *out = l.yaw, true;
                    return false;
                }
                void SetGraphVar(uint32_t var, float v) override { l.o.g().SetVar(var, v); }
            } msg(*this);
            st::StationaryProcMessage(msg);
        }
        double ManagerTime() override { return o.f->now; }
        void TrackerPrep() override {}
        // [cache+0x118] vf +0x58 / +0x50 (the aim tracker's yaw and pitch, not ported): STAND-IN, the angles of the
        // direction from the hero's chest to the aim point in the actor's frame.
        Vec3 aimLocal() {
            const Vec3 h = o.heroPos();
            const Vec3 d = o.aimPoint(o.rangedTarget()) - Vec3{h.x, h.y + 1.3f, h.z};
            return {dot(d, row(o.f->hero, 0)), dot(d, row(o.f->hero, 1)), dot(d, row(o.f->hero, 2))};
        }
        float TrackerVf58() override {
            const Vec3 l = aimLocal();
            return std::atan2(l.x, l.z);
        }
        float TrackerVf50() override {
            const Vec3 l = aimLocal();
            return std::atan2(l.y, std::hypot(l.x, l.z));
        }
        void GraphCall28ce350() override {}
        void DriverTail() override {}
    };

    // HeroWeaponStateFiring's engine calls (msm2/weapon_firing.h). The phase's clock is the hero actor's: the host's time. STAND-INs, each the host's answer in
    // MSM2's place: the weapon's own fire time (+0x6bc) is none (-1, as the takes' 0.0333 s shows); the weapon's vf48 is the trigger's RoundsPerSecond; the hip fire's test
    // 0x115c6e0, the weapon config's byte +0x221, the animation component's flags and 0x1453e20 answer false; the manager's handle map 0x115cfe0 is the identity; no other
    // weapon of the class 0xba19920; the calls of the entry that are not read (0x185a700, the actor component's flag, the manager's slot selection, the entry's message) do
    // nothing. The animation calls (0x146f1c0, 0x146f0e0, 0x146f340, the batch) are the ported code on AnimEnv.
    struct FiringEnvImpl final : wp::FiringEnv {
        Impl& o;
        explicit FiringEnvImpl(Impl& i) : o(i) {}
        float Clock2() override { unhosted("the clock 0x34588b0"); }
        double InputTime() override { unhosted("the input clock"); }
        bool ObjectTime(uint32_t, double* t) override { return *t = o.f->now, true; }
        double GameTime() override { return o.f->now; }
        uint8_t* Weapon(uint32_t handle) override { return handle == kWeaponHandle ? o.weaponObj : nullptr; }
        const uint8_t* Config() override { return o.cfg.heroGadget.data(); }
        void BaseEnter(const uint8_t*) override { o.firingEntered = o.f->now; }
        void ActorFlagSet() override {}
        const uint8_t* Mode(uint8_t*, uint32_t trigger) override { return o.modes.at(trigger).data(); }
        void WeaponEntered(uint8_t*, uint32_t) override {}
        float RoundsPerSecond(uint8_t*) override {
            float rps;
            std::memcpy(&rps, o.modes.at(o.firingLocal.trigger).data() + 0x30, 4);
            return rps;
        }
        void WeaponVf23(uint8_t*, uint32_t) override { unhosted("a prefire request"); }
        uint32_t ModeClass(const uint8_t*) override { return wp::kModeClass; }
        void ManagerF8f0Cleared() override {}
        void SelectSlot(bool, uint32_t) override {}
        void EnterTail(uint8_t*) override {}
        uint32_t AimType() override { return o.f->aimType; }
        bool WeaponCfg221(uint8_t*) override { return false; }
        bool AnimFlag(uint32_t) override { return false; }
        uint32_t StanceAnim() override { return 0; }
        bool ActorFlag8000() override { return false; }
        bool Hero1453e20() override { return false; }
        float PlayingEventTime() override { unhosted("HeroWeaponStateFiring's stance 2"); }
        bool HipFire() override { return false; }
        // 0x32570a0(actor, class, event): the event's time in the class's clips, on a probe of it
        float AnimEventTime(uint32_t cls) override { return o.g().data().classes.count(cls) ? o.f->anim->eventRange(o.g().Probe(cls), 0xf1e15095) : -1.0f; }
        uint32_t GraphWord() override { return 0; }
        uint32_t WeaponVf14(uint8_t*) override { return 0; }
        uint32_t PlayingHandle() override { unhosted("HeroWeaponStateFiring's stance 2"); }
        void WamPrepare() override {}
        void FireAnim() override {
            AnimEnv ae(o);
            wp::FiringFireAnim(o.firingState, ae);
        }
        void AdditiveAnim() override {
            AnimEnv ae(o);
            wp::FiringAdditiveAnim(o.firingState, ae);
        }
        uint8_t* AnimEntity(uint32_t handle) override {
            AnimEnv ae(o);
            return ae.Entity(handle);
        }
        void EntityPrepare(uint8_t* entity) override {
            AnimEnv ae(o);
            wp::FiringEntityPrepare(entity, ae);
        }
        // 0x1470990(state, 0), then 0x14702a0(state, 0)
        void AnimBatches() override {
            AnimEnv ae(o);
            wp::FiringWeights(o.firingState, o.mgr, 0.0f, ae);
            const uint8_t debug[3]{};
            wp::FiringBaseAnim(o.firingState, o.mgr, debug, ae);
        }
        void GraphClear(uint32_t cls) override {
            if (cls) o.g().Remove(cls);
        }
        uint64_t GraphMask(int) override { unhosted("HeroWeaponStateFiring's phase 1"); }
        bool GraphDone(uint8_t) override { unhosted("HeroWeaponStateFiring's phase 2"); }
        uint32_t FireHandle(uint32_t handle) override { return handle; }
        bool AimComponent() override { return false; }
        uint8_t* AltWeapon() override { unhosted("the other weapon's shot"); }
        bool AltA(uint8_t*) override { unhosted("the other weapon's shot"); }
        bool AltB(uint8_t*) override { unhosted("the other weapon's shot"); }
        uint32_t AimComponentType() override { unhosted("the other weapon's shot"); }
        bool AimTarget() override { unhosted("the other weapon's shot"); }
        const uint8_t* TargetComponent() override { unhosted("the other weapon's shot"); }
        bool TargetTest() override { unhosted("the other weapon's shot"); }
        bool EntityInt(uint8_t*, uint32_t, int32_t*) override { unhosted("the fire animation's trigger variable"); }
        uint32_t OtherTrigger(uint32_t, uint32_t) override { unhosted("the fire animation's trigger variable"); }
        // The weapon's vf24 (+0xc0; the shot's creation through vf43 0x1886dd0 is not ported): the host's shot.
        void WeaponFire(uint8_t*, uint32_t) override { o.fire(); }
    };

    // HeroWeaponStateFiring's entry by a request of 0x146e350's shape (+0x23 the weapon's handle, +0x25 the manager's +0x874, +0x26 the result, +0x2a the trigger):
    // the state's init vf10 0x146e870 and OnEnter 0x146ec80, and the Local's OnEnter 0x14713b0 (its three effects below; the rest of it is not ported).
    // HeroWAMUser's listener 0xfba320 counts the entry.
    void startFiring(const uint8_t* request) {
        // 0x14713b0: the request's trigger and its kind, the manager's stored request cleared (0x115d980) and the trigger's button press consumed (0x146da50:
        // triggers of a kind other than 4, 11 and 12 with Button 0, 1, 4, 8 or 9), so a tap answers the poll until it has started one Firing state and no longer.
        const uint32_t trigger = request[0x2a];
        firingLocal.handle = kWeaponHandle;
        firingLocal.trigger = trigger;
        firingLocal.released = firingLocal.reentered = 0;
        mgr.slot = 0, mgr.kind = 0;
        const uint8_t* mode = modes.at(trigger).data();
        uint32_t button, kind;
        std::memcpy(&button, mode + 8, 4);
        std::memcpy(&kind, mode + 0xc, 4);
        firingLocal.kind = kind;
        if (kind != 4 && kind != 11 && kind != 12 && button <= 9 && (787u >> button & 1) != 0) f->input->consume(wp::kPollActions[button], 0.0f, 0, false);
        if (firing) {  // a re-entry: the old state's OnExit with the next state of its own class keeps its animations (0x146ea70)
            AnimEnv ae(*this);
            wp::FiringExit(firingState, mgr, true, ae);
        }
        FiringEnvImpl fe(*this);
        std::memset(firingState, 0, sizeof firingState);
        firingState[0x108] = firingState[0x109] = 0xff;  // the constructor 0x146f250
        wp::FiringInit(firingState, kHeroSource, fe);
        firing = true;
        wp::FiringEnter(firingState, mgr, request, fe);
        AnimEnv(*this);  // the rate OnEnter wrote into the fire animation's entity goes to the graph
        if (f->now >= chargeUntil) chargeCount = 0;
        ++chargeCount;
        chargeUntil = f->now + kChargeWindow;
    }
    // The entry that comes with the hero's fire state: the stored request's trigger with the result 1.
    void startFiring() {
        uint8_t request[0x30]{};
        const uint16_t handle = kWeaponHandle;
        const uint32_t result = 1;
        std::memcpy(request + 0x23, &handle, 2);
        request[0x25] = reinterpret_cast<const uint8_t*>(&mgr)[0x874];
        std::memcpy(request + 0x26, &result, 4);
        request[0x2a] = uint8_t(mgr.slot);
        startFiring(request);
    }

    // STAND-IN (webshooter.h): the shot's creation, at the firing hand toward the aim point.
    void fire() {
        const wp::WebShooterShot& c = cfg.shots[0];
        const WorldPed* t = rangedTarget();
        Shot s;
        uint32_t stateHand;
        std::memcpy(&stateHand, firingState + 0x190, 4);  // the fired trigger's HandType: 1 the left
        s.right = stateHand != 1;
        s.pos = s.from = s.origin = hand(s.right);
        s.id = ++nextShot;
        rightHand = !rightHand;
        s.target = t ? t->entity : 0;
        s.status = c.statusAmount;
        sh::HomingMotion& m = s.m();
        const Vec3 aim = aimPoint(t);
        m.velocity = normalized(aim - s.pos) * c.flightSpeed;
        m.initialTarget = aim;
        m.initial = 1;
        m.targetHandle[0] = uint64_t(s.target);
        m.localOffset = kAimOffset;
        m.breakoffAngle = kBreakoffAngle;
        m.turnRate = kTurnRate;
        m.offCameraLimit = -1.0f;
        m.offCameraTime = -1.0f;
        m.mustHit = c.mustHitTarget;
        shots.push_back(s);
        ammo -= 1.0f;
        lastShot = f->now;
        f->hooks->weaponFired();  // WeaponBase vf95 posts the WeaponFiredEvent
        sendShotEvent(s.id, kProjectileFlyingStartEvent, s.pos.x, s.pos.y, s.pos.z)[0x15b] = 1;  // SourceIsHero
        vibrationDue = 1;
        vibrationLeft = stateHand == 1;
    }

    // The sounds that go a frame after their cause (dev/rbaudio-1): the fire's vibration after the shot, and the hit's after the hit (the frame the damage event reaches
    // the target's tracker: on the third shot the same frame as the webbed effect's TargetWebbedEvent, after Splash and the impact).
    void dueSounds() {
        if (vibrationDue > 0 && --vibrationDue == 0) {
            uint8_t* e = sendActorEvent(kHeroGadgetVibrationEvent);
            const uint32_t type = kFireTypeWebShooter;
            std::memcpy(e + 0x13c, &type, 4);
            e[vibrationLeft ? 0x145 : 0x144] = 1;  // FiredFromLeftHand / FiredFromRightHand
        }
        for (const HitSound& h : hitSounds) {
            if (h.ped) {
                splashHits = h.ped == splashPed ? splashHits + 1 : 1;
                splashPed = h.ped;
                if (splashHits == kSplashHits) {
                    sendShotEvent(h.shot, kWebShooterSplashZoneEvent, h.at.x, h.at.y, h.at.z);
                    splashHits = 0;
                }
            }
            uint8_t* e = sendShotEvent(h.shot, kWebProjectileHitEvent, h.at.x, h.at.y, h.at.z);
            const uint32_t material = uint32_t(h.material);
            std::memcpy(e + 0x230, &material, 4);
            e[0x251] = 1;  // SourceIsHero
        }
        hitSounds.clear();
    }

    // ---- HeroStateAirFire's weapon side
    struct AirWeapon final : AirFireWeapon {
        Impl& o;
        ManagerEnv me;
        explicit AirWeapon(Impl& i) : o(i), me(i) {}
        uint32_t charges() override { return o.cur.now >= o.chargeUntil ? 0u : o.chargeCount; }
        void ownerState(uint32_t v) override {
            const Use use(o, o.cur);
            wp::SetState(o.mgr, uint8_t(v));
        }
        void ownerOverride(int32_t v) override {
            const Use use(o, o.cur);
            wp::SetOverride(o.mgr, v, me);
        }
        void ownerClear() override {
            const Use use(o, o.cur);
            wp::ClearOverride(o.mgr, me);
            o.airActive = false;
        }
        void managerExit() override { wp::ClearF928(o.mgr); }
        bool firingOver() override {
            const Use use(o, o.cur);
            return wp::FiringOver(me);
        }
        bool firingActive() override { return o.firing; }
        void entered() override {
            const Use use(o, o.cur);
            o.airActive = true;
            o.startFiring();
        }
        void slowMotion() override {
            if (!o.feel) throw std::logic_error("web shooter: the air shot's slow motion before a frame's time scale system");
            HeroTimeEnv e(o, 0.0f);
            tsc::AirAssistStart(o.airAssist, 1, -1.0f, o.cfg.meleeAirAssist.data(), o.heroTime, o.feel->system(), e);
        }
        void slowMotionEnd() override { tsc::AirAssistEnd(o.airAssist, o.heroTime); }
        bool slowMotionRunning() override { return tsc::HeroRunning(o.heroTime, 4); }
        float actorTimeScale() override { return o.actorScale; }
    } airWeapon_{*this};

    // ---- the web status (StatusEffectTrackerWebbed)
    // A ped's tracker as Bot::vf105 0x3e88d0 leaves it (not ported): the Prius values from the install's config and
    // the base fields a fresh tracker held in dev/webshot-3 (scale 1, running, incoming 1, duration 4 s and its
    // factor 1, type 0x15, last webbed -100).
    WebTarget& target(int ped) {
        auto& w = targets[ped];
        if (w) return *w;
        w = std::make_unique<WebTarget>();
        w->ped = ped;
        actorRecord(w->actor, &w->object, uint32_t(ped));
        ws::Tracker& t = w->t;
        t.at<const uint8_t*>(ws::Tracker::kActor) = w->actor;
        t.at<float>(ws::Tracker::kTimeScale) = 1.0f;
        t.at<uint8_t>(ws::Tracker::kFlags) = 1;
        t.at<float>(ws::Tracker::kLimit) = webbedCfg.threshold;
        t.at<float>(ws::Tracker::kDecayDelay) = webbedCfg.decayDelay;
        t.at<float>(ws::Tracker::kDecayRate) = webbedCfg.decayRate;
        t.at<float>(ws::Tracker::kIncomingModifier) = 1.0f;
        t.at<float>(ws::Tracker::kDuration) = 4.0f;
        t.at<float>(0x70) = 1.0f;
        t.at<uint32_t>(ws::Tracker::kType) = 0x15;
        t.at<float>(ws::Tracker::kThreshold) = webbedCfg.threshold;
        t.at<float>(ws::Tracker::kPriusDecayRate) = webbedCfg.decayRate;
        t.at<float>(ws::Tracker::kPriusDecayDelay) = webbedCfg.decayDelay;
        t.at<float>(ws::Tracker::kPriusIncoming) = 1.0f;
        t.at<float>(ws::Tracker::kPriusDurationMod) = webbedCfg.durationMod;
        t.at<float>(ws::Tracker::kBlockoutDuration) = webbedCfg.blockoutTime;
        t.at<float>(ws::Tracker::kResistanceGain) = webbedCfg.resistanceGain;
        t.at<float>(ws::Tracker::kResistanceMax) = webbedCfg.resistanceMax;
        t.at<float>(ws::Tracker::kResistanceResetTime) = webbedCfg.resistanceResetTime;
        t.at<float>(ws::Tracker::kRefreshMinTime) = webbedCfg.refreshMinTime;
        t.at<uint32_t>(ws::Tracker::kRefreshMode) = webbedCfg.refreshMode == "kGradual" ? 1 : 0;
        t.at<double>(ws::Tracker::kLastWebbed) = kNeverWebbed;
        return *w;
    }

    struct StatusEnv final : ws::TrackerEnv, sh::EventEnv {
        Impl& o;
        alignas(8) uint8_t posted[0x200]{};
        Vec3 pos[2]{};
        explicit StatusEnv(Impl& i) : o(i) {}
        static WebTarget& of(ws::Tracker& t) { return *reinterpret_cast<WebTarget*>(&t); }
        WebTarget* byEffect(uint32_t handle) {
            for (auto& [ped, w] : o.targets)
                if (w->effectEnd > o.f->now && Get(w->effect + 0x1c) == handle) return w.get();
            return nullptr;
        }
        static uint32_t Get(const uint8_t* p) {
            uint32_t v;
            std::memcpy(&v, p, 4);
            return v;
        }
        double GameTime() override { return o.f->now; }
        // 0x29ba9f0 / 0x29ba130 wake and rest the component for its batch: the host updates every tracker.
        void SetFlag(ws::Tracker&, uint32_t) override {}
        void ClearFlag(ws::Tracker&, uint32_t) override {}
        // StatusEffectBuildupEvent and TargetReWebbedEvent have no listener on the host.
        uint8_t* PostEvent(uint32_t, uint32_t) override {
            std::memset(posted, 0, sizeof posted);
            return posted;
        }
        const uint8_t* LookupComponent(const uint32_t* handle) override {
            if (*handle == kHeroSource) return o.heroComp;
            if (WebTarget* w = byEffect(*handle)) return w->effect;
            return nullptr;
        }
        const uint8_t* ResolveActor32(const uint32_t* handle) override {
            if (*handle == kHeroSource) return o.heroActor;
            const auto it = o.targets.find(int(*handle));
            return it == o.targets.end() ? nullptr : it->second->actor;
        }
        void* FindComponentTable(const uint8_t*, uint32_t) override { return nullptr; }
        void* FindComponentList(const uint8_t* actorPlus58, uint32_t cls) override {
            const uint8_t* actor = actorPlus58 - 0x58;
            if (actor == o.heroActor) return cls == ws::kClsHeroCharacter ? o.heroComp : nullptr;
            if (cls != ws::kClsBot) return nullptr;
            for (auto& [ped, w] : o.targets)
                if (w->actor == actor) return w->bot;
            return nullptr;
        }
        void* FindComponentLoose(const uint8_t*, uint32_t) override { return nullptr; }
        const uint8_t* ParentActor(const uint8_t*) override { return nullptr; }  // nothing is attached on the host
        const uint8_t* RootOfActor(const uint8_t* actor) override { return actor; }
        const Vec3* ActorPosition(const void* object) override {
            if (object == o.heroComp) return &(pos[0] = row(o.heroObject, 3));
            return &(pos[1] = row(reinterpret_cast<const WebTarget*>(object)->object, 3));
        }
        bool IsBlocked(ws::Tracker& t) override { return o.f->now < t.at<double>(ws::Tracker::kDisabledUntil); }
        uint32_t RemapType(uint32_t type) override { return type; }
        const uint8_t* StatusEntryAt(const sh::DamageEvent& e, uint32_t index) override {
            return reinterpret_cast<const WebEvent*>(&e)->entries[index];
        }
        void CopyEvent(ws::Tracker&, const sh::DamageEvent&) override {}  // the tracker's record of the event: unread
        void AddStatus(ws::Tracker& t, float amount, uint32_t source) override { ws::AddStatusWebbed(t, amount, source, *this); }
        const uint8_t* CreateEffect(ws::Tracker& t, uint32_t source) override {
            WebTarget& w = of(t);
            std::memset(w.effect, 0, sizeof w.effect);
            const uint32_t handle = o.nextEffect++;
            std::memcpy(w.effect + 0x1c, &handle, 4);
            std::memcpy(w.effect + 0x48, &source, 4);
            const float seconds = DurationFactor(t) * t.at<float>(ws::Tracker::kDuration);
            std::memcpy(w.effect + 0x50, &seconds, 4);
            std::memcpy(w.effect + 0x54, &seconds, 4);
            w.effectEnd = o.f->now + seconds;
            // The effect's start (StatusEffectWebbed vf0 0x16c62c0) sends the ped TargetWebbedEvent: the enemy's Conduits answer it with WPN_Web_FullyWebbed (actor_events.h).
            sendEnemyActorEvent(w.ped, w.object.r[3].x, w.object.r[3].y, w.object.r[3].z, kTargetWebbedEvent);
            // MSM2's order: the effect's start sends the bot the StatusWebbedImpact event, the react graph answers with the knock-back (MeleeGuests::webImpact:
            // React_ImpactWeb), and that reaction's wall window decides the stick (Impl::wallWindow, each frame). A ped the bot host cannot give the reaction (it
            // is in a reaction of the hero's, or no bot host) is decided here at once: the wall, else the World's stand-in.
            if (o.f->guests && o.f->guests->webImpact(w.ped, w.dir)) {
                w.react = WebTarget::React::kStarting;
                wall(w, WallStep::kSetup);  // the words the reaction's wall type sets up (no window without one: no check) and the check's seed
            } else if (!o.f->guests || !wallStickNow(w)) {
                o.f->world->webbed(w.ped, w.dir, seconds);
                o.webbedOpen.push_back(w.ped);
                if (g_oneHit) o.f->world->hitPed({w.ped, 100.0f, 0, 0.0f});  // OURS: webbed down is the knock-out
            }
            return w.effect;
        }
        // The webbed bot's wall check: MSM2's BehaviorBotReactGraph 0x4b2810 (msm2/wall_hit.h) decides from the reaction's wall types, the webbed state, the bot's
        // config and what its collision finder reports; the wall stick request it ends in is built by the ported 0x4bd5f0 (`WallStick` below) and entered on the bot
        // host (MeleeGuests::webWall: BotStateWallStuck's port). The host's answers, each a STAND-IN:
        //  - the reaction's kind +0x34 8 and special react +0x328 5 (StatusWebbedImpact) are the takes' (dev/webshot-4 frame 3998, dev/webshot-5 frame 4119, the hook
        //    webbed_try); its wall words come from the ported setup on a light type that allows the stick and authors nothing else (the takes: +0x3b0 1, +0x3b1 0,
        //    +0x3b2 1, delay 0, 0.083 s of the 0.1 s window left at the call; the hunter's react node authors no type, which object MSM2 passes is not read);
        //  - a GTA ped's BotConfigHitReactGame is the Kraven melee hunter's, read from the install (CanStickToWalls, CanCarHoodFlip, the chest heights; the host's
        //    finder has no use for the heights);
        //  - the collision finder is MSM2's WallHitTrajectoryCheck (msm2/wall_trajectory.h: the seed, IssueCollision, the result reader and the query with both
        //    stick tests, all ported): its five sphere sweeps and its ground probes are World::sweep, map geometry only (no vehicle, no ped: RayHit::entity 0). The
        //    seed is the ported 0x4aecf0 / 0x4aefe0's: along the shot (the event's hit direction), the greater of the config's ImpactWebDistToWallStuck and the
        //    shot's WallStickDistance plus the capsule's radius (the takes' feature has the velocity 21.97 m/s along the shot: 1.45 m over the look-ahead). The host's
        //    answers for the bot: the capsule's and the mover's radius kBodyRadius, no probe offset, its ground probes' radius the floor 0.1, the chest joint the ped's
        //    igLoc_chest bone or kChestHeight over its feet, upright, on the ground; no entity is refused and the point test 0x6191d0 passes.
        //    The kind is the query's: 5 for an obstacle the upper probe does not meet (or meets as a flat top under 1.2 m), 6 for a wall it meets too.
        enum class WallStep { kSetup, kIssue, kRead, kCheck };
        bool wall(WebTarget& w, WallStep step) {
            namespace tb = msm2::botstate;
            struct Env final : tb::WallHitEnv, tb::WallSetupEnv, tb::TrajectoryEnv, tb::TrajectoryProbeEnv {
                StatusEnv& s;
                WebTarget& w;
                alignas(8) uint8_t finder[8]{}, wam[0x110]{}, cfg[0xc0]{}, mover[0x720]{}, capsule[0x78]{}, object[0x80]{};
                uint8_t* const comp;                // the bot's trajectory check (WebTarget::finder)
                const uint8_t* behavior = nullptr;  // the behavior image of this check (the wall stick's request reads its damager and damage hash)
                using Probe = WebTarget::Probe;
                std::vector<Probe>& probes;
                Env(StatusEnv& env, WebTarget& t) : s(env), w(t), comp(t.finder), probes(t.probes) {
                    const ws::WebbedConfig& c = s.o.webbedCfg;
                    cfg[0x70] = c.canWallFlop, cfg[0x88] = c.canStickToWalls, cfg[0x89] = c.canCarHoodFlip;
                    const float one = 1.0f;
                    std::memcpy(cfg + 0xac, &c.wallStuckDistance, 4);
                    std::memcpy(cfg + 0xb8, &c.lightWallDistance, 4);
                    wam[0x108] = 1;  // the WAMTarget's webbed bit: this is the bot's webbing
                    std::memcpy(capsule + 0x70, &kBodyRadius, 4);
                    const Vec3 up = row(w.object, 1), fwd = row(w.object, 2);
                    std::memcpy(object + 0x10, &up, 12);
                    std::memcpy(object + 0x20, &fwd, 12);
                    std::memcpy(object + 0x74, &one, 4);
                    std::memcpy(object + 0x78, &one, 4);
                    std::memcpy(cfg + 0x8c, &c.minHighChestAboveGround, 4);
                    std::memcpy(cfg + 0x90, &c.minLowChestAboveGround, 4);
                    mover[0x89] = 1;  // the probes' origin offset (+0x4c) is a world vector: none
                    std::memcpy(mover + 0x78, &kBodyRadius, 4);
                }
                const Probe* probe(uint64_t handle) const { return handle && handle <= probes.size() ? &probes[handle - 1] : nullptr; }
                // ---- BehaviorBotReactGraph's wall check
                const uint8_t* ComponentFromHandle(uint32_t h) override { return h == 1 ? finder : wam; }
                const uint8_t* HitReactConfig() override { return cfg; }
                uint64_t ActorFromHandle(uint32_t) override { return 1; }
                uint64_t FindComponent(uint64_t, uint32_t) override { return 1; }  // the bot's webbed status component
                bool WebbedActive(uint64_t) override { return true; }             // this is its effect's start
                const uint8_t* FinderFeature(const uint8_t*, uint32_t mask, bool webbedKind, float hi, float lo) override {
                    return tb::TrajectoryQuery(comp, mask, webbedKind, hi, lo, *this);
                }
                const uint8_t* ComponentData(uint64_t) override { return cfg; }
                bool WallStick(const uint8_t* feature) override {
                    uint32_t kind;
                    std::memcpy(&kind, feature + 0x34, 4);
                    if (kind != 5 && kind != 6) return false;  // kind 7 (a surface overhead) is not hosted
                    // BotStateWallStuck's request by MSM2's builder 0x4bd5f0 (msm2/wall_hit.h), queued to the bot host. The host's answers, each a STAND-IN: the bot
                    // is upright at the ped's matrix and unscaled; it has its web tracker (this target's, with its effect) and no webbed status component (the
                    // takes' request has the second joint 0, not 2); the wall is the static world (no entity, joint or moving surface); the reaction has no
                    // parameter 0x73874e82 and the behavior's +0x6c / +0x68 components are not there (the takes' attach mode 1 is the tracker's byte +0x43a, 0
                    // here too); the tracker's notice to its effect 0x16c6f70 and 0x9fa520 / 0x4b1ad0 are not read and do nothing.
                    struct Builder final : tb::WallStickEnv {
                        Env& e;
                        alignas(8) uint8_t actor[0x90]{}, cls[0x10]{};
                        bool queued = false;
                        explicit Builder(Env& env) : e(env) {
                            const uint8_t* object = e.object;
                            std::memcpy(actor, &object, 8);
                        }
                        const uint8_t* BotActor() override { return actor; }
                        const uint8_t* FindComponent(const uint8_t*, uint32_t classRva) override { return classRva == sh::kClsWebbedTracker ? e.w.t.b : nullptr; }
                        void TrackerEffectStuck(const uint8_t*) override {}
                        void InitBase(uint8_t* request) override { std::memset(request, 0, 0x7c); }
                        void HandleInit(uint8_t*) override {}
                        const uint8_t* StateClass() override { return cls; }
                        const uint8_t* EntityActor(const uint8_t*) override { return nullptr; }
                        void HandleFromEntity(uint8_t* handle, const uint8_t*) override { std::memset(handle, 0, 8); }
                        bool HandleSet(const uint8_t*) override { return false; }
                        const uint8_t* MovingSurface(const uint8_t*) override { return nullptr; }
                        msm2::Vec3 CarryDir(const uint8_t*, const msm2::Vec3&, const msm2::Vec3& dir) override { return dir; }
                        msm2::Vec3 CarryPoint(const uint8_t*, const msm2::Vec3& point) override { return point; }
                        bool Parameter(uint8_t*, const uint8_t*) override { return false; }
                        const uint8_t* ComponentFromHandle(const uint8_t*) override { return nullptr; }
                        bool Component6cTest(const uint8_t*) override { return false; }
                        void MarkActor(const uint8_t*, uint32_t, uint32_t) override {}
                        bool SerialUpdate() override { return true; }
                        bool DeferOpen() override { return false; }
                        void DeferState(const uint8_t*, uint32_t) override {}
                        void RequestState(const uint8_t*, const uint8_t* request) override {
                            Vec3 point, normal;
                            std::memcpy(&point, request + 0x38, 12);
                            std::memcpy(&normal, request + 0x44, 12);
                            e.s.o.f->guests->webWall(e.w.ped, request);
                            e.s.o.pendingSticks[e.w.ped] = {e.w.ped, normal, point};
                            queued = true;
                        }
                        void ReactionStarted(uint32_t, uint32_t, uint32_t) override {}
                    } builder(*this);
                    return tb::WallStickRequest(behavior, feature, builder) && builder.queued;
                }
                bool WallKind4(const uint8_t*) override { return false; }
                bool WallHeavy(const uint8_t*) override { return false; }
                bool WallLight(const uint8_t*) override { return false; }
                // ---- the reaction's wall type setup and seed (0x4aecf0 / 0x4aefe0)
                uint32_t TypeHash(const uint8_t*) override { return 0x241361a6; }  // WallHitReactionTypeLight
                bool EventWallStickDistance(const uint8_t*, float* out) override {
                    // the shot's WallStickDistance as its event carries it (the install's; unauthored: the class's default, msm2/web_shooter_config.h)
                    *out = s.o.cfg.shots[0].wallStickDistance;
                    return true;
                }
                const uint8_t* TrajectoryComponent() override { return comp; }
                const uint8_t* Capsule() override { return capsule; }
                const uint8_t* BotObject() override { return object; }
                bool DamagerPosition(const uint8_t*, msm2::Vec3* bot, msm2::Vec3* damager) override {
                    const Vec3 p = row(w.object, 3), h = row(s.o.heroObject, 3);
                    *bot = {p.x, p.y, p.z}, *damager = {h.x, h.y, h.z};
                    return true;
                }
                msm2::Vec3 HitDirection(const uint8_t*) override { return {w.dir.x, w.dir.y, w.dir.z}; }
                void SeedDistance(const msm2::Vec3& d) override { tb::TrajectorySeedDistance(comp, d, *this); }
                void SeedVelocity(const msm2::Vec3& v, float gravity) override { tb::TrajectorySeedVelocity(comp, v, gravity); }
                // ---- the trajectory check's query
                float Dt() override { return s.o.f->dt; }
                uint64_t Actor(const uint8_t*) override { return 0; }  // the probes only take map geometry: no entity to refuse
                const uint8_t* Component(uint64_t, uint32_t) override { return nullptr; }
                bool PointRefused(const uint8_t*) override { return false; }  // 0x6191d0 is not read
                float Asin(float v) override { return std::asin(v); }
                float MoverHeight() override { return 0.0f; }  // the ped stands on the ground
                float ActorY() override { return row(w.object, 3).y; }
                float SideJointUpY() override { return 1.0f; }  // upright
                // ---- its probes
                void ActorRows(msm2::Vec4 rows[4]) override {
                    for (int i = 0; i < 4; ++i) rows[i] = {w.object.r[i].x, w.object.r[i].y, w.object.r[i].z, w.object.r[i].w};
                }
                const uint8_t* Mover() override { return mover; }
                msm2::Vec3 SideJoint() override {
                    Vec3 chest;
                    if (!s.o.f->world->pedBone(w.ped, kChestLocator, &chest)) chest = row(w.object, 3) + Vec3{0.0f, kChestHeight, 0.0f};
                    return {chest.x, chest.y, chest.z};
                }
                msm2::Vec3 ActorPosition() override {
                    const Vec3 p = row(w.object, 3);
                    return {p.x, p.y, p.z};
                }
                void QueryBegin() override {}
                void GroundQueryBegin() override {}
                void QueryEnd() override {}
                uint32_t Sweep(const uint8_t* start, const uint8_t* end, float radius) override {
                    Vec3 a, b;
                    std::memcpy(&a, start, 12);
                    std::memcpy(&b, end, 12);
                    const float len = length(b - a);
                    RayHit hit{};
                    Probe p{};
                    if (len > 1e-5f && s.o.f->world->sweep(a, b, radius, hit) && hit.entity == 0) p = {true, hit.dist / len, hit.normal, hit.pos};
                    probes.push_back(p);
                    return uint32_t(probes.size());
                }
                float LookAhead() override { return kLookAhead; }
                // 0x62d5d0 (ported). STAND-INs: the mover's velocity (its vf16) is the ped's move over the last step; the mover has no gravity word (dev/webopen-1's
                // seeds in the knock-back have none) and the bot is in none of the three states the seed asks for (BotStateFlung, BotStateKnockUp, 0x3f68c0).
                void DefaultSeed() override {
                    struct Seed final : tb::DefaultSeedEnv {
                        const Vec3 v;
                        explicit Seed(const Vec3& vel) : v(vel) {}
                        msm2::Vec3 MoverVelocity() override { return {v.x, v.y, v.z}; }
                        bool FlungState(msm2::Vec3*, float*) override { return false; }
                        bool KnockUpState(msm2::Vec3*, float*) override { return false; }
                        bool ThirdState() override { return false; }
                    } seed(w.vel);
                    tb::TrajectoryDefaultSeed(comp, mover, seed);
                }
                uint64_t Result(const uint8_t* block) override {
                    uint32_t handle;
                    std::memcpy(&handle, block, 4);
                    const Probe* p = probe(handle);
                    return p && p->hit ? handle : 0;
                }
                float Fraction(uint64_t r) override { return probe(r)->fraction; }
                const uint8_t* Entity(uint64_t) override { return nullptr; }
                msm2::Vec3 Normal(uint64_t r) override { return {probe(r)->normal.x, probe(r)->normal.y, probe(r)->normal.z}; }
                msm2::Vec3 Position(uint64_t r) override { return {probe(r)->pos.x, probe(r)->pos.y, probe(r)->pos.z}; }
                uint32_t Word18c0(uint64_t) override { return 0; }
                uint32_t Word1920(uint64_t) override { return 0; }
            } env(*this, w);
            // The four steps of a window, MSM2's (dev/webopen-1). kSetup: the reaction's wall type into the behavior's words and the check's seed by distance, the
            // ported 0x4aecf0 / 0x4aefe0 (the type: a light one that allows the stick, without a check distance, delay or duration of its own, as the takes'
            // words say the class's default is) on a new component (0x4aefe0 makes one). kIssue: the behavior's per-frame call 0x62d9a0 after its update: the
            // default seed when nothing seeded the frame, then IssueCollision, its sweeps answered at once by World::sweep. kRead: the component's batch update
            // 0x62dbc0 at the start of the next frame. kCheck: the wall check 0x4b2810 on the words the countdown left.
            alignas(8) uint8_t behavior[0x4a0] = {}, type[0x38] = {}, owner[0x80] = {};
            const uint32_t wamHandle = 2, special = 5, damager = kHeroSource, damageHash = kStatusWebbedImpact;
            const float noDistance = -1.0f;
            const uint8_t* ownerPtr = owner;
            std::memcpy(behavior + 8, &ownerPtr, 8);
            std::memcpy(behavior + 0x70, &wamHandle, 4);
            std::memcpy(behavior + 0x254, &damageHash, 4);  // the reaction's damage hash and the damager, as the takes' request has them (0xda8cf860, Peter)
            std::memcpy(behavior + 0x320, &damager, 4);
            std::memcpy(behavior + 0x328, &special, 4);
            env.behavior = behavior;
            behavior[0x34] = 8;
            switch (step) {
                case WallStep::kSetup: {
                    std::memset(w.finder, 0, sizeof w.finder);
                    w.probes.clear();
                    const uint32_t handle = 1;  // behavior +0x64 is the component's handle (0x4aefe0)
                    std::memcpy(w.finder + 0x1c, &handle, 4);
                    std::memcpy(w.finder + 0x6cc, &kLookAhead, 4);
                    type[0x28] = 1;
                    std::memcpy(type + 0x2c, &noDistance, 4);
                    tb::WallTypeSetup(behavior, nullptr, type, nullptr, nullptr, nullptr, 0.0f, env);
                    std::memcpy(&w.wallDelay, behavior + 0x3b4, 4);
                    std::memcpy(&w.wallWindow, behavior + 0x3b8, 4);
                    std::memcpy(w.wallTypes, behavior + 0x3b0, 3);
                    return behavior[0x3b0] != 0;
                }
                case WallStep::kIssue:
                    tb::TrajectoryUpdate(w.finder, env);
                    return true;
                case WallStep::kRead:
                    tb::TrajectoryReadResults(w.finder, env);
                    return true;
                case WallStep::kCheck:
                    std::memcpy(behavior + 0x3b0, w.wallTypes, 3);
                    std::memcpy(behavior + 0x3b4, &w.wallDelay, 4);
                    std::memcpy(behavior + 0x3b8, &w.wallWindow, 4);
                    return tb::WallHitCheck(behavior, false, env);
            }
            return false;
        }
        // A ped the bot host cannot give the reaction: the stick decided at once on the setup's seed and window (not MSM2's frames).
        bool wallStickNow(WebTarget& w) {
            return wall(w, WallStep::kSetup) && wall(w, WallStep::kIssue) && wall(w, WallStep::kRead) && wall(w, WallStep::kCheck);
        }
        void setDuration(WebTarget& w, float seconds) {
            std::memcpy(w.effect + 0x50, &seconds, 4);
            std::memcpy(w.effect + 0x54, &seconds, 4);
            w.effectEnd = o.f->now + seconds;
            o.f->world->webbed(w.ped, w.dir, seconds);
        }
        void RefreshEffect(ws::Tracker&) override {}
        void EffectEnded(ws::Tracker& t) override { ws::WebbedEffectEnded(t, *this); }
        // vf +0x78 0x16e5790 (not ported): STAND-IN, the Prius's duration factor.
        float DurationFactor(ws::Tracker& t) override { return t.at<float>(ws::Tracker::kPriusDurationMod); }
        void NotFull(ws::Tracker&) override {}
        float ResolveThreshold(float threshold, const uint8_t*) override { return threshold; }  // identity in the take
        // The web shell on the body (the tracker's CreateShell and its updates): not hosted.
        const void* ShellName(const void*) override { return nullptr; }
        const uint8_t* BotShellConfig(void*) override { return nullptr; }
        void CreateShell(ws::Tracker&, const char*, uint64_t, const void*) override {}
        void ShellDone(ws::Tracker&) override {}
        void ShellUpdate(ws::Tracker&) override {}
        void ShellFull(ws::Tracker&) override {}
        void ShellReset(ws::Tracker&) override {}
        void SetEffectDuration(const uint8_t* effect, float duration) override {
            for (auto& [ped, w] : o.targets)
                if (w->effect == effect) setDuration(*w, duration);
        }
        uint8_t* PostReWebbed(ws::Tracker&) override {
            std::memset(posted, 0, sizeof posted);
            return posted;
        }
        uint32_t Random24() override {  // MSM2 draws from its global Xorshift128; the blockout's jitter is 0 here
            o.rng ^= o.rng << 13, o.rng ^= o.rng >> 17, o.rng ^= o.rng << 5;
            return o.rng >> 8;
        }
        // EventEnv (0x364b440's status entry)
        uint32_t NewStatus(sh::DamageEvent& e) override { return e.at<uint32_t>(sh::DamageEvent::kStatusData + 8)++; }
        uint8_t* StatusEntry(sh::DamageEvent& e, uint32_t index) override {
            return reinterpret_cast<WebEvent*>(&e)->entries[index];
        }
        const uint8_t* TemplateAt(const sh::DamageAction&, uint32_t) override { return nullptr; }
        const void* TemplateData(const uint8_t*) override { return nullptr; }
        void SetTemplate(sh::DamageEvent&, uint32_t, const void*, uint32_t) override {}
    };

    // A shot hit a ped: the DamageEvent of ShotActionDamage (0x364b440 on the web shot's action: type 22 kWebImpact, no
    // damage, kTwitch, the status entry {0x15, StatusAmount}), queued for the next frame. STAND-IN: the action's
    // fields are the take's (ShotWebShooter vf0 fills them from the config; not ported), and vf2 / vf1's falloff,
    // tuner and weak spot are left out (falloff 1, no tuner, no headshot).
    void hitPed(int ped, float status, const Vec3& dir, const Vec3& at) {
        WebTarget& w = target(ped);
        w.dir = dir;
        sh::DamageAction a{};
        a.type = 22;
        a.f18 = 0x15;
        a.f1c = 1;
        a.damageScale = a.statusScale = 1.0f;
        a.kinetic = -1.0f;
        a.damager = kHeroSource;
        auto ev = std::make_unique<WebEvent>();
        ev->ped = ped;
        StatusEnv env(*this);
        sh::BuildEvent(a, ev->e, 0.0f, status, env);
        queued.push_back(std::move(ev));
        // A ped that has not noticed the hero turns to the shooter at the first hit (MSM2: BotStatePlayAnim StandToTense, requested by the bot's BehaviorConfirming; the
        // hits after find it aware, as the takes' second taps do nothing). Before the World marks the ped as struck.
        if (const WorldPed* p = this->ped(ped); f->guests && p && !p->aware) f->guests->webTense(ped, heroPos());
        f->world->webImpact(ped, dir);
        webHits.push_back({ped, at});
    }

    // The frame's web status: the objects' transforms, last frame's events to the trackers (StatusEffectTrackerBase
    // vf10), then the trackers' batch 0x16ae690.
    void statusFrame() {
        // The blanket's record of a wall stick is due when the wall state creates its web patch (BotStateWallStuck's late update: the frame after its enter in the takes).
        if (f->guests)
            for (int ped : f->guests->takeWebPatches())
                if (const auto it = pendingSticks.find(ped); it != pendingSticks.end()) {
                    wallSticks.push_back(it->second);
                    pendingSticks.erase(it);
                }
        heroObject = f->hero;
        actorRecord(heroActor, &heroObject, kHeroSource);
        const uint8_t* actor = heroActor;
        std::memcpy(heroComp + 0x10, &actor, 8);
        const uint32_t source = kHeroSource;
        std::memcpy(heroComp + 0x1c, &source, 4);
        StatusEnv env(*this);
        std::vector<ws::Tracker*> list;
        for (auto it = targets.begin(); it != targets.end();) {
            WebTarget& w = *it->second;
            const WorldPed* p = ped(w.ped);
            if (!p || p->dead) {
                it = targets.erase(it);
                continue;
            }
            w.object = p->m;
            {
                const Vec3 at = row(p->m, 3);
                const float per = w.placed && f->dt > 0.0f ? 1.0f / f->dt : 0.0f;
                w.vel = {(at.x - w.lastPos.x) * per, (at.y - w.lastPos.y) * per, (at.z - w.lastPos.z) * per};
                w.lastPos = at, w.placed = true;
            }
            if (w.react != WebTarget::React::kNone) {
                // BehaviorBotReactGraph's update for the web impact's reaction, MSM2's: the head's countdown of the wall words (0x4a84d0, ported WallWindowStep),
                // then the kind's update 0x4bfa40 (ported ReactKindUpdate): the pending reaction, else the wall check from where the knock-back has the ped, on
                // every update. The first update after the effect's frame is the one that starts the reaction: MSM2's countdown ran there on the words before
                // the reaction's setup, so the new window loses nothing on it.
                // The host's answers in the update, each a STAND-IN: the reaction's start is the bot host's, a frame earlier (MeleeGuests::webImpact at the
                // effect); a later reaction of the bot (a hit of the hero's) is not seen here as a pending one; the bot's BotStateHitReactGame is not asked
                // (the bot host ends its reaction itself: 0x843c90, 0x4b2b00 and the reaction's end vf13 do nothing here); no plummet rescue 0x4bd070, no second
                // result 0x4b6110, no 0x4b2750; the reaction's time +0x3c8 is 0 (vf17 0x4a9d10 is not asked; what sets it is not read); the hit react
                // component stamped nothing this frame (0x4bc740: its +0x3b0, whose writer is not read).
                struct ReactEnv final : msm2::botstate::ReactUpdateEnv {
                    StatusEnv& s;
                    WebTarget& w;
                    const bool starts;
                    bool stuck = false;
                    alignas(8) uint8_t component[0x3b8]{};
                    ReactEnv(StatusEnv& env, WebTarget& t) : s(env), w(t), starts(t.react == WebTarget::React::kStarting) {
                        const double never = -1.0;
                        std::memcpy(component + 0x3b0, &never, 8);
                    }
                    const uint8_t* HitReactState() override { return nullptr; }
                    bool PendingReaction() override { return starts; }
                    bool WallCheck() override { return stuck = s.wall(w, StatusEnv::WallStep::kCheck); }
                    bool PlummetRescue() override { return false; }
                    bool Step4b2eb0(float) override { return false; }
                    bool SecondResult() override { return false; }
                    bool Step4b2750() override { return false; }
                    bool TimedStep(float, float, float, const msm2::Vec3*) override { return false; }
                    const uint8_t* HitReactComponent() override { return component; }
                    double Now() override { return s.o.f->now; }
                    const uint8_t* ActorComponent(uint32_t) override { return nullptr; }
                    bool StampedReaction(uint32_t, const uint8_t*, float) override { return false; }
                    bool HitReactDone(const uint8_t*) override { return false; }
                    bool AfterHitReact() override { return false; }
                    bool StateOver() override { return false; }
                    void End(bool) override {}
                } react(env, w);
                alignas(8) uint8_t behavior[0x4a0] = {};
                if (!react.starts) {
                    env.wall(w, StatusEnv::WallStep::kRead);  // the probes the last frame issued
                    std::memcpy(behavior + 0x3b4, &w.wallDelay, 4), std::memcpy(behavior + 0x3b8, &w.wallWindow, 4);
                    msm2::botstate::WallWindowStep(behavior, f->dt);
                    std::memcpy(&w.wallDelay, behavior + 0x3b4, 4), std::memcpy(&w.wallWindow, behavior + 0x3b8, 4);
                }
                msm2::botstate::ReactKindUpdate(behavior, react);
                if (react.stuck) {
                    w.react = WebTarget::React::kNone;  // stuck: the ped is the wall state's (its own kill)
                } else if (react.starts) {
                    w.react = WebTarget::React::kRunning;
                    env.wall(w, StatusEnv::WallStep::kIssue);  // the setup's seed by distance, from where the ped is now
                } else if (!(w.wallDelay > 0.0f) && !(w.wallWindow > 0.0f)) {
                    w.react = WebTarget::React::kNone;
                    webbedOpen.push_back(w.ped);  // no wall in the window: webbed in the open (the blanket's hook)
                    if (g_oneHit) f->world->hitPed({w.ped, 100.0f, 0, 0.0f});  // OURS: webbed down is the knock-out
                } else {
                    env.wall(w, StatusEnv::WallStep::kIssue);  // nothing seeded this frame: the default seed, the ped's own motion over the look-ahead
                }
            }
            const float left = float(w.effectEnd - f->now);
            std::memcpy(w.effect + 0x50, &left, 4);
            list.push_back(&w.t);
            ++it;
        }
        std::vector<std::unique_ptr<WebEvent>> events;
        events.swap(queued);
        for (auto& ev : events) {
            const auto it = targets.find(ev->ped);
            if (it != targets.end()) ws::HandleDamageEvent(it->second->t, ev->e, env);
        }
        if (!list.empty()) ws::UpdateBatch(list.data(), uint32_t(list.size()), f->dt, env);
    }

    // ---- HomingShotMotion vf53's engine calls for one shot
    struct HomingEnvImpl final : sh::HomingEnv {
        Impl& o;
        Shot& s;
        Mat4 target{};
        HomingEnvImpl(Impl& i, Shot& shot) : o(i), s(shot) {}
        uint64_t LookupTarget() override {
            const WorldPed* p = s.target ? o.ped(s.target) : nullptr;
            if (!p || p->dead) return 0;
            target = p->m;
            return uint64_t(s.target);
        }
        // The order and stamp words tie the motion's update to its target's (the same frame's transform): one frame
        // on the host.
        uint16_t ActorOrder(uint64_t) override { return 0; }
        uint16_t SelfOrder() override { return 1; }
        uint32_t ActorStamp(uint64_t) override { return 0; }
        void SetSelfStamp(uint32_t) override {}
        const Mat4* ActorMatrix(uint64_t) override { return &target; }
        void AdjustTarget(Vec3*, uint64_t) override {}  // motion vf62: ShotMotionWebShooter's is the base's no-op
        uint64_t CameraComponent(uint64_t) override { return 0; }  // off-camera breakoff: the limit is negative
        uint64_t CameraFrustum(uint64_t) override { return 0; }
        bool InFrustum(uint64_t) override { return true; }
        uint64_t LookupShot() override { return 1; }
        Vec3 ShotPosition(uint64_t) override { return s.pos; }
        Vec3 Travel() override { return s.pos - s.from; }
        void SelfRelease() override {}
        uint64_t LookupOwner() override { return 0; }
        uint32_t OwnerStamp(uint64_t) override { return 0; }
        uint32_t SelfStamp() override { return 0; }
    };
};

HostWebShooter::HostWebShooter(const wp::WebShooterConfig& config, const ws::WebbedConfig& webbed)
    : m_(std::make_unique<Impl>(config, webbed)) {}
HostWebShooter::~HostWebShooter() = default;

void HostWebShooter::reset() {
    Impl& m = *m_;
    m.resetWeapon();
    m.tmWords = {};
    m.proc = {};
    m.local = {};
    m.active = m.requested = m.firing = false, m.entities.clear();
    m.airRequested = m.airAllowed = m.airActive = false;
    m.resetHeroTime();
    m.chargeCount = 0;
    m.chargeUntil = -1;
    m.ammo = m.cfg.maxAmmo;
    m.lastShot = -1e9;
    m.vibrationDue = 0;
    m.hitSounds.clear();
    m.splashPed = m.splashHits = 0;
    m.shots.clear();
    m.flying.clear();
    m.targets.clear();
    m.queued.clear();
}

void HostWebShooter::weapon(const WebShooterFrame& f) {
    Impl& m = *m_;
    m.cur = f;
    const Impl::Use use(m, f);
    // STAND-IN (webshooter.h): the recharge (one charge per 1 / RechargeRate seconds after RechargeDelay).
    if (m.ammo < m.cfg.maxAmmo && f.now - m.lastShot >= m.cfg.rechargeDelay)
        m.ammo = std::fmin(m.cfg.maxAmmo, m.ammo + m.cfg.rechargeRate * f.dt);
}

bool HostWebShooter::transition(const WebShooterFrame& f, uint32_t flags) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
    if (m.mgr.kind == 0) return false;
    Impl::TransitionEnv env(m);
    m.requested = false;
    if (!st::TransitionWeapon(m.tmWords, f.frame, flags, 0, nullptr, env)) return false;
    return m.requested;
}

bool HostWebShooter::transitionAir(const WebShooterFrame& f, uint32_t flags) {
    Impl& m = *m_;
    m.cur = f;
    const Impl::Use use(m, f);
    if (m.mgr.kind == 0) return false;
    Impl::TransitionEnv env(m);
    m.airRequested = false;
    m.airAllowed = true;
    const bool taken = st::TransitionWeapon(m.tmWords, f.frame, flags, 0, nullptr, env);
    m.airAllowed = false;
    if (!taken) return false;
    return m.airRequested;
}

const st::AirFireData& HostWebShooter::airRequest() const { return m_->airData; }
AirFireWeapon& HostWebShooter::airWeapon() { return m_->airWeapon_; }

void HostWebShooter::enter(const WebShooterFrame& f) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
    if (!m.requested) throw std::logic_error("web shooter: entered without its request");
    m.requested = false;
    m.active = true;
    m.proc = {};
    m.local = {};
    Impl::ProcEnv pe(m);
    Impl::LocalEnv le(m);
    const uint8_t* req = reinterpret_cast<const uint8_t*>(&m.request);
    st::StationaryProcOnEnter(m.proc, req, pe);
    st::StationaryLocalInit(m.local, le);
    st::StationaryLocalOnEnter(m.local, req, le);
    reinterpret_cast<uint8_t*>(&m.local)[0x25] = 1;
    // HeroWeaponStateFiring's entry on the hero state's frame: in MSM2 the weapon's poll runs after the hero's transitions and its 0x146e350 asks for the state now
    // that the manager's mode is the fire state's (dev/webshot-5 4071: HeroStateStationaryFire, the triggers' read, HeroWeaponStateFiring, in this order).
    m.startFiring();
}

bool HostWebShooter::check(const WebShooterFrame& f) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
    Impl::LocalEnv le(m);
    return st::StationaryLocalCheck(m.local, le);
}

void HostWebShooter::step(const WebShooterFrame& f) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
    Impl::ProcEnv pe(m);
    Impl::LocalEnv le(m);
    st::StationaryFireProc* procs[1] = {&m.proc};
    st::StationaryFireLocal* locals[1] = {&m.local};
    st::StationaryProcBatch(procs, 1, f.dt, pe);
    st::StationaryLocalBatchA(locals, 1, le);
    st::StationaryLocalBatchB(locals, 1, le);
}

void HostWebShooter::exit(const WebShooterFrame& f) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
    Impl::ProcEnv pe(m);
    Impl::LocalEnv le(m);
    st::StationaryLocalOnExit(m.requested ? 0xb2524a0 : 0, le);
    st::StationaryProcOnExit(pe);
    m.active = false;  // HeroWeaponStateFiring lives on: its update ends it once its shot has left and the manager's stance is another
}

void HostWebShooter::drop() {
    Impl& m = *m_;
    m.active = m.requested = m.firing = false, m.entities.clear();
    m.airRequested = m.airAllowed = m.airActive = false;
    m.resetHeroTime();
    m.resetWeapon();
}

void HostWebShooter::heroTimeScale(float heroDt, float worldDt, FinisherFeel& feel) {
    Impl& m = *m_;
    m.feel = &feel;
    if (!m.watchStarted) m.resetHeroTime();  // the manager's first state (reset() has not necessarily run)
    Impl::HeroTimeEnv e(m, worldDt);
    tsc::HeroUpdate(m.heroTime, feel.system(), heroDt, e);
    // The hero cache's pass 0xf081c0 then runs the manager's channel watcher 0x11009b0: a channel's fall or rise is an event to the hero (the takedown's time
    // scale sounds, hero_aud_shared). The scales are the last resolve's.
    struct Announce final : tsc::ChannelEnv {
        void Post(uint32_t hash, uint32_t channel) override { std::memcpy(sendActorEvent(hash) + 0x138, &channel, 4); }
    } announce;
    tsc::HeroChannelEvents(m.heroTime, feel.system(), announce);
}

void HostWebShooter::heroTimeScaleMatch(float heroDt, float global) {
    Impl& m = *m_;
    if (m.matchLive) {  // the component's update 0x3367fc0 (ActorTimeScaleMatchSystem 0x33685f0), then the actor's 0x28a6230
        bool disable = false;
        const float scale = tsc::MatchUpdate(m.match, double(global), heroDt, &disable);
        if (disable) {
            m.matchLive = false;
            tsc::SetActorTimeScale(&m.actorRequested, 1.0f);
        }
        tsc::SetActorTimeScale(&m.actorRequested, scale);
    }
    // STAND-IN for the engine's pass over the actors whose scale changed (the queue 0xc0bec88, not read): the requested scale is the actor's and his
    // components' by their next update (dev/airfire-1: the Local's +0x18 has it on the next frame).
    m.actorScale = m.actorRequested;
}

std::string fireAnimStatus(const ag::Graph& graph) {
    struct Hand {
        int layer;
        uint32_t cls;
        char tag;
    };
    std::string out;
    for (const Hand& h : {Hand{3, 0x10dfef3d, 'L'}, Hand{4, 0x7da387ea, 'R'}})
        for (const ag::Instance* in : graph.Layer(h.layer)) {
            if (in->cls->hash() != h.cls) continue;
            char one[24];
            std::snprintf(one, sizeof one, "%c%.2f@%.3f", h.tag, in->weight, in->phase);
            out += (out.empty() ? "" : ";") + std::string(one);
        }
    return out.empty() ? "-" : out;
}

float HostWebShooter::heroActorScale() const { return m_->actorScale; }

void HostWebShooter::shots(const WebShooterFrame& f) {
    Impl& m = *m_;
    m.cur = f;
    const Impl::Use use(m, f);
    m.dueSounds();
    // The weapon states' frame comes after the hero's transitions (dev/webshot-5: a frame's hero state changes, then the triggers' read, then the weapon state's):
    // the poll and the Firing request, then the Firing state's shot.
    m.pollFrame();
    if (m.firing) {  // the batch 0x146eff0: the update 0x1470ff0, the base animation 0x14702a0 and the animations' weights 0x1470990, on the hero actor's dt
        Impl::FiringEnvImpl fe(m);
        wp::FiringUpdate(m.firingState, m.mgr, fe);
        if (m.firing) {
            Impl::AnimEnv ae(m);
            const uint8_t debug[3]{};  // the three bytes at 0xb263aa1 (a debug switch)
            wp::FiringBaseAnim(m.firingState, m.mgr, debug, ae);
            wp::FiringWeights(m.firingState, m.mgr, f.dt, ae);
        }
    }
    m.statusFrame();
    m.flying.clear();
    const wp::WebShooterShot& c = m.cfg.shots[0];
    for (size_t i = 0; i < m.shots.size();) {
        Shot& s = m.shots[i];
        Impl::HomingEnvImpl env(m, s);
        sh::HomingStep(s.m(), f.worldDt, env);
        if (s.created) {
            s.created = false;
            m.flying.push_back({s.from, s.pos, s.id, s.origin, normalized(s.m().velocity), false, 0, s.right});
            ++i;
            continue;
        }
        // STAND-IN (webshooter.h): the shot's move and this frame's segment against the map and the peds.
        s.from = s.pos;
        const Vec3 v = s.m().velocity;
        const Vec3 to{s.pos.x + v.x * f.worldDt, s.pos.y + v.y * f.worldDt, s.pos.z + v.z * f.worldDt};
        s.m().flightTime += f.worldDt;
        RayHit hit;
        bool done = false;
        int struck = 0, material = 0;
        Vec3 at = to;
        if (const WorldPed* p = s.target ? m.ped(s.target) : nullptr) {
            // the target's body: a capsule of the shot's impact radius around its spine
            const Vec3 chest = point(p->m, {0.0f, 1.0f, 0.0f});
            const Vec3 d = to - s.from, w = chest - s.from;
            const float l2 = dot(d, d), t = l2 > 0.0f ? std::fmin(1.0f, std::fmax(0.0f, dot(w, d) / l2)) : 0.0f;
            const Vec3 near{s.from.x + d.x * t, s.from.y + d.y * t, s.from.z + d.z * t};
            const Vec3 off = chest - near;
            if (std::fabs(off.y) < 0.9f && std::hypot(off.x, off.z) < 0.35f + c.collRadiusImpact) {
                struck = s.target;
                at = near;
            }
        }
        if (struck) {
            done = true;
        } else if (f.world->ray(s.from, to, hit)) {
            done = true;
            at = hit.pos;
            material = hit.material;
            if (hit.entity && !hit.vehicle && m.ped(hit.entity)) struck = hit.entity;
        }
        s.travelled += length(at - s.from);
        s.pos = at;
        const bool last = done || s.travelled > c.range || s.m().flightTime > c.flightTime;
        m.flying.push_back({s.from, s.pos, s.id, s.origin, normalized(v), last, struck, s.right});
        moveShotSound(s.id, at.x, at.y, at.z);
        if (done) m.hitSounds.push_back({s.id, at, struck ? 0 : material, struck});
        if (struck) m.hitPed(struck, s.status, normalized(v), at);
        if (last) {
            m.shots.erase(m.shots.begin() + long(i));
        } else {
            ++i;
        }
    }
}

bool HostWebShooter::active() const { return m_->active; }
const std::vector<WebShot>& HostWebShooter::flying() const { return m_->flying; }
std::vector<HostWebShooter::WallStick> HostWebShooter::takeWallSticks() { return std::exchange(m_->wallSticks, {}); }
std::vector<int> HostWebShooter::takeWebbedOpen() { return std::exchange(m_->webbedOpen, {}); }
std::vector<HostWebShooter::WebHit> HostWebShooter::takeWebHits() { return std::exchange(m_->webHits, {}); }
bool HostWebShooter::shellHeld(int ped) const {
    const auto it = m_->targets.find(ped);
    if (it == m_->targets.end()) return true;
    const ws::Tracker& t = it->second->t;
    return !(0.0f >= t.at<float>(ws::Tracker::kAmount)) || t.at<uint32_t>(ws::Tracker::kEffect) != 0;
}

}  // namespace msm2host
