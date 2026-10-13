// The RB web shooter on the host (webshooter.h).
#include "webshooter.h"

#include <utility>

#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

#include "air.h"
#include "coords.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/pose.h"
#include "msm2/shot_motion.h"
#include "msm2/state_direction.h"
#include "msm2/state_air_fire.h"
#include "msm2/state_stationary_fire.h"
#include "msm2/state_weapon_fire.h"
#include "msm2/status_tracker.h"
#include "msm2/weapon_manager.h"
#include "msm2/web_shooter_config.h"
#include "ported.h"
#include "msm2/wall_hit.h"
#include "msm2/wall_trajectory.h"
#include "rangedtarget.h"
#include "wam.h"
#include "webstrike.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace sh = msm2::shot;
namespace st = msm2::state;
namespace wp = msm2::weapon;
namespace ws = msm2::status;

namespace {
// The stand-in's range (the WAM's ped radius, Ported kWamPedRadius) and the cosine of its half angle around the camera's forward.

constexpr uint32_t kStationaryTypeId = 0x9e52a28e;  // u32 global 0xb25242c, as dev/webshot-3's requests have it
constexpr uint32_t kCombatLocation = 0x3b8958d4;    // the graph tag 0xfbb0a0 sets
constexpr uint32_t kWeaponHandle = 1;               // the host's one weapon (the web shooter) and its object
constexpr uint64_t kWeapon = 1;
constexpr uint64_t kFiring = 1;                     // the HeroWeaponStateFiring component while a fire runs
// STAND-IN (webshooter.h): frames from the hero state's entry to the shot (dev/webshot-2: the fire two frames after
// HeroWeaponStateFiring's entry).
constexpr int kFireFrames = 2;
// STAND-IN: in the air the shot leaves three frames after a Firing re-entry by a later tap (dev/airfire-1: 5 of 5), two after the entry
// the state's request made (4 of 5).
constexpr int kAirReFireFrames = 3;
constexpr uint32_t kAirFireTypeId = 0x2d98316e;  // u32 global 0xb23935c, as dev/airfire-1's requests have it
// STAND-IN: HeroWeaponStateFiring's lifetime in the air from its last entry (dev/airfire-1: 44 frames; 0.48 s of the take's sim dt in
// the four chained entries, 0.53 s in the single one) and the firing-over test 0x115e000's delay from the state's entry (the first
// CheckTransitions that stops answering vf25 true: 0.263 s after a chain's first entry, 0.214 s in the single shot).
constexpr double kAirFiringSeconds = 0.48, kAirOverSeconds = 0.263;
// STAND-IN: HeroWeaponStateFiring on the ground, from dev/webshot-4 and -5 (the state is not ported: its timers come from the fire animation's record in 0x146f900). It leaves
// for HeroWeaponStateIdleReady 39 frames after its last entry (seven chains of three taps, every one; a later tap re-enters it at once), and the manager's firing-over test
// 0x115e000 compares its time with +0x17c = 0.1333 s (the value at every firing_exit; -1 before the entry). The hero's HeroStateStationaryFire has no end of its own in the
// takes: it stays 336 .. 454 frames after its entry until the harness's stick starts HeroStateRun (the same or the next frame), 919 until a hit.
constexpr double kGroundFiringSeconds = 39.0 / 60.0;
constexpr float kGroundOverSeconds = 0.1333f;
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
//   distance for the charged blast (2.5) and not for the plain shot, whose event carries 1.0 in the takes (kWallStickDefault: the class's own value). The takes'
//   feature carries the velocity 21.97 m/s, 1.45 m over the check's look-ahead of 0.066 s: kBodyRadius is that 1.45 less the 1.0, a STAND-IN for the radius, used
//   as the mover's radius word (+0x78) of the probes too;
// - the window +0x3b8: the type's MaxDuration, or 0.1 s (the constant 0x52f7de8) when it has none; its Delay +0x3b4 (0). The hunter's react graph authors no
//   WallHitReactionType on its StatusWebbedImpact knock-back node (the holder at +0xf0 of the node's definition is null), so the type is the class's own: light, the
//   stick allowed, no delay, the 0.1 s window (the takes: types 1 / 0 / 1, delay 0, 0.083 s left at the call).
// - the call: dev/webshot-4 frames 3996 -> 3998 and dev/webshot-5 4117 -> 4119 (dev/webwall-1's hunter moves from 4029): the reaction (BotStateHitReactGame) starts on the
//   effect's frame, the one recorded call of 0x4b2810 comes two frames later with one frame of the window spent, and its wall stick request moves the bot to
//   BotStateWallStuck on that frame. Two frames of the takes' 60 fps; whether MSM2 asks again later in the window is not recorded.
constexpr float kWallStickDefault = 1.0f, kBodyRadius = 0.45f;
constexpr float kLookAhead = 0.066f;   // the f32 global 0x991f9c8 (its value in the image): the trajectory check's look-ahead time
constexpr float kChestHeight = 1.2f;   // STAND-IN where the World has no igLoc_chest bone for the ped
const uint32_t kChestLocator = msm2::assets::NameHash("igLoc_chest");  // 0x33e832a0
constexpr float kWallWindow = 0.1f;
constexpr double kWallCheckAfter = 2.0 / 60.0, kWallWindowFrom = 1.0 / 60.0;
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
    double reactStart = -1.0;         // the web impact's reaction started then and its wall window is open (-1: no window)
    float wallWindow = 0.0f;          // that window's length (behavior +0x3b8 as 0x4aecf0 sets it)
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
    Vec3 pos{}, from{};
    int target = 0;       // the ped it homes on (0: none)
    float travelled = 0;  // metres
    float status = 0;     // the hit's StatusAmount
    sh::HomingMotion& m() { return *reinterpret_cast<sh::HomingMotion*>(motion); }
};

}  // namespace

struct HostWebShooter::Impl {
    std::vector<HostWebShooter::WallStick> wallSticks;  // HostWebShooter::takeWallSticks
    std::map<int, HostWebShooter::WallStick> pendingSticks;  // requested; the blanket's record follows when the wall state creates its web patch
    std::vector<int> webbedOpen;                        // HostWebShooter::takeWebbedOpen
    std::vector<int> webHits;                           // HostWebShooter::takeWebHits
    wp::WebShooterConfig cfg;
    wp::WeaponManager mgr{};
    st::WeaponTmWords tmWords{};
    st::StationaryFireProc proc{};
    st::StationaryFireLocal local{};
    const WebShooterFrame* f = nullptr;
    bool active = false, requested = false, wasDown = false;
    st::StationaryFireData request{};
    double entered = 0;     // the state's entry time (0x3673d70's base)
    // STAND-IN (webshooter.h): the weapon. `ammo` charges, the last shot's time, the frames to the pending shot (-1:
    // none), the firing component's +0x194 (a shot is pending) and its entry time.
    float ammo = 0;
    double lastShot = -1e9;
    int fireIn = -1;
    bool firing = false, firingPending = false;
    double firingEntered = 0;
    bool rightHand = true;
    std::vector<Shot> shots;
    std::vector<WebShot> flying;
    // HeroStateAirFire's weapon side: the request, whether the state runs, whether the Firing component was entered by it (it ends by
    // time, not with the state), its first entry, HeroWAMUser's counter and its window's end, and the last frame given (the state
    // calls reach the weapon between the frames' own calls).
    st::AirFireData airData{};
    bool airRequested = false, airAllowed = false, airActive = false, airFiring = false;
    double airEntered = 0, chargeUntil = -1;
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
        uint8_t FiringF194(uint64_t) override { return o.firingPending; }
        float FiringF17c(uint64_t) override { return o.active ? kGroundOverSeconds : 0.0f; }
        float FiringTime(uint64_t) override { return float(o.f->now - o.firingEntered); }
    };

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

    // STAND-IN (webshooter.h): HeroWeaponStateFiring's entry, its shot `frames` later. HeroWAMUser's listener 0xfba320 counts the entry.
    void startFiring(int frames = kFireFrames) {
        firing = firingPending = true;
        firingEntered = f->now;
        fireIn = frames;
        if (f->now >= chargeUntil) chargeCount = 0;
        ++chargeCount;
        chargeUntil = f->now + kChargeWindow;
    }

    // STAND-IN (webshooter.h): the shot's creation, at the firing hand toward the aim point.
    void fire() {
        const wp::WebShooterShot& c = cfg.shots[0];
        const WorldPed* t = rangedTarget();
        Shot s;
        s.pos = s.from = hand(rightHand);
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
        firingPending = false;
        f->hooks->weaponFired();  // WeaponBase vf95 posts the WeaponFiredEvent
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
        bool firingOver() override { return !o.firing || o.cur.now - o.airEntered >= kAirOverSeconds; }
        bool firingActive() override { return o.firing; }
        void entered() override {
            const Use use(o, o.cur);
            o.airActive = o.airFiring = true;
            o.airEntered = o.cur.now;
            o.startFiring(kFireFrames);
        }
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
            // MSM2's order: the effect's start sends the bot the StatusWebbedImpact event, the react graph answers with the knock-back (MeleeGuests::webImpact:
            // React_ImpactWeb), and that reaction's wall window decides the stick (Impl::wallWindow, each frame). A ped the bot host cannot give the reaction (it
            // is in a reaction of the hero's, or no bot host) is decided here at once: the wall, else the World's stand-in.
            if (o.f->guests && o.f->guests->webImpact(w.ped, w.dir)) {
                w.reactStart = o.f->now;
                w.wallWindow = 0.0f;
                wallStick(w, 0.0f, &w.wallWindow);  // the window the reaction's wall type sets up (0 without one: no check)
            } else if (!o.f->guests || !wallStick(w, kWallWindow)) {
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
        bool wallStick(WebTarget& w, float left, float* window = nullptr) {
            namespace tb = msm2::botstate;
            struct Env final : tb::WallHitEnv, tb::WallSetupEnv, tb::TrajectoryEnv, tb::TrajectoryProbeEnv {
                StatusEnv& s;
                WebTarget& w;
                alignas(8) uint8_t finder[8]{}, wam[0x110]{}, cfg[0xc0]{}, comp[0x748]{}, mover[0x720]{}, capsule[0x78]{}, object[0x80]{};
                const uint8_t* behavior = nullptr;  // the behavior image of this check (the wall stick's request reads its damager and damage hash)
                struct Probe {
                    bool hit;
                    float fraction;
                    Vec3 normal, pos;
                };
                std::vector<Probe> probes;  // a query's handle is its index + 1
                Env(StatusEnv& env, WebTarget& t) : s(env), w(t) {
                    const ws::WebbedConfig& c = s.o.webbedCfg;
                    cfg[0x70] = c.canWallFlop, cfg[0x88] = c.canStickToWalls, cfg[0x89] = c.canCarHoodFlip;
                    // ImpactWebDistToWallStuck: the install's, else kWallStickDefault (the class's own value is not in the install; it must not be 0 for a stick)
                    const float stuck = c.wallStuckDistance > 0.0f ? c.wallStuckDistance : kWallStickDefault, one = 1.0f;
                    std::memcpy(cfg + 0xac, &stuck, 4);
                    std::memcpy(cfg + 0xb8, &c.lightWallDistance, 4);
                    wam[0x108] = 1;  // the WAMTarget's webbed bit: this is the bot's webbing
                    std::memcpy(capsule + 0x70, &kBodyRadius, 4);
                    const Vec3 up = row(w.object, 1), fwd = row(w.object, 2);
                    std::memcpy(object + 0x10, &up, 12);
                    std::memcpy(object + 0x20, &fwd, 12);
                    std::memcpy(object + 0x74, &one, 4);
                    std::memcpy(object + 0x78, &one, 4);
                    const uint32_t handle = 1;
                    std::memcpy(comp + 0x1c, &handle, 4);
                    std::memcpy(comp + 0x6cc, &kLookAhead, 4);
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
                    // the shot's WallStickDistance as its event carries it: the install's, else the class's 1.0 (the takes' event)
                    const float authored = s.o.cfg.shots[0].wallStickDistance;
                    *out = authored > 0.0f ? authored : kWallStickDefault;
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
                void DefaultSeed() override {}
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
            // The reaction's wall type is set up and its check seeded by the ported 0x4aecf0 / 0x4aefe0 (the type: a light one that allows the stick, without a
            // check distance, delay or duration of its own, as the takes' words say the class's default is); the bot's WallHitTrajectoryCheck is then issued, its
            // sweeps answered at once by World::sweep (MSM2 reads them a frame later), and asked by the wall check. `window`: only the setup's window is wanted.
            alignas(8) uint8_t behavior[0x4a0] = {}, type[0x38] = {}, owner[0x80] = {};
            const uint32_t finderHandle = 1, wamHandle = 2, special = 5, damager = kHeroSource, damageHash = kStatusWebbedImpact;
            const float noDistance = -1.0f;
            const uint8_t* ownerPtr = owner;
            std::memcpy(behavior + 8, &ownerPtr, 8);
            std::memcpy(behavior + 0x70, &wamHandle, 4);
            std::memcpy(behavior + 0x254, &damageHash, 4);  // the reaction's damage hash and the damager, as the takes' request has them (0xda8cf860, Peter)
            std::memcpy(behavior + 0x320, &damager, 4);
            std::memcpy(behavior + 0x328, &special, 4);
            env.behavior = behavior;
            behavior[0x34] = 8;
            type[0x28] = 1;
            std::memcpy(type + 0x2c, &noDistance, 4);
            tb::WallTypeSetup(behavior, nullptr, type, nullptr, nullptr, nullptr, 0.0f, env);
            if (window) {
                std::memcpy(window, behavior + 0x3b8, 4);
                return behavior[0x3b0] != 0;
            }
            if (!behavior[0x3b0]) return false;
            (void)finderHandle;  // behavior +0x64 is the component's handle (0x4aefe0)
            std::memcpy(behavior + 0x3b8, &left, 4);  // the window's countdown is the host's (0x4a84d0 is not ported)
            tb::TrajectoryUpdate(env.comp, env);
            tb::TrajectoryReadResults(env.comp, env);
            return tb::WallHitCheck(behavior, false, env);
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
    void hitPed(int ped, float status, const Vec3& dir) {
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
        f->world->webImpact(ped, dir);
        webHits.push_back(ped);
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
            if (w.reactStart >= 0.0) {
                // The reaction's wall window: the check from kWallCheckAfter on, from where the knock-back has the ped, until the window is spent.
                const double since = f->now - w.reactStart;
                if (since > kWallCheckAfter - 1e-4) {
                    const float open = w.wallWindow - float(since - kWallWindowFrom);
                    if (open > 0.0f && env.wallStick(w, open)) {
                        w.reactStart = -1.0;  // stuck: the ped is the wall state's (its own kill)
                    } else if (!(open > 0.0f)) {
                        w.reactStart = -1.0;
                        webbedOpen.push_back(w.ped);  // no wall in the window: webbed in the open (the blanket's hook)
                        if (g_oneHit) f->world->hitPed({w.ped, 100.0f, 0, 0.0f});  // OURS: webbed down is the knock-out
                    }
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
    m.mgr = {};
    m.tmWords = {};
    m.proc = {};
    m.local = {};
    m.active = m.requested = m.wasDown = m.firing = m.firingPending = false;
    m.airRequested = m.airAllowed = m.airActive = m.airFiring = false;
    m.chargeCount = 0;
    m.chargeUntil = -1;
    m.fireIn = -1;
    m.ammo = m.cfg.maxAmmo;
    m.lastShot = -1e9;
    m.shots.clear();
    m.flying.clear();
    m.targets.clear();
    m.queued.clear();
}

void HostWebShooter::weapon(const WebShooterFrame& f) {
    Impl& m = *m_;
    m.cur = f;
    const Impl::Use use(m, f);
    // STAND-IN (webshooter.h): the Firing component entered by HeroStateAirFire ends by time.
    if (m.airFiring && m.firing && f.now - m.firingEntered >= kAirFiringSeconds) m.firing = m.airFiring = false;
    // STAND-IN: the same on the ground (HeroWeaponStateFiring -> IdleReady inside the hero's fire state).
    if (m.active && m.firing && !m.firingPending && f.now - m.firingEntered >= kGroundFiringSeconds) m.firing = false;
    // STAND-IN (webshooter.h): the recharge (one charge per 1 / RechargeRate seconds after RechargeDelay) and the
    // try-fire decision (a press with a charge left asks for the shot: the manager's slot, kind and mode).
    if (m.ammo < m.cfg.maxAmmo && f.now - m.lastShot >= m.cfg.rechargeDelay)
        m.ammo = std::fmin(m.cfg.maxAmmo, m.ammo + m.cfg.rechargeRate * f.dt);
    const bool pressed = f.fireDown && !m.wasDown;
    m.wasDown = f.fireDown;
    if (pressed && m.ammo >= 1.0f && m.fireIn < 0) {
        if (m.active) {
            // HeroWeaponStateFiring again inside the hero's fire state (dev/webshot-3: three Firing entries under
            // one HeroStateStationaryFire).
            m.startFiring();
        } else if (m.airActive) {
            // The same in HeroStateAirFire (dev/airfire-1: the later taps enter Firing only).
            m.airFiring = true;
            m.startFiring(kAirReFireFrames);
        } else {
            m.mgr.slot = 0;
            m.mgr.kind = 1;
            m.mgr.handle = kWeaponHandle;
            m.mgr.mode = 3;
        }
    } else if (!m.active && !m.airActive) {
        m.mgr.kind = 0;  // a press no state took this frame is dropped
    }
}

bool HostWebShooter::transition(const WebShooterFrame& f, uint32_t flags) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
    if (m.mgr.kind == 0) return false;
    Impl::TransitionEnv env(m);
    m.requested = false;
    if (!st::TransitionWeapon(m.tmWords, f.frame, flags, 0, nullptr, env)) return false;
    m.mgr.kind = 0;  // STAND-IN: the weapon's request is taken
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
    m.mgr.kind = 0;  // STAND-IN: the weapon's request is taken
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
    m.active = false;
    if (!m.requested) m.firing = false;  // STAND-IN: HeroWeaponStateFiring ends with the hero's fire state
}

void HostWebShooter::drop() {
    Impl& m = *m_;
    m.active = m.requested = m.firing = m.firingPending = false;
    m.airRequested = m.airAllowed = m.airActive = m.airFiring = false;
    m.fireIn = -1;
    m.mgr = {};
}

void HostWebShooter::shots(const WebShooterFrame& f) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
    if (m.fireIn >= 0 && m.fireIn-- == 0) m.fire();
    m.statusFrame();
    m.flying.clear();
    const wp::WebShooterShot& c = m.cfg.shots[0];
    for (size_t i = 0; i < m.shots.size();) {
        Shot& s = m.shots[i];
        Impl::HomingEnvImpl env(m, s);
        sh::HomingStep(s.m(), f.dt, env);
        // STAND-IN (webshooter.h): the shot's move and this frame's segment against the map and the peds.
        s.from = s.pos;
        const Vec3 v = s.m().velocity;
        const Vec3 to{s.pos.x + v.x * f.dt, s.pos.y + v.y * f.dt, s.pos.z + v.z * f.dt};
        s.m().flightTime += f.dt;
        RayHit hit;
        bool done = false;
        int struck = 0;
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
            if (hit.entity && !hit.vehicle && m.ped(hit.entity)) struck = hit.entity;
        }
        s.travelled += length(at - s.from);
        s.pos = at;
        m.flying.push_back({s.from, s.pos});
        if (struck) m.hitPed(struck, s.status, normalized(v));
        if (done || s.travelled > c.range || s.m().flightTime > c.flightTime) {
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
std::vector<int> HostWebShooter::takeWebHits() { return std::exchange(m_->webHits, {}); }
bool HostWebShooter::shellHeld(int ped) const {
    const auto it = m_->targets.find(ped);
    if (it == m_->targets.end()) return true;
    const ws::Tracker& t = it->second->t;
    return !(0.0f >= t.at<float>(ws::Tracker::kAmount)) || t.at<uint32_t>(ws::Tracker::kEffect) != 0;
}

}  // namespace msm2host
