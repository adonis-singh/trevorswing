// MSM2's HeroStateMeleeSynced on the host (melee.h).
#include "melee.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include "graph_facing.h"
#include "msm2/anim_rate_window.h"
#include "msm2/anim_facing.h"
#include "msm2/ground_motion.h"
#include "msm2/landing_predictor.h"
#include "msm2/melee_manager.h"
#include "msm2/state.h"
#include "msm2/state_rate_scale.h"
#include "msm2/wam_user.h"
#include "msm2/wallrun.h"
#include "ported.h"
#include "melee_manager.h"

namespace msm2host {

namespace st = msm2::state;
namespace wu = msm2::wamuser;
using msm2::Mat3;
using msm2::Quat;

namespace {

[[noreturn]] void unhosted(const std::string& what) {
    throw std::logic_error("HostMeleeSynced: " + what + " is not hosted");
}
template <class T> T get(const void* p, size_t off) {
    T v;
    std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v);
    return v;
}
template <class T> void put(void* p, size_t off, const T& v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v); }
Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

// .data words vf22 and the base OnEnter read: Mover_SetF5c8's degrees 0x99e8000 / 0x99e8004 / 0x99e8008 (the swing
// kick's EnterGlobals) and the identity local frame 0xa019980.
const st::MeleeSyncedGlobals kGlobals{{-10.0f, -10.0f, 720.0f},
                                      {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}};
// The melee driver's globals (kickcheck.cpp's): .data 0x99c181c and the landings' / outro's type ids.
constexpr st::MeleeCheckGlobals kCheckGlobals{0.04f, 0xce4e34fc, 0xa0a6ac58, 0xfc3aa5a3};
constexpr uint32_t kCombatLocation = 0x3b8958d4;
constexpr uint32_t kManagerHandle = 0x5a11;  // the manager component's handle on the state (any nonzero while it lives)
constexpr uint32_t kModifierHandle = 0x5a12;  // the anchor modifier component's handle on the state
// HeroDisableGravityEvent's AllowSteppingOffLedges (+0x138, crc32_name).
constexpr uint32_t kAllowSteppingOffLedges = 0x37f6fbb5;
constexpr uint32_t kReleaseEvent = 0xf31c709e;  // SyncedAnimReleaseEvent
static_assert(sizeof(msm2::predict::TrajectoryResult) == 0x430 - 0x188);

}  // namespace

struct HostMeleeSynced::Impl final : st::MeleeSyncedEngine {
    // The processor's image: HeroStateMeleeSynced's 0x470 bytes, or HeroStateMeleeIntoCollision's 0x4f8 (`into`: the same base, its own words from
    // +0x458, which `s` then names wrongly and nothing reads through it).
    struct Image {
        st::MeleeSynced s{};
        uint8_t rest[st::kMeleeIntoCollisionSize - sizeof(st::MeleeSynced)] = {};
    };
    alignas(32) Image image;
    st::MeleeSynced& s = image.s;
    bool into = false;
    struct Into;
    std::unique_ptr<Into> ic;
    st::MeleeDriver d{};
    bool live = false;
    bool struck = false;  // the move's clip passed its impact (HostMeleeSynced::struck)
    const MeleeFrame* f = nullptr;
    const st::MeleeData* data = nullptr;
    // The real SyncedAnimManagerGame (melee_manager.h) and its component handle on the state (any nonzero while it lives).
    uint32_t manager = 0;
    MeleeManager mgr;
    uint32_t modifierType = 0;  // the anchor modifier type the move's HeroStateType names (anchorNote)
    // The start packets' hits, held for the impact (the host's damage of a start packet).
    std::vector<WamHit> pending;
    float hitTime = 0.0f;
    float joinTime = 0.0f;  // the move's first hit: the guest joins then (begin)
    // The guests the move started with (the peds of its start packets) and the move's guest class (anim +0x24).
    std::vector<int> guestPeds;
    uint32_t guestClass = 0;
    st::MeleeMoveAnim anim{};
    st::MeleeMoveAction action{};
    st::MeleeStateTypeBase typeBase{};
    st::MeleeStateTypeSynced typeSynced{};

    // The hero's AnimRateWindowController (msm2/anim_rate_window.h): the timed sections of the move's clip, from the WAM's request at the move's start. It sets
    // the clip's rate every frame before the advance (system 0x3b6d10). rateOn: the actor has the component. A request makes it (0x3b5da0: 0x28a42c0 when
    // Actor_FindComponent 0x29bd860 finds none); an update that finds no section or another class playing removes it from the actor and frees it (0x29ba570:
    // vf8, 0x28a5bb0(actor, component), the handle 0x2ce80c0), so the melee state's lookups then find none: a move without sections (KnockUp_Attack) gets
    // the rate 1 at its hold, not an earlier move's stored rate (dev/jumptoair-1 5847 .. 5900: the launcher's clip steps 0.0167 s a frame on both sides of its
    // impact, straight after a Combo_Ground_1 with sections).
    msm2::anim::RateWindows rateWin{};
    bool rateOn = false;
    HostWam* rateWam = nullptr;
    SwingAnim* rateAnim = nullptr;
    void rateWindowStep(float dt);

    msm2::animgraph::Graph& g() { return f->anim->heroGraph(); }
    msm2::mover::MoverStandard& mv() { return *reinterpret_cast<msm2::mover::MoverStandard*>(f->mover); }
    const msm2::wam::WamMove& wamMove() {
        const msm2::wam::WamMove* m = f->wam->move(data ? data->move : s.move);
        if (!m) throw std::logic_error("HostMeleeSynced: the move does not resolve");
        return *m;
    }
    const void* heroStateType() { return get<const void*>(wamMove().def, 0x258); }
    const msm2::animgraph::Instance& clip() {
        const msm2::animgraph::Instance* c = g().Current(0);
        if (!c) throw std::logic_error("HostMeleeSynced: no clip on layer 0");
        return *c;
    }
    float clipRange(uint32_t key) {
        const auto e = g().FirstEvent(clip(), key);
        return e ? e->time : -1.0f;
    }
    Vec3 targetPos() {
        const uint64_t a = f->wam->actorOf(s.object);
        if (!a) throw std::logic_error("HostMeleeSynced: the target does not resolve");
        const msm2::Vec4& p = f->wam->transformOf(a)->m.r[3];
        return {p.x, p.y, p.z};
    }

    // ---- vf10 / vf11
    void InitProcessor() override {}  // HeroState_InitProcessor: no separate processor object on the host
    void StateOnEnter() override { s.stateFlags |= 4; }  // State_OnEnter 0x3673ab0's +0xe8 bit 2 (its clock is the graph's)
    bool Entity(Mat4* m, Vec3* scale) override {
        *m = f->hero;
        *scale = {1.0f, 1.0f, 1.0f};
        return true;
    }
    uint32_t ClockId() override { return f->wam->heroHandle(); }
    // 0x29b9ef0: the state's event handlers. The host delivers the graph's gravity events itself (Ported::deliverEvents
    // -> gravityEvent); the others (0xc26b838 the target's hit landed, 0xba86f28, the WebFX event 0xba79ee8, the
    // finisher event 0xba4d980) come from MSM2 systems the host does not run.
    void AddEventHandler(uint32_t, uint32_t, uint32_t) override {}
    const st::WamMove& Move() override { return reinterpret_cast<const st::WamMove&>(wamMove()); }
    const st::MeleeMoveAnim& Anim() override {
        anim = {get<uint32_t>(wamMove().variety, 0x14), get<uint32_t>(wamMove().variety, 0x24)};
        return anim;
    }
    const st::MeleeMoveAction& Action() override {
        const msm2::wam::WamMove& m = wamMove();
        const uint8_t* mb = reinterpret_cast<const uint8_t*>(&m);
        action = {get<uint32_t>(m.def, 0x34), m.def[0x1f2], (mb[0x1b8] & 4) ? mb[0x195] : m.def[0x2c5]};
        return action;
    }
    uint8_t MoveF1b8() override { return reinterpret_cast<const uint8_t*>(&wamMove())[0x1b8]; }
    const st::MeleeStateTypeBase* StateTypeBase() override {
        const void* o = heroStateType();
        if (!f->wam->isA(o, 0x86a46881)) return nullptr;
        const uint8_t* b = static_cast<const uint8_t*>(o);
        typeBase = {b[0x28], b[0x29], b[0x2a], b[0x2d], b[0x2e], get<float>(b, 0x30), get<int32_t>(b, 0x34)};
        return &typeBase;
    }
    const st::MeleeStateTypeSynced* StateTypeSynced() override {
        const void* o = heroStateType();
        if (!f->wam->isA(o, st::kWamStateSynced)) return nullptr;
        const uint8_t* b = static_cast<const uint8_t*>(o);
        typeSynced = {b[0x28], get<uint32_t>(b, 0xa0), get<uint32_t>(b, 0xa4), get<uint32_t>(b, 0xa8), b[0xac], b[0xad],
                      b[0xae]};
        return &typeSynced;
    }
    bool TargetEntity(uint32_t* id) override {
        if (!f->wam->actorOf(s.object)) return false;
        *id = s.object;
        return true;
    }
    bool HasTargetObject() override { return f->wam->actorOf(s.object) != 0; }
    // A ped has no sub-locations (TM +0x168's 0xfddcd0 answers none, so MeleeData +0x37 is 0).
    void LocationJoint(st::MeleeTargetLocation&, uint32_t) override { unhosted("a target sub-location"); }
    bool PrevStateIs() override { return false; }  // the host has no HeroStateWebRushToMelee
    float MoverF6e0() override { return mv().heightAbove; }
    // ---- vf22
    void MoverSetF5c8(float a, float b, float c) override {  // Mover_SetF5c8 0x3514e50: radians
        constexpr float kDegToRad = 0.017453292f;
        const float r[3] = {a * kDegToRad, b * kDegToRad, c * kDegToRad};
        std::memcpy(f->mover + 0x5c8, r, sizeof r);
    }
    Vec3 MoverVelocity() override { return st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(f->mover), true); }
    void SetMoverFlags(uint32_t bits) override { put<uint32_t>(f->mover, 0x77c, MoverFlags() | bits); }
    void ClearMoverFlags(uint32_t keep) override { put<uint32_t>(f->mover, 0x77c, MoverFlags() & keep); }
    uint32_t MoverFlags() override { return get<uint32_t>(f->mover, 0x77c); }
    void SetMoverVyLimit(float vy) override { put<float>(f->mover, 0x718, vy); }
    float MoverVyLimit() override { return get<float>(f->mover, 0x718); }
    // ---- vf23: the character controller's locks (CVCMoveData / CVCCollData): the host has no character collision.
    void TargetLock(uint32_t, bool) override {}
    void ActorFlags(uint32_t) override {}
    void ActorRange(float) override {}
    // ---- vf24
    void AnimEnter() override { g().Restart(0); }  // anim +0x74 bits (no word on the host graph), 0x28cb150
    void UserRequest(uint32_t hash) override {     // 0xfbb0a0: kCombatLocation and user +0x124
        g().SetTag(kCombatLocation, hash);
        put<uint32_t>(&f->wam->user(), 0x124, hash);
    }
    void UserTarget(uint32_t target, const Vec3& heading, uint32_t move, bool noStance) override {
        f->wam->userAttack(g(), f->wam->actorOf(target), reinterpret_cast<const uint8_t*>(&heading), move, noStance);
    }
    // ---- vf25
    void SetAnimRate(float rate) override { g().SetRate(rate, 0); }
    int32_t AnimRequest(uint32_t cls, float blend) override { return int32_t(g().Request(cls, blend)); }
    void AnimRequestFailed(int32_t res) override {
        throw std::runtime_error("HostMeleeSynced: the hero graph refused class " + std::to_string(s.animClass) + " (" +
                                 std::to_string(res) + ")");
    }
    void AnimStartTime(float v) override { g().SetLayerTime(0, v); }  // 0x28ce660(graph, v, 0): the clip starts at v
    bool DamageSynced() override {
        const uint8_t* damage = msm2::melee::Move{reinterpret_cast<const uint8_t*>(&wamMove())}.damage();
        return f->wam->isA(get<const void*>(damage, msm2::melee::kDpApplication), 0x65f62a4b);
    }
    double TargetF140(uint32_t target) override {
        const uint8_t* wt = f->wam->wamTargetOf(f->wam->actorOf(target));
        return wt ? get<double>(wt, 0x140) : 0.0;
    }
    void RemoveManager() override {
        const MeleeManager::Frame mf = mframe();
        mgr.end(f ? &mf : nullptr);
        manager = 0;
    }
    MeleeManager::Frame mframe() const { return {f->hero, f->dt, f->anim, f->guests}; }
    uint32_t pedOfHandle(uint32_t target) { return uint32_t(f->wam->pedOf(target)); }
    uint32_t AddManager(const ManagerDesc& d) override {
        const void* hst = heroStateType();
        // HeroStateType +0xc8 / +0xd0: the tags 0xfb9900 leaves out (count; the takes' types leave none out).
        const uint32_t skipped = f->wam->isA(hst, st::kWamStateSynced) ? get<uint32_t>(hst, 0xd0) : 0;
        mgr.create(mframe(), d, [this](uint32_t t) { return pedOfHandle(t); }, skipped);
        guestClass = d.guestAnim;
        manager = kManagerHandle;
        return manager;
    }
    uint32_t AnchorModifierType() override {
        const uint8_t* b = static_cast<const uint8_t*>(heroStateType());
        modifierType = 0;
        if (!b[0xaf]) return 0;
        const uint8_t* mod = get<const uint8_t*>(b, 0xb8);
        return modifierType = mod ? get<uint32_t>(mod, 8) : 0;
    }
    // vf25 0x1252e30 after AddManager: SAAMFixedDistance (the two CarryUp actions, the only moves of the install that name a modifier: syncanim_modifier_survey)
    // through the factory 0x28a42c0(owner entity, 0x14b87de70, prius), the prius {the hero participant's window times [1] and [2] (0x369f160's record),
    // the HeroStateType's modifier config +0x28 / +0x2c}. SAAMAlignToTargetLocation (the same call's other branches) is not hosted: no move of the install
    // reaches it (the type 0x7c955b43 is named by none, and the participant lookup that decides the fallback finds the hero).
    uint32_t AddAnchorModifier(uint32_t type) override {
        if (type != msm2::syncanim::kFixedDistanceType) unhosted("an anchor modifier of type " + std::to_string(type) + " (SAAMAlignToTargetLocation)");
        HostSyncedAnim& sy = mgr.sync();
        const msm2::syncanim::Participant* hero = msm2::syncanim::FindParticipant(sy.manager(), int(sy.manager().part[0].id));
        if (hero == nullptr) unhosted("an anchor modifier whose owner is no participant (the exe falls back to SAAMAlignToTargetLocation)");
        const uint8_t* cfg = get<const uint8_t*>(heroStateType(), 0xb0);
        const float prius[4] = {hero->times[1], hero->times[2], get<float>(cfg, 0x28), get<float>(cfg, 0x2c)};
        sy.addFixedDistance(prius);
        return kModifierHandle;
    }
    bool CharacterKind4() override { return false; }  // 0x1069280([cache+0x78]): Peter's kind 0
    void Kind4Tag() override { unhosted("0x28daca0 (character kind 4)"); }
    // ---- vf26 / vf29
    void ConfigBegin() override {}
    void FillWindow(st::TransitionWindow& w) override {
        const msm2::animgraph::Instance& c = clip();
        if (c.cls->hash() != s.animClass) throw std::logic_error("HostMeleeSynced: the attack class is not playing");
        st::TransitionWindowClip wc{clipRange(0x3bff28c9), clipRange(0x74afcc3f), clipRange(0xcfa2c928),
                                    clipRange(0x07eff416), c.duration, {}};
        for (const auto& e : g().EventsOf(c, 0xad5d536a)) {  // AllowHeroTransitionEvent
            const auto* mask = e.ev->Field(0x6b90827d);
            if (!mask) throw std::logic_error("HostMeleeSynced: AllowHeroTransitionEvent without AllowedTransitions");
            wc.events.push_back({*mask, e.time});
        }
        st::TransitionWindowFill(w, &wc, false);
    }
    float ConfigFloat(uint32_t key) override { return clipRange(key); }
    // ---- vf27
    bool MeleeStart(uint32_t move, uint32_t flags) override {
        const bool r = f->wam->start(move, flags);
        pending = f->wam->takeStartHits();
        guestPeds.clear();
        for (const WamHit& h : pending) {
            uint32_t mh = 0;
            if (!h.packet.ReadCustom(msm2::melee::kCdMove, &mh, 4)) throw std::logic_error("HostMeleeSynced: a start packet without its move");
            f->guests->moveStart(h.ped, h.packet, reinterpret_cast<const uint8_t*>(f->wam->move(mh)));
            guestPeds.push_back(h.ped);
        }
        return r;
    }
    void DodgeStart(uint32_t, const Vec3&) override { unhosted("HeroDodgeManager_Start 0xd (a kind 5 move)"); }
    Vec3 LocationPos(const st::MeleeTargetLocation& l) override {  // 0x2afa310
        const uint64_t a = f->wam->actorOf(l.handle);
        if (!a || !(l.flags & 1)) throw std::logic_error("HostMeleeSynced: a target location without its entity");
        const Mat4& m = f->wam->transformOf(a)->m;
        const Vec3 p = l.pos;
        return {m.r[3].x + m.r[0].x * p.x + m.r[1].x * p.y + m.r[2].x * p.z,
                m.r[3].y + m.r[0].y * p.x + m.r[1].y * p.y + m.r[2].y * p.z,
                m.r[3].z + m.r[0].z * p.x + m.r[1].z * p.y + m.r[2].z * p.z};
    }
    Vec3 ActorPosition() override { return row(f->hero, 3); }
    void SetTargetDistance(float dist) override { f->wam->user().targetDistance = dist; }
    void CombatTarget() override {}  // HeroSuggestedCombatTarget 0xf272a0: its suggestions only
    // ---- vf28
    // 0x1248fc0(actor, target actor, t, &+0x160): RateScaleToMatchIncomingSpeed (msm2/state_rate_scale.h): it takes the rate from the hero's
    // AnimRateWindowController (hold 0). The SyncedAnimManager is the real one (+0xbb4 its anchor kind).
    void TargetHold(float t) override {
        struct Env final : st::RateScaleEnv {
            Impl& m;
            explicit Env(Impl& i) : m(i) {}
            bool RateWindow() override {
                if (m.rateOn) m.rateWin.hold = 0;
                return m.rateOn;
            }
            Vec3 MoverVelocity() override { return m.MoverVelocity(); }
            Vec3 TargetPosition() override { return m.targetPos(); }
            Vec3 LocationPos() override { return m.LocationPos(m.s.location); }
            Vec3 HeroPosition() override { return row(m.f->hero, 3); }
            bool Manager(uint32_t* fbb4) override {
                if (!m.mgr.live()) return false;
                *fbb4 = uint32_t(m.mgr.sync().manager().kind);  // +0xbb4
                return true;
            }
            float AnimTime() override { return m.g().LayerTime(0); }
            Vec3 AnimRootDelta(float t0, float t1) override { return m.AnimRootDelta(t0, t1); }
            Mat4 HeroMatrix() override { return m.f->hero; }
        } env(*this);
        float rate;
        if (st::RateScaleToMatchIncomingSpeed(HasTargetObject(), t, true, &rate, env)) g().SetRate(rate, 0);
    }
    // ---- batch A
    Quat MoverRotation() override { return msm2::mover::RiderRotation(mv(), *f->moverWorld); }
    void MacroSet(uint32_t) override {}  // Ported::macro answers HeroStateMeleeSynced's 0x4000000
    bool TargetInterest(uint32_t) override { return false; }  // a ped has no HeroInterestData
    float TimeInPhase() override { return g().LayerTime(0); }
    bool Manager() override { return mgr.live(); }
    void ManagerMotion(Vec3* disp, Vec3* face) override { mgr.motion(mframe(), disp, face); }
    bool ManagerAligned() override { return mgr.aligned(); }
    bool ManagerGuest4(uint32_t target) override { return mgr.guest4(pedOfHandle(target)); }
    void ManagerRelease(uint32_t target) override {
        if (mgr.live()) mgr.release(pedOfHandle(target));
    }
    void ManagerGuestFlags(bool b0, bool b1, bool b2) override { mgr.guestFlags(b0, b1, b2); }
    void ManagerDetach() override { mgr.detach(); }
    // [cache+0x228] the vertical offset component: answers 0 (as the swing kick's).
    bool VerticalOffset(float* dy) override {
        *dy = 0.0f;
        return true;
    }
    void VerticalAcquire(uint32_t, uint32_t, uint32_t) override {}
    void VerticalReset() override {}
    bool UserState(uint32_t bits) override { return wu::HasFlags(f->wam->user(), bits); }
    float MoverF6dc() override { return mv().contactTime; }
    Vec3 TargetPos() override { return targetPos(); }
    void GraphRoot(Quat* rot, Vec3* move) override {
        const auto r = Layer0FrameRoot(*f->anim, g());
        *rot = r.q;
        *move = r.t;
    }
    void AnimTurn(const Vec3& dir, bool ahead, Vec3* face) override {
        GraphFacing w{*f->anim, g(), f->hero, f->dt};
        msm2::anim::RequestFacing(msm2::wallrun::FacingRequest{dir, 100000.0f, 0.0f, 1e30f, uint8_t(ahead), 1, 1}, face, w);
    }
    Vec3 GravityMove(const Vec3& disp) override {  // 0x145a970(&out, actor, disp, 1)
        return msm2::mover::FloorClamp(mv(), f->hero.r[3].y, disp, true, f->ceilMargin);
    }
    float AnimTime() override { return g().LayerTime(0); }
    Vec3 AnimRootDelta(float t0, float t1) override { return f->anim->rootMotion(clip(), t0, t1).t; }
    // 0xf31e30: false in free roam (run.cpp's), the vectors unchanged; then 0xf0cb50.
    void TraversalAdjust(Vec3* disp, Vec3*) override { f->hooks->dropoffDirection(*disp); }
    bool FaceTarget(const Vec3* loc, Vec3* disp) override {
        struct Env final : st::GroundMotionTowardEnv {
            Impl& m;
            explicit Env(Impl& i) : m(i) {}
            // STAND-IN: the manager's height query (0x369ffe0, the guests' ground height) is not ported: no synced anim here, so the edge guard
            // takes the mover's own limit.
            uint64_t SyncedAnim() override { return 0; }
            const msm2::mover::MoverStandard* Mover() override { return &m.mv(); }
            const msm2::dropoff::DropoffHunter* Hunter() override { return m.f->dropoff; }
            bool OwnsHeight(uint64_t) override { unhosted("a synced anim's height"); }
            uint32_t HeightQuery(uint64_t, float) override { unhosted("a synced anim's height"); }
            float HeightResult(uint64_t, uint32_t) override { unhosted("a synced anim's height"); }
            bool DropEdge(float distance, float height) override {
                float dd, hh;
                return msm2::dropoff::drop_edge(*m.f->dropoff, row(m.f->hero, 3), distance, height, &dd, &hh);
            }
            Vec3 ActorPosition() override { return row(m.f->hero, 3); }
            bool DropAhead(float maxDist, float minHeight, float* dist, float* height) override {
                return msm2::dropoff::drop_edge(*m.f->dropoff, row(m.f->hero, 3), maxDist, minHeight, dist, height);
            }
        } env(*this);
        return loc ? st::GroundMotionBlockedToward(true, *loc, *disp, -1.0f, -1.0f, env)
                   : st::GroundMotionBlocked(true, -1.0f, -1.0f, env);
    }
    bool Paused() override { return f->wam->heroHitPaused(); }  // 0x342a180: the hero's HitPause component (0xc219b00) has time left
    void HeroMove(const Vec3& disp, const Vec3& face, bool flag) override { f->hooks->move(disp, face, flag); }
    void TraversalPost(Vec3* disp) override { f->hooks->dropoffDirection(*disp); }
    void BaseVf42() override { s.f455 |= 0x80; }
    bool HasCharacter() override { return true; }  // [cache+0x78]: Peter's character component
    void MoverF6f4Zero() override { unhosted("mover +0x6f4 (character kind 4)"); }
    void ManagerFinisher() override { mgr.finisher(); }
    // ---- batch B
    float RateWindowHold() override {
        if (!rateOn) return 1.0f;
        rateWin.hold = 1;
        return rateWin.rate;
    }
    void RateWindowRelease() override {
        if (rateOn) rateWin.hold = 0;
    }
    void Cache98F6c() override {}  // [cache+0x98]: the hero's look-at component, not hosted
    bool WebComp() override { return false; }  // [cache+0x310]: no web attach component on the host hero
    void WebHold(float) override { unhosted("0xf194a0"); }
    void WebHoldAgain() override { unhosted("0xf19850"); }
    void WebHoldTime(float) override { unhosted("0xf19870"); }
    void WebRelease() override { unhosted("0xf19960"); }
    // 0x1455380(actor, +0x188, actor pos + 0.05 up, mover vf16 velocity with y = mover +0x718 unless +0x77c bit 5,
    // -|mover +0x61c|, 1e30, 0.05, no up, 0, 1).
    void Trajectory(st::MeleeBase& st) override {
        const Vec3 p = row(f->hero, 3);
        Vec3 v = st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(f->mover), true);
        if (!(MoverFlags() & 0x20)) v.y = MoverVyLimit();
        const float a = -std::fabs(get<float>(f->mover, 0x61c));
        auto& r = *reinterpret_cast<msm2::predict::TrajectoryResult*>(reinterpret_cast<uint8_t*>(&st) + 0x188);
        f->hooks->predict(r, {{p.x, p.y + 0.05f, p.z}, v, a, 1e30f, 0.05f, nullptr, 0.0f, 1});
    }
    float AnimRate() override { return clip().rate; }
    // ---- batch C: 0x3533ae0 on [cache+0x100], the moving platform follow; no platform under the host hero.
    Vec3 HeadingAdjust(const Vec3& heading) override { return heading; }
    // ---- vf13 / vf36
    void BaseExit() override {}
    void ActorClear(uint32_t) override {}
    void TargetUnlock(uint32_t, bool) override {}
    void ActorUnlockAll() override {}
    void MeleeCompEnd() override {}  // 0x10ba7e0 on HeroMoverManager: its melee config, no reader hosted
    void ExitEffect() override {}    // 0x2a3eea0: a visual effect
    void ExitAnim(bool rate1) override {
        g().Restart(0);
        if (rate1) g().SetRate(1.0f, 0);
    }
    void DodgeContinue() override { f->hooks->dodgeContinue(); }
    void MeleeEnd() override { f->wam->endMove(); }
    void CombatTargetEnd() override {}
    void ReleaseComp(uint32_t* handle) override {
        if (manager != 0 && *handle == manager) RemoveManager();
        *handle = 0;
    }

    void begin(const MeleeFrame& fr, const st::MeleeData& data, const st::MeleeIntoCollisionData* intoData);

    // The bots' synced reaction (STAND-IN, melee.h): the start packets at the impact.
    void releaseHits() {
        const msm2::animgraph::Instance* c = g().Current(0);
        if (pending.empty() || !c || !(hitTime <= c->Time() + ImpactFireLead(f->dt, c->rate))) return;
        f->hooks->hits(pending);
        pending.clear();
    }
};

// HeroStateMeleeIntoCollision's engine: the base's calls are MeleeIntoCollisionOnBase's over Impl, the state's own here.
struct HostMeleeSynced::Impl::Into final : st::MeleeIntoCollisionOnBase {
    Impl& m;
    alignas(16) uint8_t actor[0x80] = {};  // ActorTransform's rows and row lengths
    explicit Into(Impl& i) : MeleeIntoCollisionOnBase(reinterpret_cast<uint8_t*>(&i.image), i, kGlobals), m(i) {}
    // [ours] a ped stands on nothing that moves (HostWam::FinderEngine): the record's ground handle is 0 and resolves to nothing.
    bool Entity(uint32_t handle, const uint8_t**) override {
        if (handle != 0) unhosted("HeroStateMeleeIntoCollision on a ground object");
        return false;
    }
    void UserPlace(const uint8_t place[0x28]) override { std::memcpy(m.f->wam->user().f68, place, 0x28); }  // 0xfbbbc0: the hit packets carry it
    bool ExactClass() override { return true; }
    void WallThrashHelper() override {}  // [ours] 0xfc2a60: the hero's WAMComboTagHelperWallThrash component is not hosted
    void RemoveManager() override { m.RemoveManager(); }
    uint64_t Target() override { return m.f->wam->actorOf(m.s.object); }
    Vec3 TargetPosition(uint64_t target) override { return row(m.f->wam->transformOf(target)->m, 3); }
    Vec3 HeroPosition() override { return row(m.f->hero, 3); }
    // 0x28ce180(graph, +0x150, 1) -> the clip; 0x28d79e0(clip, &out, 0, clip +0x400, 0): out +0x3c is the z of the record's second translation.
    bool ClipTravel(float* v) override {
        const msm2::animgraph::Instance* c = m.g().Current(0);
        if (!c || c->cls->hash() != m.s.animClass) return false;
        *v = m.f->anim->rootBlock(*c, 0.0f, c->duration).pair[1].t.z;
        return true;
    }
    bool DamageSynced() override { return m.DamageSynced(); }
    uint32_t AddManager(uint32_t mode, bool hasTarget, const Mat4& anchor) override {
        if (!hasTarget) unhosted("HeroStateMeleeIntoCollision without a target");
        ManagerDesc d{};
        d.animClass = m.Anim().animClass;
        d.f20 = 1, d.f24 = 4, d.f28 = 0, d.mode = mode, d.f30 = 1;
        d.f48 = 3;  // the prius' own (PriusDefaults): the state does not write it
        d.guests[0] = m.s.object, d.guestCount = 1;
        d.guestAnim = m.Anim().guestAnim;
        d.subLocation = m.s.subLocation;
        d.actionF34 = m.Action().f34;
        m.mgr.create(m.mframe(), d, [this](uint32_t t) { return m.pedOfHandle(t); }, 0, &anchor);
        m.guestClass = d.guestAnim;
        return m.manager = kManagerHandle;
    }
    uint8_t* ManagerAnchor() override { return m.mgr.live() ? m.mgr.sync().anchorWords() : nullptr; }
    bool ManagerMotion(Vec3* disp, Vec3* face) override {
        if (!m.mgr.live()) return false;
        m.mgr.motion(m.mframe(), disp, face);
        return true;
    }
    const uint8_t* ActorTransform() override {
        const float one[3] = {1.0f, 1.0f, 1.0f};
        std::memcpy(actor, &m.f->hero, sizeof m.f->hero);
        std::memcpy(actor + 0x70, one, sizeof one);
        return actor;
    }
    void GraphRoot(Quat* rot, Vec3* move) override { m.GraphRoot(rot, move); }
    void BaseVf20() override { unhosted("HeroStateMeleeIntoCollision vf20 (HeroStateMeleeBase 0x1247640)"); }
    void ReleaseManager() override { m.ReleaseComp(&m.s.managerComp); }  // +0x458, this state's manager handle too
    void ManagerRelease(uint32_t target) override { m.ManagerRelease(target); }
    bool Manager() override { return m.mgr.live(); }
};

namespace {

[[noreturn]] void unhostedCheck(const char* what) {
    throw std::logic_error(std::string("HostMeleeSynced check: ") + what + " is not hosted");
}

// 0x1249e80's callees for HeroStateMeleeSyncedLocal.
struct CheckEnv final : st::MeleeCheckEnv, st::MeleeTargetEnv {
    const KickCheckFrame& k;
    st::MeleeDriver& d;
    KickHost& h;
    CheckEnv(const KickCheckFrame& kf, st::MeleeDriver& dr, KickHost& host) : k(kf), d(dr), h(host) {}

    bool Impact(st::MeleeImpact* out) override { return h.wam().impact(out); }
    float GraphTime() override { return k.clipTime; }
    bool GraphA0() override { return true; }
    bool GraphA8() override { return float(msm2::sf(k.clipDuration) - msm2::sf(k.clipTime)) <= 0.0f; }
    bool ActorF60() override { return false; }  // 0x342a180: no time-stop component
    bool Target() override { return h.wam().actorOf(d.target) != 0; }
    float MoverF6dc() override { return k.moverF6dc; }
    bool JumpPressed(float window) override { return h.jumpPressed(window); }
    void Notify178A() override { h.wam().hitWindowStart(); }
    void Notify178B() override { h.wam().hitWindowEnd(); }
    bool TargetFlag8() override {  // 0xfdd430(target, 8): WAMTarget (+0x108 | +0x10c) & 8
        const uint8_t* wt = h.wam().wamTargetOf(h.wam().actorOf(d.target));
        if (!wt) return false;
        return ((get<uint32_t>(wt, 0x108) | get<uint32_t>(wt, 0x10c)) & 8) != 0;
    }
    bool Tm138(uint32_t f17c) override { return h.jumpToAirTarget(d.target, f17c); }
    bool Tm148(const st::TransitionWindow& w, float time, bool impact, uint8_t* out) override {
        return st::TmMeleeTarget(Target(), w, time, impact, out, *this);
    }
    const float* LockOn() override { return st::WamPickerLockOn(h.wam().picker()); }
    bool Move() override { return h.wam().move(d.move) != nullptr; }
    bool MoveOutro(uint32_t* v) override {
        const uint8_t* def = h.wam().move(d.move)->def;
        const uint8_t* p = get<const uint8_t*>(def, 0x248);
        if (!p || get<uint32_t>(p, 8) != 0xfc4681f2) return false;
        *v = get<uint32_t>(get<const uint8_t*>(def, 0x240), 0x34);
        return true;
    }
    bool RequestOutro(const st::MeleeOutroData&) override { unhostedCheck("HeroStateMeleeOutro"); }
    bool Web() override { return d.web != 0; }
    bool HasButtons() override { return true; }
    float WebTime() override { unhostedCheck("0x1580b10 (web handle)"); }
    void TimeScaleClear() override { unhostedCheck("0x2db0240 (web handle)"); }
    bool GroundJump() override { unhostedCheck("TM +0x2a8(0, 0x4005) (web handle)"); }
    void WebRelease() override { unhostedCheck("0x1580b50 (web handle)"); }
    Vec3 MoverVelocity() override { return k.moverVel; }
    float StickMag() override { return h.stickMag(); }
    uint8_t TmStance() override { return h.tmStance(); }
    bool RequestLand(const st::MeleeLandData& q) override { return h.meleeLand(q); }
    bool RequestLandIdle(const st::MeleeLandIdleData& q) override { return h.meleeLandIdle(q); }
    bool Vf27(uint32_t) override { return false; }  // 0x124ad90
    bool Vf25() override { return true; }           // 0x124ad70
    bool Vf26() override { return true; }           // 0x124ad80
    bool AnimTransition(const st::TransitionWindow& w, uint32_t mask) override {
        return MeleeGroundWindow(k, h, w, mask, nullptr);
    }
    bool Notify178C() override { return false; }  // 0x10b7f30: slow-motion channel 4 (no slow motion hosted)
    float GraphRate() override { return k.clipRate; }
    void LockOnTick(const st::TransitionWindow& w) override { st::WamPickerWindow(h.wam().picker(), w, true); }
    bool Window(const st::TransitionWindow& w, uint32_t mask) override { return MeleeAirWindow(k, h, w, mask, nullptr); }
    // TM +0x148's.
    bool LockOn(float* f08) override {
        const st::WamPicker& p = h.wam().picker();
        if (!p.lock.move) return false;
        *f08 = p.lock.to;
        return true;
    }
    // TM +0x140 0x1108130 (HeroStateJumpToAirTarget after a hit): its packet test 0x69a3d0 on the target's
    // HitReactGame. STAND-IN: a GTA ped's reaction is GTA's (no MSM2 hit reaction on the peds until step 3), so it
    // takes no jump-to-air packet and the jump does not start.
    bool Attack() override { return false; }
};

}  // namespace

HostMeleeSynced::HostMeleeSynced() : m_(std::make_unique<Impl>()) { m_->ic = std::make_unique<Impl::Into>(*m_); }
HostMeleeSynced::~HostMeleeSynced() = default;

void HostMeleeSynced::begin(const MeleeFrame& f, const st::MeleeData& data) { m_->begin(f, data, nullptr); }
void HostMeleeSynced::begin(const MeleeFrame& f, const st::MeleeIntoCollisionData& data) { m_->begin(f, data.melee, &data); }
bool HostMeleeSynced::intoCollision() const { return m_->live && m_->into; }

void HostMeleeSynced::Impl::begin(const MeleeFrame& f, const st::MeleeData& data, const st::MeleeIntoCollisionData* intoData) {
    Impl& m = *this;
    if (m.live) throw std::logic_error("HostMeleeSynced::begin while a melee state is active");
    m.f = &f;
    m.rateWam = f.wam;
    m.rateAnim = f.anim;
    m.data = &data;
    m.image = {};
    m.into = intoData != nullptr;
    m.RemoveManager();
    m.pending.clear();
    m.guestPeds.clear();
    m.guestClass = 0;
    if (m.into) {
        m.ic->Reset();
        m.ic->Enter(*intoData);
    } else {
        st::MeleeSyncedReset(m.s, m);
        st::MeleeSyncedEnter(m.s, data, kGlobals, m);
    }
    m.data = nullptr;
    m.hitTime = std::fmax(m.s.window430, 0.0f);
    // The move's first hit on its target, when the target's synced reaction starts: the clip's NoTargetTime when the
    // impact manager keeps one (+0x1178: its code 1 request; dev/finisher-5's finisher sends it at 0.25 s, the impact
    // is at 1.38 s), else the first impact.
    m.joinTime = m.hitTime;
    if (const uint8_t* ic = f.wam->impactComponent()) {
        float nt;
        std::memcpy(&nt, ic + 0x1178, 4);
        if (nt >= 0.0f) m.joinTime = nt;
    }
    // HeroStateMeleeSyncedLocal (HeroStateMeleeIntoCollisionLocal's vf11 0x124da20 is the same code on its own class): vf10 0x1249a60 (+0x170 the actor's +0x34), vf11 0x1254120 (base 0x1249bb0: the move,
    // +0x16c, its first min(count, 2) targets, the heading; vf19 0x124a6f0: HeroStateType +0x2c sets +0x180 bit 2 (the
    // move lands); the web handle +0x184 needs the 0xb6b36c0 component the host hero has not).
    m.d = {};
    m.d.f170 = f.hero.r[3].y;
    m.d.move = data.move;
    const msm2::wam::WamMove* mv = f.wam->move(data.move);
    m.d.count = mv->targetCount < 2 ? mv->targetCount : 2;
    for (int32_t i = 0; i < m.d.count; ++i) m.d.targets[i] = mv->targets[i];
    m.d.target = m.d.count > 0 ? m.d.targets[0] : 0;
    const void* hst = get<const void*>(mv->def, 0x258);
    if (f.wam->isA(hst, 0x86a46881) && static_cast<const uint8_t*>(hst)[0x2c]) m.d.flags |= 4;
    m.live = true;
    m.struck = false;
}

bool HostMeleeSynced::check(const MeleeFrame& f, const KickCheckFrame& k, KickHost& h) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostMeleeSynced::check without a melee state");
    m.f = &f;
    CheckEnv env(k, m.d, h);
    return st::MeleeCheckTransitions(m.d, reinterpret_cast<st::MeleeProc&>(m.s), kCheckGlobals, env);
}

void HostMeleeSynced::step(const MeleeFrame& f) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostMeleeSynced::step without a melee state");
    m.f = &f;
    m.mgr.frame(m.mframe());
    if (m.into) {
        m.ic->FrameA();
        m.ic->Update(f.dt);
        m.ic->FrameB();
    } else {
        st::MeleeSyncedFrameA(m.s, m);
        st::MeleeSyncedFrameB(m.s, m);
        st::MeleeSyncedFrameC(m.s, m);
    }
    m.releaseHits();
}

void HostMeleeSynced::exit(const MeleeFrame& f) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostMeleeSynced::exit without a melee state");
    m.f = &f;
    if (m.into) m.ic->Exit();
    else st::MeleeSyncedExit(m.s, m);
    m.pending.clear();
    m.live = false;
}

void HostMeleeSynced::drop() {
    Impl& m = *m_;
    m.mgr.end(nullptr);  // the frame of the last call is gone: the bots' previews are replaced by their next move's
    m.manager = 0;
    m.pending.clear();
    m.guestPeds.clear();
    m.guestClass = 0;
    m.live = false;
}

// 0x124bad0, the driver's handler of the EnableJumpToAirTargetEvent message (.data 0xba46228): +0x180 bit 0 (the
// jump to the launched target may be taken), +0x17c the event's class (0: TM +0x138's own), +0x178 its +0x148.
// [ours] the event's class and float are not read from the clip (the takes' requests carry no class: dev/jumptoair-1
// and -3, r9 0 at TM +0x138); 0xf3d110(actor, class) for a class is not hosted.
void HostMeleeSynced::jumpToAirEvent(const msm2::animgraph::Graph::Event& e) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostMeleeSynced::jumpToAirEvent without a melee state");
    if (e.ev->type != 0x6552220d) throw std::logic_error("HostMeleeSynced::jumpToAirEvent: not an EnableJumpToAirTargetEvent");
    m.d.flags |= 1;
    m.d.f17c = 0;
}

void HostMeleeSynced::gravityEvent(const MeleeFrame& f, const msm2::animgraph::Graph::Event& e) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostMeleeSynced::gravityEvent without a melee state");
    m.f = &f;
    // 0x32582c0: an event of an instance blending out (flags bit 21 without bit 31) is not taken.
    const bool ignored = (e.in->flags & msm2::animgraph::kBlendOut) && !(e.in->flags & 0x80000000u);
    if (e.ev->type == 0x022988d2) {  // HeroDisableGravityEvent
        const uint32_t* allow = e.ev->Field(kAllowSteppingOffLedges);
        if (m.into) m.ic->GravityOff(ignored, allow && *allow != 0);
        else st::MeleeSyncedGravityOff(m.s, ignored, allow && *allow != 0, m);
    } else if (e.ev->type == 0x8795799c) {  // HeroEnableGravityEvent
        if (m.into) m.ic->GravityOn(ignored);
        else st::MeleeSyncedGravityOn(m.s, ignored, m);
    } else {
        throw std::logic_error("HostMeleeSynced::gravityEvent: not a gravity event");
    }
}

void HostMeleeSynced::anchorEvent(const MeleeFrame& f, const msm2::animgraph::Graph::Event& e) {
    Impl& m = *m_;
    if (!m.live || !m.mgr.live()) return;
    m.f = &f;
    // 0x32582c0: an event of an instance blending out (flags bit 21 without bit 31) is not taken, as the gravity events.
    if ((e.in->flags & msm2::animgraph::kBlendOut) && !(e.in->flags & 0x80000000u)) return;
    m.mgr.anchorEvent(*e.ev);
}

EnemyHero HostMeleeSynced::enemy(const MeleeFrame& f) const {
    const Impl& m = *m_;
    EnemyHero e;
    e.world = f.hero;
    if (!m.live || m.guestPeds.empty() || !m.guestClass) return e;
    const msm2::animgraph::Instance* c = f.anim->heroGraph().Current(0);
    if (!c || c->cls->hash() != m.s.animClass) return e;
    e.attack = true;
    e.time = c->Time();
    e.impact = m.joinTime;
    e.lead = ImpactFireLead(f.dt, c->rate);
    const auto rel = f.anim->heroGraph().FirstEvent(*c, kReleaseEvent);
    e.release = rel ? rel->time : -1.0f;
    e.guestClass = m.guestClass;
    e.guests = m.guestPeds;
    e.wamFlags = f.wam->user().flags;
    return e;
}

uint32_t HostMeleeSynced::guestClass() const { return m_->live ? m_->guestClass : 0; }

std::vector<int> HostMeleeSynced::guests() const {
    if (!m_->live || !m_->guestClass) return {};
    return m_->guestPeds;
}

bool HostMeleeSynced::struck(const MeleeFrame& f) {
    Impl& m = *m_;
    if (!m.live || m.struck) return false;
    const msm2::animgraph::Instance* c = f.anim->heroGraph().Current(0);
    if (!c || c->cls->hash() != m.s.animClass || c->Time() < std::fmax(m.s.window430, 0.0f)) return false;
    return m.struck = true;
}

bool HostMeleeSynced::active() const { return m_->live; }
void HostMeleeSynced::preAdvance(float dt) {
    if (!m_->live) return;
    m_->rateWindowStep(dt);  // MSM2: 0x3b6d10 before SyncedAnimSystem's 0x36a5c60 (dev/clipclock-1 4463: the rate from 0x3b70d3, then the manager's from 0x36a417c)
    m_->mgr.preAdvance(dt);
}

// AnimRateWindowController's frame. A request waits until the graph plays its class (MSM2's move start requests with the class playing: dev/clipclock-1 4477,
// the request's update sets a rate), then 0x3b5da0's writes and its update with dt 0; that frame has no other update (MSM2's system update of the frame ran
// before the move's start). OURS: the wait; the component's +0x48 bit 12 (not read: what sets it) is taken as clear; the actor's dt is the frame's.
void HostMeleeSynced::Impl::rateWindowStep(float dt) {
    if (!rateWam || !rateAnim) return;
    struct Env final : msm2::anim::RateWindowEnv {
        Impl& m;
        msm2::animgraph::Graph& graph;
        float dt;
        Env(Impl& i, float d) : m(i), graph(i.rateAnim->heroGraph()), dt(d) {}
        bool Instance(uint32_t* anim) override {
            const msm2::animgraph::Instance* c = graph.Current(0);
            if (!c) return false;
            *anim = c->cls->hash();
            return true;
        }
        bool Frozen() override { return false; }
        float AnimTime() override { return graph.LayerTime(0); }
        float AnimRate() override {
            const msm2::animgraph::Instance* c = graph.Current(0);
            return c ? c->rate : 1.0f;
        }
        float ActorDt() override { return dt; }
        void SetRate(float rate) override { graph.SetRate(rate, 0); }
        void Remove() override {  // 0x29ba570: the component leaves the actor (its vf8 0x3b59d0 drops the sections)
            m.rateOn = false;
            m.rateWin.count = 0;
        }
    } env(*this, dt);
    if (const uint8_t* request = rateWam->rateRequest()) {
        uint32_t anim, playing;
        std::memcpy(&anim, request, 4);
        if (env.Instance(&playing) && playing == anim) {
            // A made component starts with its vf0 0x3b59a0: no section, the rate 1, hold.
            if (!rateOn) {
                rateWin.count = 0;
                rateWin.rate = 1.0f;
                rateWin.hold = 1;
            }
            rateOn = true;
            msm2::anim::RateWindowSet(rateWin, request, env);
            rateWam->rateRequestTaken();
            return;
        }
    }
    if (rateOn) msm2::anim::RateWindowUpdate(rateWin, dt, env);
}

bool HostMeleeSynced::managerAnchor(Mat4* out, const Mat4& hero) const {
    if (!m_->live || !m_->mgr.live()) return false;
    *out = m_->mgr.syncAnchor(hero);
    return true;
}
bool HostMeleeSynced::propAlign(int index, Mat4* target, Mat4* guest, bool* fromGuest) const {
    if (!m_->live || !m_->mgr.live()) return false;
    HostSyncedAnim& sy = m_->mgr.sync();
    const uint32_t id = msm2::syncanim::IdAt(sy.manager(), index);  // 0x36a0940, as SyncedAnimPropAlign vf11 0x36a5560 asks
    if (id == 0) return false;
    *target = sy.locator(id, 0);
    *guest = sy.xformCopyOf(id);
    *fromGuest = sy.allows(msm2::syncanim::IdAt(sy.manager(), 0), 4);
    return true;
}
// For the log line of the finisher camera's start: what the manager's anchor solve was given and the anchor modifier the move names (0xdfd5e633 SAAMFixedDistance,
// hosted; 0x7c955b43 SAAMAlignToTargetLocation, not hosted: no move names it).
std::string HostMeleeSynced::anchorNote() const {
    if (!m_->live || !m_->mgr.live()) return "no manager";
    const msm2::syncanim::SyncedAnimManager& man = m_->mgr.sync().manager();
    const msm2::Mat4& a = m_->mgr.sync().anchor();  // the solved anchor +0xc08 (the camera's is SyncAnchor, managerAnchor)
    char b[256];
    std::snprintf(b, sizeof b, "manager kind %d mode %d project %d host %d, anchor modifier type 0x%08x (%u live), anchor (%.2f %.2f %.2f) yaw %.0f", int(man.kind), int(man.mode), int(man.project),
                  int(man.hostIndex), m_->modifierType, unsigned(m_->mgr.sync().modifierCount()), a.r[3].x, a.r[3].y, a.r[3].z, std::atan2(a.r[2].x, a.r[2].z) * 57.29578f);
    return b;
}
const st::MeleeSynced& HostMeleeSynced::state() const { return m_->s; }

}  // namespace msm2host
