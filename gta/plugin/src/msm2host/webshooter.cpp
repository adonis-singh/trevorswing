// The RB web shooter on the host (webshooter.h).
#include "webshooter.h"

#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

#include "coords.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/pose.h"
#include "msm2/shot_motion.h"
#include "msm2/state_direction.h"
#include "msm2/state_stationary_fire.h"
#include "msm2/state_weapon_fire.h"
#include "msm2/weapon_manager.h"
#include "msm2/web_shooter_config.h"
#include "ported.h"
#include "wam.h"
#include "webstrike.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace sh = msm2::shot;
namespace st = msm2::state;
namespace wp = msm2::weapon;

namespace {

constexpr uint32_t kStationaryTypeId = 0x9e52a28e;  // u32 global 0xb25242c, as dev/webshot-3's requests have it
constexpr uint32_t kCombatLocation = 0x3b8958d4;    // the graph tag 0xfbb0a0 sets
constexpr uint32_t kWeaponHandle = 1;               // the host's one weapon (the web shooter) and its object
constexpr uint64_t kWeapon = 1;
constexpr uint64_t kFiring = 1;                     // the HeroWeaponStateFiring component while a fire runs
// STAND-IN (webshooter.h): frames from the hero state's entry to the shot (dev/webshot-2: the fire two frames after
// HeroWeaponStateFiring's entry).
constexpr int kFireFrames = 2;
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

    // The frame of the running call: the hooks re-enter (the window's TM +0x688 asks transition() inside check()).
    struct Use {
        Impl& m;
        const WebShooterFrame* prev;
        Use(Impl& i, const WebShooterFrame& f) : m(i), prev(i.f) { m.f = &f; }
        ~Use() { m.f = prev; }
    };

    explicit Impl(const wp::WebShooterConfig& c) : cfg(c) {
        if (cfg.shots.empty() || !(cfg.shots[0].flightSpeed > 0.0f) || !(cfg.maxAmmo > 0.0f))
            throw std::runtime_error("web shooter: the install's config has no default shot, FlightSpeed or MaxAmmo");
        ammo = cfg.maxAmmo;
    }

    ag::Graph& g() { return f->anim->heroGraph(); }
    st::TransitionWindow& window() { return *reinterpret_cast<st::TransitionWindow*>(local.timer); }
    Vec3 heroPos() const { return row(f->hero, 3); }

    // STAND-IN for HeroRangedTargetCollider 0x10481a0 (webstrike.h's): the nearest enemy ped within the range and
    // cone around the camera's forward.
    const WorldPed* rangedTarget() {
        const Vec3 fwd = row(f->camera, 2), h = heroPos();
        const WorldPed* best = nullptr;
        float bestD = kRangedTargetRange;
        for (const WorldEnemy& e : *f->enemies) {
            if (e.rider) continue;
            const Vec3 d = e.pos - h;
            const float l = length(d);
            if (!(l < bestD) || l < 0.5f || dot(d, fwd) < kRangedTargetCone * l) continue;
            const uint32_t handle = f->wam->pedHandle(e.entity);
            const uint64_t a = handle ? f->wam->actorOf(handle) : 0;
            const WorldPed* p = a ? f->wam->pedInfo(a) : nullptr;
            if (!p || p->dead) continue;
            best = p, bestD = l;
        }
        return best;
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
        float FiringF17c(uint64_t) override { return 0.0f; }
        float FiringTime(uint64_t) override { return float(o.f->now - o.firingEntered); }
    };

    // ---- HTM +0x688 / +0x690
    struct TransitionEnv final : st::WeaponTransitionEnv, st::StationaryRequestEnv {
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
        bool RequestAirFire() override { return false; }  // HeroStateAirFire is not hosted (webshooter.h)
        bool TmVf6a0() override { return false; }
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

    // STAND-IN (webshooter.h): HeroWeaponStateFiring's entry, its shot kFireFrames later.
    void startFiring() {
        firing = firingPending = true;
        firingEntered = f->now;
        fireIn = kFireFrames;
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

HostWebShooter::HostWebShooter(const wp::WebShooterConfig& config) : m_(std::make_unique<Impl>(config)) {}
HostWebShooter::~HostWebShooter() = default;

void HostWebShooter::reset() {
    Impl& m = *m_;
    m.mgr = {};
    m.tmWords = {};
    m.proc = {};
    m.local = {};
    m.active = m.requested = m.wasDown = m.firing = m.firingPending = false;
    m.fireIn = -1;
    m.ammo = m.cfg.maxAmmo;
    m.lastShot = -1e9;
    m.shots.clear();
    m.flying.clear();
}

void HostWebShooter::weapon(const WebShooterFrame& f) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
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
        } else {
            m.mgr.slot = 0;
            m.mgr.kind = 1;
            m.mgr.handle = kWeaponHandle;
            m.mgr.mode = 3;
        }
    } else if (!m.active) {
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
    m.fireIn = -1;
    m.mgr = {};
}

void HostWebShooter::shots(const WebShooterFrame& f) {
    Impl& m = *m_;
    const Impl::Use use(m, f);
    if (m.fireIn >= 0 && m.fireIn-- == 0) m.fire();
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
        if (struck) f.world->webPed(struck, s.status, normalized(v));
        if (done || s.travelled > c.range || s.m().flightTime > c.flightTime) {
            m.shots.erase(m.shots.begin() + long(i));
        } else {
            ++i;
        }
    }
}

bool HostWebShooter::active() const { return m_->active; }
const std::vector<WebShot>& HostWebShooter::flying() const { return m_->flying; }

}  // namespace msm2host
