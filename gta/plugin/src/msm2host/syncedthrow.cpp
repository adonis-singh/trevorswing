// HeroStateSyncedThrow on the host (syncedthrow.h).
#include "syncedthrow.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "coords.h"
#include "msm2/animgraph.h"
#include "msm2/state_direction.h"
#include "msm2/state_synced_throw.h"
#include "msm2/state_synced_throw_move.h"
#include "msm2/state_synced_throw_run.h"
#include "msm2/state_web_yank.h"
#include "ported.h"
#include "syncanim_host.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace st = msm2::state;

namespace {

constexpr uint32_t kHeroId = 1;  // the hero's entity id in the manager (a GTA ped's is its handle)
// STAND-IN (syncedthrow.h): the request's fields in dev/yank-1 (frame 5857) and dev/whip-1 (6634): the hero's class
// KickThrow, the yank kind, the three modes; the hunter's guest class React_KickThrow.
constexpr uint32_t kHeroClass = 0xe57b1f84, kGuestClass = 0xfbaf0e01, kYankKind = 0x26;
constexpr float kGuestCentre = 0.88f;  // a standing ped's bounds centre over its feet (HostWam's), where a line on the entity ends
constexpr uint32_t kMode = 1, kF44 = 2, kF48 = 1;
constexpr uint32_t kSyncedThrowTypeId = 0;  // the data's type id word (.data, set at startup): unread on the host
constexpr uint32_t kReleaseEvent = 0xf31c709e;  // SyncedAnimReleaseEvent
// .data / .rdata floats of the state (state_synced_throw_run.h).
constexpr st::StRunGlobals kGlobals{0.4f, 0.707f, 10.0f, 0.5f};

[[noreturn]] void unhosted(const char* what) {
    throw std::logic_error(std::string("HeroStateSyncedThrow: ") + what + " is not hosted");
}

// An actor record the request reads: +0 the object (its facing at +0x20, a scale at +0x78), +8 / +0xc the id's parts.
struct ActorView {
    alignas(8) uint8_t rec[0x90]{};
    alignas(8) uint8_t object[0x90]{};
    ActorView(uint32_t id, const Mat4& m) {
        std::memcpy(object, &m, sizeof m);
        const float one = 1.0f;
        std::memcpy(object + 0x70, &one, 4);
        std::memcpy(object + 0x74, &one, 4);
        std::memcpy(object + 0x78, &one, 4);
        const uint8_t* o = object;
        std::memcpy(rec, &o, 8);
        const uint16_t hi = uint16_t(id >> 20 & 0x7ff);
        const uint32_t lo = id & 0xfffff;
        std::memcpy(rec + 8, &hi, 2);
        std::memcpy(rec + 0xc, &lo, 4);
    }
};

using GuestProxy = ProxyActor;  // the bot's actor while it is the manager's, gone after its release (syncanim_host.h)

}  // namespace

struct HostSyncedThrow::Impl {
    st::SyncedThrowProc p{};
    st::SyncedThrowLocal l{};
    uint8_t data[0x50]{};
    const SyncedThrowFrame* f = nullptr;
    bool active = false, requested = false, managed = false, begun = false;
    bool left = false;  // the guest was the manager's and is GTA's again (thrown, or dead under the manager)
    int ped = 0;
    double entered = 0;
    HostSyncedAnim sync;
    std::unique_ptr<HeroActor> hero;
    GuestProxy guest;
    Vec3 guestPos{};  // the guest's position while it was the manager's
    // 0x119e950 on a world direction (12 bytes) in the actor's frame: the kDirection tag.
    uint32_t directionTag(const uint8_t* dir, float cosLimit) const {
        Vec3 d;
        std::memcpy(&d, dir, 12);
        const msm2::Mat3 rows{{row(f->hero, 0), row(f->hero, 1), row(f->hero, 2)}};
        return st::DirectionTag(st::DirectionLocal(d, rows), false, false, cosLimit);
    }
    alignas(8) uint8_t posted[0x200]{};

    ag::Graph& g() { return f->anim->heroGraph(); }
    st::TransitionWindow& window() { return *reinterpret_cast<st::TransitionWindow*>(l.b + st::kStlTransitions); }
    float eventTime(uint32_t type) {
        const ag::Instance* c = g().Current(0);
        if (!c) return -1.0f;
        const auto e = g().FirstEvent(*c, type);
        return e ? e->time : -1.0f;
    }
    void heroFrame() {
        hero->setActorMatrix(f->hero);
        hero->setObject(f->hero, {1.0f, 1.0f, 1.0f});
    }
    // The guest leaves the manager (thrown: at the hero clip's release).
    void letGo(bool thrown) {
        if (!managed) return;
        managed = false;
        left = true;
        guest.real = nullptr;
        f->guests->syncEnd(ped, thrown);
    }

    // ---- the processor's and the Local's own virtuals and engine calls
    struct Env final : st::SyncedThrowEnv {
        Impl& o;
        explicit Env(Impl& i) : o(i) {}
        void InitProcessorBase() override {}
        void EnterBase(const uint8_t*) override {
            o.p.b[0x25] = 1;
            o.entered = o.f->now;
        }
        uint32_t HandleId(const uint8_t* handle) override {
            uint32_t id;
            std::memcpy(&id, handle, 4);
            return id;
        }
        Vec3 ActorFacing() override { return row(o.f->hero, 2); }
        uint64_t Entity(uint32_t id) override { return id == uint32_t(o.ped) ? uint64_t(id) : 0; }
        void RegisterTarget(uint64_t) override {}   // 0x351f9a0: the actor's collision pair with the target
        uint32_t AddWebLineManager(uint32_t) override { return 0; }  // the state's manager: the owner runs it while webPoint answers (Ported::yankWebFrameStep)
        void TrackingSenseOn() override {}
        void SturdyOn() override {}
        void SetupManager() override {
            RunEnv run(o);
            st::StSetupManager(o.p, kGlobals, run);
        }
        bool Vf6() override { return false; }  // the combat camera's variant of the state
        void CombatCamera(bool) override {}
        void AbilityLock() override {}
        void SetAnim(uint32_t) override {}
        void ExitBase(uint64_t) override { o.p.b[0x25] = 0; }
        void UnregisterTarget(uint64_t) override {}
        bool HasWebLines() override { return false; }
        void WebLineEnd(uint32_t, uint32_t) override {}
        void ReleaseHandle(size_t) override {}
        bool HasMover() override { return true; }
        void MoverClearBits(uint32_t keep) override { o.f->hooks->moverAnd(keep); }
        bool HasPose() override { return false; }
        void PoseCall(uint32_t) override {}
        void SturdyOff() override {}
        void InitDriverBase() override {}
        bool Transitions() override { return o.f->hooks->groundWindow(o.window(), 0xffffffff); }
        void ExitLocalBase() override {}
        // The hero's ranged target processor, aim manager, target lock, ability lock, dodge manager, assault manager
        // and [cache+0x160]: the state's calls on them are not hosted.
        bool Has(uint32_t) override { return false; }
        void CacheCall(uint32_t) override {}
        void CacheCall0(uint32_t) override {}
        void CacheVf58() override {}
        void CacheClearBit() override {}
        void CacheClearByte() override {}
    };

    struct MoveEnv final : st::SyncedThrowMoveEnv {
        Impl& o;
        explicit MoveEnv(Impl& i) : o(i) {}
        void EnterDriverBase(const uint8_t*) override { o.l.b[0x25] = 1; }
        uint32_t HandleId(const uint8_t* handle) override {
            uint32_t id;
            std::memcpy(&id, handle, 4);
            return id;
        }
        Vec3 ActorFacing() override { return row(o.f->hero, 2); }
        uint64_t Entity(uint32_t id) override { return id == uint32_t(o.ped) ? uint64_t(id) : 0; }
        Vec3 ActorPosition() override { return row(o.f->hero, 3); }
        Vec3 EntityPosition(uint64_t) override { return o.guestPos; }
        bool CameraBusy() override { return true; }  // the throw's camera request is not hosted
        void CameraThrow(const Vec3&, uint32_t, uint32_t) override {}
        void Call104a980() override {}
        void LockEntity(uint64_t) override {}
        void CacheSetBit() override {}
        void CacheSetByte() override {}
        void RegisterHandler(uint32_t, uint64_t) override {}  // the dodge / camera messages have no sender here
        void DodgeStart() override {}
        void DodgeContinue() override {}
        void CacheVf50() override {}
        void CacheVf58() override {}
    };

    struct RunEnv final : st::SyncedThrowRunEnv {
        Impl& o;
        uint32_t anim = 0;
        explicit RunEnv(Impl& i) : o(i) {}
        float TimeInPhase() override { return float(o.f->now - o.entered); }
        const uint8_t* Entity(uint32_t id) override { return o.begun ? o.sync.Entity(&id) : nullptr; }
        uint32_t HeroId() override { return kHeroId; }
        // 0xbe0df0: the yank's hit on the target (the bot's reaction request): the ped is the manager's guest already.
        void AddHit(uint32_t, uint32_t, uint32_t) override {}
        void Call145a610(const uint8_t*) override {}
        uint8_t* PostMessage(uint32_t, uint32_t) override {
            std::memset(o.posted, 0, sizeof o.posted);
            return o.posted;
        }
        bool Vf6() override { return false; }
        uint64_t CombatComp() override { return 0; }
        void Call995b20(uint64_t, uint32_t) override {}
        Vec3 ActorPosition() override { return row(o.f->hero, 3); }
        Vec3 PlatformDir(const Vec3&, const Vec3& dir) override { return dir; }  // no moving platform under the hero
        // STAND-IN (syncedthrow.h): the anchor modifiers are not hosted (HostSyncedAnim has no modifier components).
        uint64_t Modifier() override { return 0; }
        bool ModifierIsA(uint64_t, uint32_t) override { return false; }
        void SetTravelDir(uint64_t, const Vec3&) override {}
        void SetAlignPos(uint64_t, const Vec3&) override {}
        uint32_t CreateModifier(uint32_t, const uint8_t*, uint32_t) override { return 0; }
        // 0x119eb30 / 0x119ed90(self, .., 0, 0, 0.707, null): the hero graph's kDirection tag from a world direction in the actor's frame (msm2/state_direction.h).
        // The KickThrow class's clip group is keyed by it (North: aggro_dodge_flipover_kickthrow_bk, 2.0 s; South: .._fwd, 1.8 s; East / West: 2.0 s); the takes'
        // seven requests have the throw direction on the hero's forward: North. The throw's target entity (+0x110) comes by a message the host does not send.
        void FaceEntity(const uint8_t*, float) override {}
        void FaceDir(const uint8_t* dir, float cosLimit) override { o.g().SetTag(st::kDirection, o.directionTag(dir, cosLimit)); }
        uint64_t Manager() override { return o.begun ? 1 : 0; }
        void FaceManager(uint64_t) override {}
        void ManagerOr2(uint64_t) override { reinterpret_cast<uint8_t*>(&o.sync.manager())[0xc8c] |= 2; }
        float TimeInState() override { return float(o.f->now - o.entered); }
        void Blend(float) override {}
        // 0x14563e0(actor, window, 0): the window from layer 0's clip events (ground.cpp fillWindow).
        void Call14563e0() override {
            const ag::Instance* c = o.g().Current(0);
            if (!c) {
                st::TransitionWindowFill(o.window(), nullptr, false);
                return;
            }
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
            st::TransitionWindowFill(o.window(), &clip, false);
        }
        float EventTime(uint32_t hash) override { return o.eventTime(hash); }
        void Call10def50() override {}
        const uint8_t* TargetOf() override { return nullptr; }  // the ranged target's entity: not hosted
        Vec3 TargetDir() override { return row(o.f->hero, 2); }
        Vec3 EntityPosition(const uint8_t*) override { return o.guestPos; }
        Vec3 ActorFacing() override { return row(o.f->hero, 2); }
        st::SyncedThrowProc* ThrowState() override { return &o.p; }
        uint64_t Sam() override { return o.begun ? 1 : 0; }
        bool WindowOpen(uint64_t, uint32_t hero) override { return o.sync.windowOpen(hero); }
        void Call10478d0() override {}
        float GraphTime() override { return o.g().LayerTime(0); }
        float ClipLength() override { return o.g().LayerDuration(0); }
        void MoverOr(uint32_t bits) override { o.f->hooks->moverOr(bits); }
        void MoverAnd(uint32_t keep) override { o.f->hooks->moverAnd(keep); }
        void PoseAttach() override {}
        void PoseRelease() override {}
        bool IsPlaying(uint64_t, uint32_t id) override { return o.sync.isPlaying(id); }
        void SamClearBa8(uint64_t) override { std::memset(reinterpret_cast<uint8_t*>(&o.sync.manager()) + 0xba8, 0, 4); }
        void Motion(uint64_t, uint32_t id, Vec3* disp, Vec3* heading) override { o.sync.motion(id, disp, heading, nullptr); }
        void Call0f0cb50(const Vec3&) override {}  // the DropoffHunter's direction request
        bool Check1458ce0() override { return false; }
        void MoverMove(const Vec3& disp, const Vec3& heading) override { o.f->hooks->move(disp, heading); }
        // ---- the manager setup 0x1276ab0
        void Call29ba570(uint64_t) override {}
        // STAND-IN (syncedthrow.h): the SyncedAnimManagerGame component's creation from the Prius descriptor; the
        // participants are set here and the manager starts in StartManager, after the hero's clip request.
        uint64_t CreateManager(uint32_t heroAnim, uint32_t, uint32_t, uint32_t target, uint32_t* handle) override {
            if (target != uint32_t(o.ped)) unhosted("a synced throw of another target");
            anim = heroAnim;
            o.hero = std::make_unique<HeroActor>(
                kHeroId, *o.f->anim,
                [a = o.f->anim](const ag::Instance& in, float t0, float t1) { return a->rootBlock(in, t0, t1); });
            o.heroFrame();
            o.guest.pedId = uint32_t(o.ped);
            // The guest's class is requested here, a few calls before 0x1276f10 tags the hero's graph: the same tag from the same vector (+0x114, set by OnEnter).
            o.guest.real = o.f->guests->syncBegin(o.ped, kGuestClass, o.directionTag(o.p.b + st::kStThrowDir, kGlobals.faceBlend));
            o.guestPos = row(o.guest.actorMatrix(), 3);
            o.managed = true;
            *handle = 1;
            return 1;
        }
        void DestroyDescriptor() override {}
        uint64_t AnimController() override { return 1; }
        void GraphRequest(uint64_t, uint32_t a) override { o.g().Request(a, -1.0f); }
        void StartManager(uint64_t, uint32_t) override {
            const HostSyncedAnim::Member members[2] = {{o.hero.get(), anim}, {&o.guest, kGuestClass}};
            // The manager's settings in dev/yank-3's kick throws (frames 5335, 10103; +0xbb4 / +0xbb8 / +0xbbc / +0xc48 /
            // +0xc4c): anchor kind 1 (the state's mode), mode 2, 2, the guest as the anchor's participant, tag 1.
            SyncedSetup setup;
            setup.anchorKind = 1, setup.anchorMode = 2, setup.project = 2, setup.hostIndex = 1, setup.queryTag = 1;
            o.sync.begin(members, {}, setup);
            o.begun = true;
        }
        uint64_t OwnerRecord(uint64_t) override { return 1; }
        void ConfigBegin(uint64_t) override {}
        float ConfigFloat(uint32_t hash) override { return o.eventTime(hash); }
        float ClipLengthOf(uint64_t) override { return o.g().LayerDuration(0); }
    };
};

HostSyncedThrow::HostSyncedThrow() : m_(std::make_unique<Impl>()) {}
HostSyncedThrow::~HostSyncedThrow() = default;

void HostSyncedThrow::reset() {
    Impl& m = *m_;
    m.active = m.requested = m.managed = m.begun = m.left = false;
    m.ped = 0;
    m.guest.real = nullptr;
    m.hero.reset();
}

bool HostSyncedThrow::webPoint(Vec3* at, World& world) const {
    const Impl& m = *m_;
    if (!m.active || !(m.managed || m.left)) return false;
    // A thrown guest is GTA's ragdoll: the lines' far end stays on it, as on MSM2's enemy (the actor outlives its reaction).
    const Vec3 p = m.managed ? m.guestPos : row(world.pedMatrix(m.ped), 3);
    *at = {p.x, p.y + kGuestCentre, p.z};
    return true;
}

bool HostSyncedThrow::request(const SyncedThrowFrame& f, int ped, const Mat4& pedWorld) {
    Impl& m = *m_;
    m.f = &f;
    if (m.active || !f.guests || ped == int(kHeroId)) return false;
    // STAND-IN (syncedthrow.h): HTM +0x480's request with the take's fields in place of HTM +0x268's.
    struct Req final : st::SyncedThrowTmEnv {
        Impl& o;
        explicit Req(Impl& i) : o(i) {}
        uint64_t HandleOfId(uint32_t id) override { return id; }
        bool Request(uint32_t, const uint8_t* data) override {
            std::memcpy(o.data, data, sizeof o.data);
            return true;
        }
    } req(m);
    const ActorView target(uint32_t(ped), pedWorld);
    if (!st::TransitionSyncedThrow(target.rec, target.object, kSyncedThrowTypeId, req)) return false;
    // HTM +0x268 writes TM +0x784 as the throw direction: within a degree of the hero's forward in the takes' seven requests (dev/whip-3, dev/yank-3: the direction in
    // his frame (0.00, 0, 1.00)); +0x480's own is the target's forward.
    const Vec3 forward = row(f.hero, 2);
    std::memcpy(m.data + st::kStdDir, &forward, 12);
    std::memcpy(m.data + st::kStdAnim, &kHeroClass, 4);
    std::memcpy(m.data + st::kStdKind, &kYankKind, 4);
    std::memcpy(m.data + st::kStdMode, &kMode, 4);
    std::memcpy(m.data + st::kStdF44, &kF44, 4);
    std::memcpy(m.data + st::kStdF48, &kF48, 4);
    m.ped = ped;
    m.left = false;
    m.requested = true;
    return true;
}

void HostSyncedThrow::enter(const SyncedThrowFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    if (!m.requested) throw std::logic_error("synced throw: entered without its request");
    m.requested = false;
    m.active = true;
    m.begun = false;
    m.p = {};
    m.l = {};
    Impl::Env env(m);
    Impl::MoveEnv move(m);
    st::StInit(m.p, env);
    st::StOnEnter(m.p, m.data, env);
    st::StlInit(m.l, env);
    st::StlOnEnter(m.l, m.data, st::StlHandlerKeys{}, move);
}

bool HostSyncedThrow::check(const SyncedThrowFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    Impl::Env env(m);
    return st::StlCheckTransitions(m.l, env);
}

void HostSyncedThrow::step(const SyncedThrowFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    if (m.managed && !f.guests->syncActive(m.ped)) {
        // the ped died or left under the manager: its actor is gone
        m.managed = false;
        m.left = true;
        m.guest.real = nullptr;
    }
    if (m.begun) {
        m.heroFrame();
        m.sync.update(f.dt);
        if (m.managed) {
            const Mat4 placed = m.sync.xformCopyOf(uint32_t(m.ped));
            f.guests->syncPlace(m.ped, placed);
            m.guestPos = row(placed, 3);
            // The guest's release (the hero clip's SyncedAnimReleaseEvent): from here the ped is thrown.
            const float release = m.eventTime(kReleaseEvent);
            if (release >= 0.0f && m.g().LayerTime(0) >= release) m.letGo(true);
        }
    }
    Impl::RunEnv run(m);
    st::SyncedThrowProc* procs[1] = {&m.p};
    st::SyncedThrowLocal* locals[1] = {&m.l};
    st::StBatchA(procs, 1, kGlobals, run);
    st::StBatchB(procs, 1, kGlobals, run);
    st::StlBatch(locals, 1, f.dt, kGlobals, run);
}

void HostSyncedThrow::exit(const SyncedThrowFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    Impl::Env env(m);
    st::StlOnExit(m.l, env);
    st::StOnExit(m.p, 0, env);
    m.letGo(false);
    m.active = m.begun = false;
    m.hero.reset();
}

void HostSyncedThrow::drop(const SyncedThrowFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    m.letGo(false);
    m.active = m.requested = m.begun = false;
    m.hero.reset();
}

bool HostSyncedThrow::active() const { return m_->active; }

}  // namespace msm2host
