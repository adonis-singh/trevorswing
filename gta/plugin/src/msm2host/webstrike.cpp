#include "actor_events.h"
#include "webstrike.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "kickweb.h"
#include "melee_weblines.h"
#include "msm2/state_traversal_strike.h"
#include "msm2/state_web_line_fire.h"
#include "msm2/state_web_line_fire_local.h"
#include "msm2/web_line_events.h"
#include "msm2/web_line_fire.h"
#include "ported.h"
#include "rangedtarget.h"
#include "tminput.h"
#include "wam.h"

namespace msm2host {

namespace st = msm2::state;
namespace wl = msm2::webline;
namespace ag = msm2::animgraph;

namespace {
constexpr uint32_t kHostedNext = 1;  // a next state for the line fire's OnExit that is no class it asks about
constexpr uint32_t kYankBaseNext = 2, kYankBaseClass = 0xb2404b0;  // one that is a HeroStateWebYankBase (the ClassInfo its OnExit asks NextIs about)

[[noreturn]] void unhosted(const char* what) {
    throw std::logic_error(std::string("HostWebStrike: ") + what + " is not hosted");
}

template <class T> T Get(const uint8_t* b, size_t off) {
    T v;
    std::memcpy(&v, b + off, sizeof v);
    return v;
}
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
Vec3 sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(const Vec3& a) { return std::sqrt(dot(a, a)); }

// Classes and hashes.
constexpr uint32_t kLineFireClass = 0xb23f190, kLineFireLocalClass = 0xb23f3a0;
constexpr uint32_t kStartWebLine = 0xc2b52c3b, kStopWebLine = 0x430d2232;
constexpr uint32_t kSyncJoint = 0xbc899af4;
// StartWebLineEvent / StopWebLineEvent payload fields as the graph data flattens them (anim/graph_data.py payload_fields: a nested object's fields under their own name
// hashes): HandType, OverrideRopeType, and the OverrideLocation's Type, Obj.ParticipantType, Obj.LocatorName, Obj.TargetType, Obj.Offset.X / Y / Z.
constexpr uint32_t kHandType = 0xe20806ea, kFieldRopeType = 0xfcddb18a;
constexpr uint32_t kFieldType = 0xbc4e9799, kFieldParticipant = 0x6d4eed03, kFieldLocator = 0x5814524d, kFieldTargetType = 0x75a19d21;
constexpr uint32_t kFieldX = 0x5e33418d, kFieldY = 0x2934711b, kFieldZ = 0xb03d20a1;
// The ids the host gives the strike's components: the hero entity record is HostWam's; the strike's
// WebLineEventManager handle, the rope manager.
constexpr uint32_t kManagerHandle = 0x7001, kRopeManagerHandle = 1;
constexpr uint64_t kRopeManagerId = 2, kSyncedId = 3;
// .data words the state code reads (the exe image's values): 0x99e8078 / 0x99e807c / 0x99c190c (HeroStateWebLineFire),
// 0x99e8081 directional yank, 0x99e8080 the strike camera, 0x99e8084 pull time, 0x99c9b84 yank hold, 0xb23f385,
// 0x99e7880 / 0x99e7881 the alternate yank controls, 0x99e7ab0 / 0x99e7aac the input windows.
constexpr float kWlfF8078 = 1.0f, kWlfF807c = 0.5f, kWlfF190c = 0.65f;
constexpr uint8_t kDirYank = 1, kStrikeCamera = 1, kRetargetOn = 0, kAltYank = 1, kAltYank2 = 1;
constexpr float kPullTime = -1.0f, kYankHold = 0.26667f, kWindowRecent = 0.1f, kWindowMin = 0.2f;
constexpr uint32_t kWebYankBot = 0xb513d2d6;  // the web yank button's action (port/state/web_line_fire_local.cpp YankButton)

}  // namespace

struct HostWebStrike::Impl final : wl::LineEngine {
    enum class Phase { None, LineFire, Flight };
    Phase phase = Phase::None;
    const WebStrikeFrame* f = nullptr;
    double enterTime = 0;          // the state's entry (TimeInState, TimeInPhase)
    bool requested = false;        // sm +0xe38: a state was requested this check
    std::optional<st::WebLineFireData> lineReq;
    std::optional<st::WebRushData> flightReq;
    bool flightRush = false;  // the request is HeroStateWebRushToMelee's
    bool meleeReq = false, fallReq = false, windowReq = false, yankReq = false;
    // The web yank button's hold through the line fire: whether it reached MSM2's yank hold (kYankHold, YankButton 0x128c250's ButtonHeld on the button's own hold time, which
    // counts from the press, the frames before the state starts included). The yank's question to the hooks carries it: a hold let go before the fire clip's end is still a hold.
    // (The host counted the button's frames from the state's entry, four frames after the press: a press let go 0.30 .. 0.33 s after it had made the Local's mode 1, MSM2's
    // yank, but not the host's hold, so the yank was declined and no strike was taken: the lines went out and nothing followed. The user, 2026-10-14: "sometimes does the weird
    // thing of attaching webs to them, not swinging them".)
    bool yankHeld = false;
    bool rush = false;  // Phase::Flight is HeroStateWebRushToMelee (the ground strike), else the TSF
    alignas(16) st::WebLineFireProc wlf{};
    alignas(16) st::WebLineFireLocal wlfl{};
    alignas(16) st::WebRushProc tsf{};
    alignas(16) st::WebRushLocal tsfl{};
    // The strike's WebLineEventManager (HeroStateWebLineFire adds it on the hero, 0x1288350) and its lines.
    wl::WebLineEventManager mgr{};
    bool mgrLive = false;
    wl::LineLocation newLoc{};
    std::vector<std::unique_ptr<wl::WebShooterLine>> lines;
    uint32_t nextLine = 0x100;
    // Collision sweeps by handle.
    std::unordered_map<uint32_t, std::pair<bool, Vec3>> sweeps;
    // Coll_GetResult's record for the rush's sweeps (u16 +0xa the hit count) with the hit's position.
    struct SweepRes {
        alignas(8) uint8_t rec[0x10];
        Vec3 pos;
    };
    std::unordered_map<uint32_t, SweepRes> sweepRes;
    uint32_t nextSweep = 1;
    // Event scratch (the engine's message pool): the host's events have no receivers.
    alignas(16) uint8_t msg[0x200]{};

    // ---- the frame's world
    msm2::animgraph::Graph& g() { return f->anim->heroGraph(); }
    HostWam& wam() { return *f->wam; }
    float tis() const { return float(f->now - enterTime); }
    Vec3 heroPos() const { return pos(f->hero); }
    uint64_t resolve(uint32_t id) { return id ? wam().actorOf(id) : 0; }
    static uint32_t idOf(uint64_t actor) {
        const uint8_t* a = reinterpret_cast<const uint8_t*>(actor);
        return (Get<uint16_t>(a, 8) & 0x7ffu) << 20 | (Get<uint32_t>(a, 0xc) & 0xfffff);
    }
    Vec3 actorPos(uint64_t actor) { return pos(wam().transformOf(actor)->m); }
    const uint8_t* actorXform(uint64_t actor) { return reinterpret_cast<const uint8_t*>(wam().transformOf(actor)); }

    // HeroRangedTargetCollider 0x10481a0(coll, type, 1) and HeroRangedTargetProcessor 0x10ddbd0(proc, &out, 1): MSM2's pipeline on the host (rangedtarget.h); the pick is a
    // ped handle, resolved to the WAM's actor like every other target here.
    uint64_t collTarget(uint32_t type) {
        const uint32_t handle = f->ranged->aimTarget(type);
        return handle ? resolve(handle) : 0;
    }

    // ---- the graph
    const ag::Instance* current() { return g().Current(0); }
    float clipEvent(uint32_t key) {
        const ag::Instance* c = current();
        if (!c) return -1.0f;
        const auto ev = g().FirstEvent(*c, key);
        return ev ? ev->time : -1.0f;
    }

    // ---- collision
    uint32_t sweep(const Vec3& a, const Vec3& b, float r) {
        RayHit hit{};
        const bool h = f->world->sweep(a, b, r, hit);
        const uint32_t handle = nextSweep;
        nextSweep = nextSweep == 0xfffe ? 1 : nextSweep + 1;
        sweeps[handle] = {h, hit.normal};
        SweepRes& res = sweepRes[handle];
        std::memset(res.rec, 0, sizeof res.rec);
        const uint16_t hits = h ? 1 : 0;
        std::memcpy(res.rec + 0xa, &hits, 2);
        res.pos = hit.pos;
        return handle;
    }

    // ---- the strike's line manager (the WebLineEventManager's 0x1032b30 / 0x1032ed0 / 0x1032f00 and the location
    // helpers 0x1160d50 / 0x1161130 / 0x1161370 / 0x1160ea0, from the disassembly)
    void freshManager() {
        mgr = {};
        mgr.location.f3d = 0xff;
        mgr.first_spawn = 0xffffffff;
        mgrLive = true;
    }
    bool managerSide(uint8_t side) {  // 0x1032ed0: a line handle in the side's ring (side 1: +0xa8, else +0x98)
        for (uint32_t h : mgr.ring[side == 1 ? 1 : 0])
            if (h) return true;
        return false;
    }
    // 0x1032b30: no spawn yet: single, the current clip's StartWebLineEvent (a default one without), then per hand
    // type the sides' stop / spawn / store as 0x1032d90 does.
    void fireNow() {
        if (mgr.spawns > 0) return;
        mgr.single = 1;
        const ag::Instance* c = current();
        if (!c) return;
        wl::WebLineEvent ev{};
        if (const auto e = g().FirstEvent(*c, kStartWebLine)) ev = lineEvent(*e->ev);
        const uint32_t hand = ev.hand;
        if (hand - 2u <= 1u && !(mgr.single && mgr.ring_index[1])) {
            if (!mgr.keep) wl::StopSide(mgr, 1, *this);
            wl::StoreLine(mgr, 1, wl::Spawn(mgr, 0, ev, *this), *this);
        }
        if (!(hand & ~3u) && hand != 2 && !(mgr.single && mgr.ring_index[0])) {
            if (!mgr.keep) wl::StopSide(mgr, 0, *this);
            wl::StoreLine(mgr, 0, wl::Spawn(mgr, 1, ev, *this), *this);
        }
        purge();
    }
    // The event as MSM2 builds it from the clip's payload: the melee web lines' decode (WebLineEventOf, melee_weblines.h) over the graph's flattened fields, so the
    // locations it hosts (none, Base, Default, Locator of a guest, Offset) are hosted here the same way.
    static wl::WebLineEvent lineEvent(const ag::ClipEvent& ev) {
        const auto word = [&](uint32_t fld) {
            const uint32_t* v = ev.Field(fld);
            return v ? *v : 0u;
        };
        const auto real = [&](uint32_t fld) { return __builtin_bit_cast(float, word(fld)); };
        WebLinePayload p;
        p.hand = word(kHandType);
        p.ropeType = word(kFieldRopeType);
        p.location = word(kFieldType);
        p.participant = word(kFieldParticipant);
        p.locator = word(kFieldLocator);
        p.targetType = word(kFieldTargetType);
        p.offset = {real(kFieldX), real(kFieldY), real(kFieldZ)};
        wl::WebLineEvent e{};
        if (!WebLineEventOf(p, ev.type == kStartWebLine, &e)) unhosted("a web line event on the hero's own joints or an iron arm's hand");
        return e;
    }
    void purge() {
        std::erase_if(lines, [](const auto& p) { return (p->flags & 2) != 0; });
    }

    // ---- LineEngine (the hero is HostWam's actor; peds are its actors; lines and the rope manager the strike's)
    bool EventEnabled(const wl::WebLineEvent&) override { return true; }
    uint32_t FrameClock() override { return f->frame; }
    wl::WebShooterLine* CreateLine() override {
        auto l = std::make_unique<wl::WebShooterLine>();
        std::memset(l.get(), 0, sizeof *l);
        l->actor = ActorId();
        l->time_scale = 1.0f;
        l->handle = nextLine++;
        l->flags = 1;
        wl::InitShooterLine(*l, kRopeManagerHandle);
        lines.push_back(std::move(l));
        return lines.back().get();
    }
    void DestroyLine(wl::WebShooterLine& l) override {
        wl::OnDestroy(l, *this);
        l.flags = uint8_t((l.flags & ~1) | 2);
    }
    void ComponentReset(void*) override {}
    wl::WebShooterLine* Line(uint32_t handle) override {
        if (handle == 0) return nullptr;
        for (auto& l : lines)
            if (l->handle == handle && !(l->flags & 2)) return l.get();
        return nullptr;
    }
    std::vector<wl::WebShooterLine*> Lines() override {
        std::vector<wl::WebShooterLine*> v;
        for (auto& l : lines)
            if (!(l->flags & 2)) v.push_back(l.get());
        return v;
    }
    uint64_t ActorId() override { return wam().actorOf(wam().heroHandle()); }
    uint32_t ActorHandle() override { return wam().heroHandle(); }
    Vec3 ActorPosition() override { return heroPos(); }
    bool ActorObject(Mat4* m, float* f78) override {
        *m = f->hero;
        *f78 = 1.0f;
        return true;
    }
    bool Entity(uint32_t handle, wl::LineEntity* out) override {
        const uint64_t a = resolve(handle);
        if (!a) return false;
        out->id = a;
        out->handle = idOf(a);
        out->object = true;
        out->kind = 0;
        out->matrix = wam().transformOf(a)->m;
        // The object's +0x40: its local bounds centre (LocationPoint takes it through the matrix), the ped's
        // bounds centre above its feet.
        out->center = {0.0f, wam().boundsCenterHeight(a), 0.0f};
        if (const WorldPed* p = f->heldPed ? wam().pedInfo(a) : nullptr; p && p->entity == f->heldPed)
            out->matrix.r[3] = {f->heldAt.x, f->heldAt.y - out->center.y, f->heldAt.z, 1.0f};
        return true;
    }
    uint64_t Component(uint64_t entity, uint32_t cls) override {
        if (entity == ActorId()) {
            switch (cls) {
                case wl::kRopeManagerClass: return kRopeManagerId;
                case wl::kSyncedAnimClass: return kSyncedId;
                case wl::kIronArmsClass:
                case wl::kPlayableVenomClass:
                case wl::kRageModeClass:
                case wl::kWebYankClass:
                case wl::kWebRushToMeleeClass: return 0;
            }
            unhosted("a hero component lookup");
        }
        switch (cls) {  // a ped: none of these components
            case wl::kTargetDataClass:
            case wl::kHitReactClass:
            case wl::kBotWeaponClass:
            case wl::kWeaponGameClass:
            case wl::kTargetEntityClass:
            case wl::kHeroCharacterClass: return 0;
        }
        unhosted("a ped component lookup");
    }
    uint64_t EntityRef(uint32_t handle) override { return handle; }
    bool RefLive(uint64_t ref) override { return resolve(uint32_t(ref)) != 0; }
    uint32_t RefHandle(uint64_t ref) override { return uint32_t(ref); }
    bool Reattach() override { return false; }
    uint32_t SyncedEntity(uint64_t, int32_t) override { return 0; }
    uint8_t AttachPointCount(uint64_t) override { unhosted("TargetData attach points"); }
    bool AttachPointAt(uint64_t, uint8_t, wl::AttachPoint*) override { unhosted("TargetData attach points"); }
    uint32_t HitReactEntities(uint64_t, uint32_t (&)[2]) override { unhosted("HitReactGame grabbers"); }
    bool BotWeaponReady(uint64_t) override { unhosted("BotWeapon"); }
    uint32_t Random() override { unhosted("the attach point draw"); }
    // STAND-IN (the melee web lines', melee_weblines.h "THE JOINTS"): a ped's joint is GTA's bone the World names for the MSM2 locator; an unnamed one gives the
    // ped's bounds centre. The hero's own joints are not hosted.
    bool pedBone(uint64_t entity, uint32_t joint, Vec3* pos) {
        if (entity == ActorId()) return false;
        const WorldPed* p = wam().pedInfo(entity);
        return p && f->world->pedBone(p->entity, joint, pos);
    }
    bool HasJoint(uint64_t, uint32_t) override { return false; }
    bool HasLocator(uint64_t entity, uint32_t joint) override {
        Vec3 b;
        return pedBone(entity, joint, &b);
    }
    Mat4 JointMatrix(uint64_t, uint32_t) override { unhosted("entity joints"); }
    Mat4 LocatorMatrix(uint64_t entity, uint32_t joint) override {
        Vec3 b;
        if (!pedBone(entity, joint, &b)) unhosted("a joint the ped lacks");
        return PedLocatorMatrix(wam().transformOf(entity)->m, b);
    }
    // HeroWebFireEvent to the target: right hand +0x138, fire type +0x13c (its locator: the host has no event strings).
    void FireEvent(uint32_t, uint32_t fireType, bool right, bool, const char*) override {
        uint8_t* e = sendActorEvent(0x7507304a);
        e[0x138] = right;
        std::memcpy(e + 0x13c, &fireType, 4);
    }
    uint32_t IronArmsEntity(uint64_t) override { unhosted("HeroIronArmsManager"); }
    const char* IronArmLocator(uint64_t, int32_t) override { unhosted("HeroIronArmsManager"); }
    bool RageActive(uint64_t) override { unhosted("HeroRageModeManager"); }
    uint64_t RopeManagerAt(uint32_t handle) override {
        if (handle != kRopeManagerHandle) throw std::logic_error("HostWebStrike: a rope manager handle not the hero's");
        return kRopeManagerId;
    }
    int32_t RopeManagerMode(uint64_t) override { return 0; }
    bool Acquire(uint64_t, uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user,
                 uint32_t f984) override {
        return f->ropes->Acquire(handle, kind, slot, cfg, user, f984);
    }
    wl::Rope* RopeAt(uint64_t, uint32_t handle) override { return f->ropes->Lookup(handle); }
    void FarPoint(uint64_t, uint32_t handle, const Vec3& p) override { f->ropes->FarPoint(handle, p); }
    void FarEntity(uint64_t, uint32_t handle, uint32_t entity, const Vec3& p, bool local) override {
        f->ropes->FarEntity(handle, entity, p, local);
    }
    void FarJoint(uint64_t, uint32_t handle, uint32_t entity, uint32_t joint) override {
        f->ropes->FarJoint(handle, entity, joint);
    }
    void ReleaseHandle(uint64_t, uint32_t* handle, bool now, bool keep) override { f->ropes->Release(handle, now, keep); }
    bool SpawnTentacle(uint64_t, int32_t, uint32_t*) override { unhosted("HeroTentacle"); }
    uint64_t TentacleAt(uint32_t handle) override {
        if (handle == 0) return 0;
        unhosted("HeroTentacle");
    }
    bool TentacleTarget(uint64_t, Vec3*) override { unhosted("HeroTentacle"); }
    void TentacleShoot(uint64_t, float) override { unhosted("HeroTentacle"); }
    void TentacleRetract(uint64_t, float) override { unhosted("HeroTentacle"); }
    void TentacleAimPoint(uint64_t, const Vec3&) override { unhosted("HeroTentacle"); }
    void TentacleAimEntity(uint64_t, uint64_t, const Vec3&) override { unhosted("HeroTentacle"); }
    void TentacleAimJoint(uint64_t, uint64_t, uint32_t) override { unhosted("HeroTentacle"); }

    // ---- HTM +0x260 TransitionWebLineFire's words
    struct TmEnv final : st::WebLineFireTmEnv {
        Impl& o;
        explicit TmEnv(Impl& p) : o(p) {}
        bool Pressed(uint32_t h, float w) override { return o.f->input->pressed(h, w, false, false); }
        bool Held(uint32_t h, float minHold, float maxAge, bool ev, bool ih) override {
            return msm2::input::ButtonHeld(o.f->input->cache(), h, minHold, maxAge, ev, ih, o.f->input->now());
        }
        void Consume(uint32_t h) override {
            if (h) o.f->input->consume(h, 0.0f, 0, false);
        }
        // 0x381260(0xac3d400, 8): the input settings' alternate web strike action; none on the host's pad.
        uint32_t InputAction8() override { return 0; }
        bool PickerBuffered4() override { return false; }  // 0xfc9430([cache+0x208], 4): no buffered strike
        bool CollSlotFlag(uint32_t) override { return false; }
        uint32_t CollSlotHandle(uint32_t) override { return 0; }
        uint64_t CollTarget(uint32_t type) override { return o.collTarget(type); }
        uint32_t CollF68() override { return 0; }
        void ProcessorRecord1(float out[6]) override { o.f->ranged->stickRecord(out); }
        uint64_t Resolve(uint32_t h) override { return o.resolve(h); }
        bool ChaseZip() override { return false; }  // the hero's HeroChaseZip: not hosted
        uint32_t ChaseZipTarget() override { return 0; }
        bool TmVf120(uint64_t) override { unhosted("TM +0x120"); }
        bool WebStrikeTarget(uint64_t, float, const Vec3&, bool*, bool*, bool*) override { return false; }
        bool PropCarryable(uint64_t, bool*) override { return false; }
        bool LineFireTracker(float*) override { return false; }
        bool HasThrowComponent() override { return false; }
        uint64_t HeldBot() override { unhosted("a held bot"); }
        uint64_t BotHandle(uint64_t) override { unhosted("a held bot"); }
        float MoverF6dc() override { return Get<float>(o.f->mover, 0x6dc); }
        bool RequestThrowHeldBot(const st::WebThrowHeldBotData&) override { unhosted("HeroStateThrowHeldBot"); }
        bool StateRequested() override { return o.requested; }
        bool ThrowCanYank(uint64_t) override { unhosted("a held bot"); }
        bool TmVf788(uint64_t) override { return false; }  // the enviro yank: not hosted
        // STAND-IN: a ped's HitReactGame accepts the strike's packet (GTA's reaction runs on its hits).
        bool HitReactAccepts(uint64_t t, bool* accepts) override {
            if (!t) return false;
            *accepts = true;
            return true;
        }
        bool ThrowF80e0() override { return false; }
        bool WamTargetPicker() override { return true; }
        bool TargetOnGround(uint64_t t) override {
            const uint8_t* wt = o.wam().wamTargetOf(t);
            return wt && ((Get<uint32_t>(wt, 0x108) >> 13) & 1);
        }
        bool TargetNearGround(uint64_t t) override { return TargetOnGround(t); }
        uint32_t YankType(uint64_t) override { return 0; }  // 0x1460ac0: a ped has no web yank type
        bool TmVf268(uint64_t, uint32_t) override { return false; }
        uint32_t Stance() override { return o.f->stance(); }
        uint64_t TargetHandle(uint64_t t) override { return idOf(t); }
        bool StateIs(uint32_t cls) override { return cls == kLineFireClass && o.phase == Phase::LineFire; }
        bool LineFireComponent(uint8_t* b) override {
            if (o.phase != Phase::LineFire) return false;
            *b = reinterpret_cast<const uint8_t*>(&o.wlf)[0x1d9];
            return true;
        }
        bool GlideComponent(uint8_t*) override { return false; }
        Vec3 TargetPosition(uint64_t t) override { return o.actorPos(t); }
        Vec3 MoverF60c() override { return Get<Vec3>(o.f->mover, 0x60c); }
        bool RequestWebLineFire(const st::WebLineFireData& d) override {
            o.lineReq = d;
            o.requested = true;
            return true;
        }
    };

    bool transition(uint64_t prev, uint32_t flags) {
        st::TransitionManager& t = *f->tm;
        const uint8_t* tb = reinterpret_cast<const uint8_t*>(&t);
        st::WebLineFireTm tm{};
        tm.f7d3 = tb[0x7d3];
        tm.f7c4 = Get<uint32_t>(tb, 0x7c4);
        tm.f7d0 = Get<uint32_t>(tb, 0x7d0);
        tm.fb60 = Get<uint32_t>(tb, 0xb60);
        tm.fb6c = Get<uint32_t>(tb, 0xb6c);
        tm.f9c = Get<float>(tb, 0x9c);
        tm.facing = Get<Vec3>(tb, 0x700);
        tm.pos = Get<Vec3>(tb, 0x710);
        tm.stick = Get<Vec3>(tb, 0x760);
        tm.stickAmount = Get<float>(tb, 0x7d4);
        for (int i = 0; i < 3; i++) tm.f784[i] = Get<uint32_t>(tb, 0x784 + 4 * i);
        const st::WebLineFireGlobals glob{f->frame, kWindowRecent, kWindowMin, kYankHold, kAltYank, kAltYank2, 0, 0};
        requested = false;
        TmEnv env(*this);
        const bool r = st::TransitionWebLineFire(tm, prev, flags, glob, env);
        Set<uint32_t>(reinterpret_cast<uint8_t*>(&t), 0xb6c, tm.fb6c);
        return r && lineReq.has_value();
    }

    // ---- HeroStateWebLineFire's processor
    struct ProcEngine final : st::WebLineFireEngine {
        Impl& o;
        explicit ProcEngine(Impl& p) : o(p) {}
        void StateOnEnter() override {}
        void ProcessorBaseOnExit() override {}
        void InitProcessor() override {}
        void BaseEvent() override {}
        void AddEventHandler() override {}
        float TimeInState() override { return o.tis(); }
        float TimeInPhase() override { return o.tis(); }
        float PhaseClock() override { return float(o.f->now); }
        uint32_t Frame() override { return o.f->frame; }
        uint32_t IdOfHandle(uint64_t h) override { return uint32_t(h); }
        uint64_t Resolve(uint32_t id) override { return o.resolve(id); }
        Vec3 ActorPosition(uint64_t a) override { return o.actorPos(a); }
        Vec3 HeroPosition() override { return o.heroPos(); }
        Mat4 HeroMatrix() override { return o.f->hero; }
        bool MoveExists(uint32_t m) override { return o.wam().move(m) != nullptr; }
        uint32_t MoveVariety(uint32_t m) override { return Get<uint32_t>(o.wam().move(m)->variety, 0x14); }
        bool MoveLineFire(uint32_t m, uint8_t* f2c) override {
            const void* obj = Get<const void*>(o.wam().move(m)->def, 0x258);
            if (!o.wam().isA(obj, st::kWamStateWebLineFire)) return false;
            *f2c = static_cast<const uint8_t*>(obj)[0x2c];
            return true;
        }
        void MeleeMoveStart(uint32_t m) override { o.wam().start(m, 5); }
        bool MeleeManager() override { return true; }
        void MeleeMoveEnd() override { o.wam().endMove(); }
        const uint8_t* MeleeConfig() override { return o.wam().meleeConfig(); }
        bool AimVariant() override { return false; }  // [cache+0xb8]: the aim variants are off on the host's hero
        const uint8_t* MotionVariant(const uint8_t*, uint32_t) override { unhosted("the motion aim variants"); }
        const uint8_t* MotionVariant1941180(const uint8_t*, uint32_t) override { unhosted("the motion line variants"); }
        uint8_t* Mover() override { return o.f->mover; }
        Vec3 MoverVelocity() override { return o.f->moverVel; }
        void MoverSetF5c8(float a, float b, float c) override {
            Set<float>(o.f->mover, 0x5c8, a), Set<float>(o.f->mover, 0x5cc, b), Set<float>(o.f->mover, 0x5d0, c);
        }
        void MoverFacing(const Vec3&) override {}  // 0x3509be0(mover +0x5f4, up): the host's mover keeps world up
        void MoverMove(const Vec3& disp, const Vec3& face, bool) override { o.f->hooks->move(disp, face, false); }
        void ActorFlag80(bool) override {}
        void ActorFocus(bool) override {}
        void Cache310() override {}
        void Cache140(bool) override {}
        bool Cache260() override { return false; }
        uint32_t Cache260Count() override { return 0; }
        const uint8_t* LineFireTracker() override { return nullptr; }
        bool AwarenessOn(uint64_t, uint32_t*) override { return false; }
        void AwarenessOff(uint32_t) override {}
        void StrikeTarget(uint64_t, bool) override {}
        bool NextIs(uint64_t next, uint32_t cls) override { return next == kYankBaseNext && cls == kYankBaseClass; }
        // 0x29bd730: the manager component's removal; its vf3 0x1031fd0 stops the ring's lines.
        void ReleaseManager(uint32_t* h) override {
            if (*h == kManagerHandle && o.mgrLive) {
                wl::Reset(o.mgr, o);
                o.mgrLive = false;
                o.purge();
            }
            *h = 0;
        }
        bool TargetDataFlag(uint64_t) override { return false; }
        bool HasGraph() override { return true; }
        void GraphRestart() override { o.g().Restart(0); }
        void GraphTag(uint32_t tag, uint32_t value) override { o.f->anim->tag(tag, value); }
        void GraphRate(float r) override { o.g().SetRate(r, 0); }
        void GraphRequest(uint32_t cls, float blend) override { o.g().Request(cls, blend); }
        float GraphTime() override { return o.g().LayerTime(0); }
        float GraphDuration() override { return o.g().LayerDuration(0); }
        void GraphRootDelta(float out[5]) override {
            out[0] = 0;
            const ag::Instance* c = o.current();
            if (!c) {
                out[1] = out[2] = out[3] = 0, out[4] = 1;
                return;
            }
            const auto r = o.f->anim->frameRoot(*c);
            out[1] = r.q.x, out[2] = r.q.y, out[3] = r.q.z, out[4] = r.q.w;
        }
        float ClipEvent(uint32_t key) override { return o.clipEvent(key); }
        float ClassDuration(uint32_t cls) override { return o.g().Probe(cls).duration; }
        void CurrentClipFlags() override {}
        bool CurrentClipEntry() override { return o.current() != nullptr; }
        float ClassStartTime(uint32_t) override { return 0.0f; }
        bool GraphReady() override { return true; }
        bool GraphHas(uint32_t cls) override { return o.g().CurrentOf(cls) != nullptr; }
        void GraphSetTime(float t) override { o.g().SetLayerTime(0, t); }
        float ClipRange(uint32_t) override { return -1.0f; }
        void GraphMotion(float out[8]) override {
            std::memset(out, 0, 8 * sizeof(float));
            if (const ag::Instance* c = o.current()) {
                const auto r = o.f->anim->frameRoot(*c);
                out[5] = r.t.x, out[6] = r.t.y, out[7] = r.t.z;
            }
        }
        void GraphFace(Vec3*, const uint8_t*) override {}
        uint32_t Stance() override { return o.f->stance(); }
        void StanceSet(uint32_t) override {}
        bool UserState8() override { return false; }
        void FaceReset() override {}
        void FaceToward(float, const Vec3&) override {}
        bool TargetValid(uint32_t id) override { return o.resolve(id) != 0; }
        bool HasCollider() override { return false; }
        const uint8_t* CollEntry(uint32_t) override { unhosted("the ranged target collider's entries"); }
        void CollTouch(uint32_t, float) override {}
        const uint8_t* Manager(uint32_t h) override {
            return h == kManagerHandle && o.mgrLive ? reinterpret_cast<const uint8_t*>(&o.mgr) : nullptr;
        }
        void ManagerStop(uint32_t) override { o.fireNow(); }
        bool LineNear(uint32_t, Vec3*) override { return false; }  // 0x1160700: the near end (unused by the host's packet)
        bool LineFar(uint32_t, Vec3* out) override {
            const uint32_t e = wl::LocationEntityOf(o.mgr.location, o);
            const uint64_t a = o.resolve(e);
            if (!a) return false;
            const Vec3 p = o.actorPos(a);
            *out = {p.x, p.y + o.wam().boundsCenterHeight(a), p.z};
            return true;
        }
        uint32_t LocEntity(uint32_t) override { return wl::LocationEntityOf(o.mgr.location, o); }
        // 0x1161370(loc): side 0 is an attached entity (type 1) with a live entity.
        bool LocAttached(uint32_t) override { return o.mgr.location.side[0].type == 1; }
        bool ManagerSide(uint32_t, uint32_t side) override { return o.managerSide(uint8_t(side)); }
        void LocSetAttached(uint32_t, uint32_t side) override {
            wl::LocationSetAttached(o.mgr.location, 0, uint8_t(side), o);
        }
        // 0x1160ea0(loc, 0): side 0 the entity itself (type 0).
        void LocSetEntityJoint(uint32_t) override { o.mgr.location.side[0].type = 0; }
        void LocSetJoint(uint32_t, uint32_t joint) override { wl::LocationSetJoint(o.mgr.location, joint, 0); }
        void LocNew(uint32_t target) override {
            o.newLoc = {};  // 0x34d2b30 / 0x1160d50
            wl::LocationSetEntity(o.newLoc, target, o);
            o.newLoc.attach = 0;  // 0x1161130(loc, 0)
        }
        uint32_t ManagerAdd() override {
            o.freshManager();
            return kManagerHandle;
        }
        void LocCopyPoint() override {
            const Vec3 p = wl::LocationPoint(o.newLoc, 0, o);
            wl::LocationSetPoint(o.newLoc, p, 2);
        }
        // 0x1032f00(manager, loc): the location's entity becomes the manager's one entity (what a StartWebLineEvent's ParticipantType kGuest1 names, 0x10320a0), the
        // location its template (0x115f9b0).
        void ManagerSetLocation(uint32_t) override {
            o.mgr.entities[0] = wl::LocationEntityOf(o.newLoc, o);
            o.mgr.entity_count = 1;
            wl::CopyLocation(o.mgr.location, o.newLoc, o);
        }
        bool WamTargetActive(uint64_t) override { return false; }  // 0xfdd920: a ped has no sub-locations
        void WebStrikeQuery(uint64_t, uint32_t*) override { unhosted("the WAM web strike query"); }
        bool MoveIsStrike(uint32_t) override { unhosted("the WAM web strike query"); }
        uint32_t FollowMove(uint32_t m) override { return o.wam().nextMove(m); }
        bool SubLocation(uint64_t, uint32_t, uint32_t*) override { return false; }
        bool TargetYankHit(uint64_t, uint32_t) override { return false; }
        uint32_t Sweep(const Vec3& a, const Vec3& b, uint64_t) override { return o.sweep(a, b, 0.4f); }
        bool SweepNormal(uint32_t h, Vec3* n) override {
            auto it = o.sweeps.find(h);
            if (it == o.sweeps.end() || !it->second.first) return false;
            *n = it->second.second;
            return true;
        }
        void HeroLineMessage() override {}
        void TargetLineMessage(uint64_t, uint32_t, const Vec3*) override {}
        bool TargetHitReact(uint64_t) override { return true; }
        // STAND-IN: the line's HitReactGame packet as a GTA twitch on the ped (kind 0xf the line reached it).
        void TargetHitPacket(uint64_t t, uint32_t kind, const Vec3*, const Vec3&, bool) override {
            if (kind != 0xf) return;
            const WorldPed* p = o.wam().pedInfo(t);
            if (!p) return;
            PedHit h{};
            h.entity = p->entity;
            h.knockback = 1;
            o.f->hooks->hit(h);
        }
        bool Platform() override { return false; }
        Vec3 PlatformPoint(const Vec3& p) override { return p; }
        Vec3 PlatformDir(const Vec3&, const Vec3& d) override { return d; }
        Vec3 GroundAdjust(const Vec3&, const Vec3& d) override { return d; }
        void Cushion(const Vec3&, float, Vec3*) override {}
        bool SlopeHold() override { return false; }
        void SlopeSet(const Vec3&) override {}
    };

    void deliverAction(const st::WlfTargetMsg& m) {
        ProcEngine e(*this);
        st::WlfTargetAction(wlf, m, e);
    }

    // ---- HeroStateWebLineFireLocal
    struct LocalEngine final : st::WebLineFireLocalEngine {
        Impl& o;
        explicit LocalEngine(Impl& p) : o(p) {}
        void InitDriver() override {}
        void LocalOnEnter() override {}
        void LocalOnExit() override {}
        void AddEventHandlers() override {}
        void DriverUpdate(uint32_t, float) override {}
        void ResendMessages() override {}
        float TimeInState() override { return o.tis(); }
        float TimeInPhase() override { return o.tis(); }
        float StateDt() override { return o.f->dt; }
        double ActorClock() override { return o.f->now; }
        st::WebLineFireProc* Processor() override { return &o.wlf; }
        const st::WebLineFireProc* ProcessorComponent() override { return &o.wlf; }
        const uint8_t* Manager(uint32_t h) override {
            return h == kManagerHandle && o.mgrLive ? reinterpret_cast<const uint8_t*>(&o.mgr) : nullptr;
        }
        void SendTargetAction(const st::WlfTargetMsg& m) override { o.deliverAction(m); }
        void SendYankReaction(uint32_t kind, uint32_t type) override {
            ProcEngine e(o);
            st::WlfYankReaction(o.wlf, &kind, &type, e);
        }
        uint32_t IdOfHandle(uint64_t h) override { return uint32_t(h); }
        uint64_t HandleOfId(uint32_t id) override { return id; }
        uint32_t IdOf(uint64_t a) override { return idOf(a); }
        uint64_t Resolve(uint32_t id) override { return o.resolve(id); }
        Vec3 ActorPosition(uint64_t a) override { return o.actorPos(a); }
        Vec3 HeroPosition() override { return o.heroPos(); }
        bool ActorAlive(uint64_t a) override {
            const WorldPed* p = o.wam().pedInfo(a);
            return p && !p->dead;
        }
        bool WamTargetBusy(uint64_t a, bool* busy) override {
            if (!o.wam().wamTargetOf(a)) return false;
            *busy = false;
            return true;
        }
        bool ForceZip(uint64_t) override { return false; }
        bool ChaseZipComp() override { return false; }
        bool ChaseZip9() override { return false; }
        bool StrikeTargetReady(uint64_t, float, const float*, bool*, bool*) override { return false; }
        bool StrikeTargetFlag(uint64_t, bool*) override { return false; }
        bool AttackResponse(uint64_t, bool*) override { return false; }
        const uint8_t* MeleeConfig() override { return o.wam().meleeConfig(); }
        double ButtonDownTime(uint32_t h) override { return msm2::input::ButtonDownTime(o.f->input->cache(), h); }
        bool ButtonDownOnly(uint32_t h) override { return o.f->input->down(h, true); }
        bool ButtonHeld(uint32_t h, float minHold, float maxAge, bool ev, bool ih) override {
            return msm2::input::ButtonHeld(o.f->input->cache(), h, minHold, maxAge, ev, ih, o.f->input->now());
        }
        bool ButtonPressed(uint32_t h, float w) override { return o.f->input->pressed(h, w, false, false); }
        void ButtonConsume(uint32_t h) override {
            if (h) o.f->input->consume(h, 0.0f, 0, false);
        }
        uint32_t InputAction8() override { return 0; }
        void QueryInit(uint8_t q[0x90]) override { initQuery(q); }
        bool WamQuery(uint64_t t, uint8_t q[0x90]) override {
            return o.wam().queryTarget(*reinterpret_cast<st::WamAttack*>(q), 1, 2, t, 0x20);
        }
        uint32_t FollowMove(uint32_t m) override { return o.wam().nextMove(m); }
        const uint8_t* Move(uint32_t m) override { return reinterpret_cast<const uint8_t*>(o.wam().move(m)); }
        uint64_t CollTarget(uint32_t type) override { return o.collTarget(type); }
        void Record1(float out[6]) override { o.f->ranged->stickRecord(out); }
        bool TargetValid(uint32_t id) override { return o.resolve(id) != 0; }
        uint64_t TargetFlags(uint32_t) override { return 0; }
        const uint8_t* CollEntry(uint32_t) override { return nullptr; }  // [cache+0x130]: no collider
        void CollBusy(bool) override {}
        uint32_t YankType(uint64_t, uint32_t) override { return 0; }
        uint32_t YankAllowed(uint64_t) override { return 0; }
        void YankDirection(uint64_t, float, int32_t out[4]) override { out[0] = out[1] = out[2] = out[3] = 0; }
        void YankConsume(uint32_t) override {}
        bool HasThrowComponent() override { return false; }
        void HeroMessage(uint32_t, uint8_t) override {}
        void DilationStart(const uint8_t*) override {}  // STAND-IN: no time dilation
        void DilationEnd() override {}
        void DilationRate(float) override {}
        void Cache1a0(uint64_t, bool) override {}
        void Cache260Lock() override {}
        void HeroFlag(float) override {}
        bool InputContextGlobal() override { return false; }
        void InputContext(bool) override {}
        bool InputContextAllows(uint32_t) override { return true; }
        void CameraEnter(bool strikeCam, uint32_t target) override {
            WebStrikeHooks& h = *o.f->hooks;
            if (strikeCam) {
                h.camForceMode(0xb);
                h.camStrikeTarget(target);
            } else {
                h.camForceMode(-1);
            }
            h.camTargetMode(1, 2);
        }
        void CameraExit(bool toFlight, bool strikeCam) override {
            WebStrikeHooks& h = *o.f->hooks;
            h.camTargetMode(1, 2);
            if (toFlight) {
                h.camForceMode(0xb);
                return;
            }
            h.camStrikeRelease();
            h.camClearSlot0();
            h.camClearMode();
            (void)strikeCam;  // 0x10f9020([cache+0x1a0]): no traversal strike tracker on the host
        }
        uint32_t StrikeCameraRequest(uint32_t) override { return 0; }
        void StrikePause(uint32_t) override {}
        void Rumble3553(uint32_t) override {}
        void Rumble58() override {}
        void HeroLock(uint64_t) override {}
        void HeroUnlock() override {}
        void FaceLock() override {}
        void TrackerAttach(uint64_t) override {}
        void JustFrame() override {}
        void CombatStart() override {}
        void CombatEnd() override {}
        bool Cache110Present() override { return false; }
        bool Cache110Find() override { return false; }
        void Cache110Off() override {}
        void Cache110Mark(uint32_t) override {}
        void ReleaseHandle(uint32_t* h) override { *h = 0; }
        bool TmVf260(uint64_t) override { return false; }
        bool TmVf4e0(uint64_t) override { return false; }
        // STAND-IN for the order of the yank and the traversal strike: MSM2's line fire reaches HTM +0x268 by its
        // yank type / kind words (the target's reaction data: a ped has none, YankType 0), the host asks the yank
        // first whenever the strike would start.
        bool yank(uint64_t t) {
            const WorldPed* p = t ? o.wam().pedInfo(t) : nullptr;
            // OURS: no yank of a dead ped (it died after the pick: World::carryable declines it, which left MSM2's kick throw for a ped that is gone).
            if (!p || p->dead || !o.f->hooks->yank(p->entity, p->m, o.yankHeld)) return false;
            o.yankReq = true;
            return true;
        }
        // OURS: no strike at a dead ped. The plugin's one-hit rule makes the line's packet the final blow when no yank follows (WebStrikeHooks::hit) and the bot host
        // gives a dead ped back to GTA at once (HostEnemies::frame), so the strike's melee move would lose its guest; MSM2's line packet never kills.
        bool TmVf4f0(uint64_t t) override {
            if (yank(t)) return true;
            if (!ActorAlive(t)) return false;
            TsfTm e(o);
            const st::TraversalStrikeIds ids{0, 0};
            return st::TransitionTraversalStrike(t, ids, e);
        }
        // The yank asked for by a hold (the Local's mode 1). When the hooks decline it (the hero too high for the swing), the hold is the strike (OURS: the Local takes the strike only
        // in its mode 3, a press let go early; here the hold already made it mode 1, and the lines went out with nothing after them).
        bool TmVf268(uint64_t t, uint32_t, uint8_t, bool, uint32_t) override {
            if (yank(t)) return true;
            return o.yankHeld && TmVf4e8(t);
        }
        bool TmVf168(const uint8_t q[0x90]) override { return o.melee(q); }
        bool TmVf1a0() override { return false; }
        // HTM +0x4e8 0x11225d0 (the web strike pick's ground strike): the picker's query (2, 3, target, 0x20), then HTM +0x198 0x110a0c0 on it: HeroStateWebRushToMelee, or
        // its follow move at once within the intro's reach. The query the global 0x99ea230 holds for this target (0x14748d0; bot code writes it, 0x8451b0) is none here.
        bool TmVf4e8(uint64_t t) override {
            if (!ActorAlive(t)) return false;  // OURS, as TM +0x4f0's
            st::WamAttack q;
            o.wam().queryTarget(q, 2, 3, t, 0x20);
            TsfTm e(o);
            const st::TraversalStrikeIds ids{0, 0};
            return st::TransitionWebRushToMelee(reinterpret_cast<const uint8_t*>(&q), ids, e);
        }
        bool TmVf2f8(uint32_t, const uint32_t*) override { return false; }
        bool TmVfC8() override { return false; }
        bool TmVfF8() override { return false; }
        bool ModeB() override { return false; }
        bool GraphLayerEnded() override {
            const ag::Instance* c = o.current();
            return !c || o.g().LayerTime(0) >= o.g().LayerDuration(0);
        }
        bool GraphClipDone(float dt) override {
            return o.g().LayerTime(0) + dt >= o.g().LayerDuration(0);
        }
        float GraphTime() override { return o.g().LayerTime(0); }
        float GraphDuration() override { return o.g().LayerDuration(0); }
        // 0x11a0de0(this, &w, -1, 0): the clip's transition window (0x119fb80 in the air, 0x11a0420 on the ground).
        bool AnimTransition(const st::TransitionWindow& w) override {
            if (!o.f->hooks->animTransition(w)) return false;
            o.windowReq = true;
            return true;
        }
    };

    static void initQuery(uint8_t q[0x90]) {  // 0xfc5590 (HostWam::query's)
        std::memset(q, 0, 0x90);
        Set<float>(q, 4, -1.0f);
        Set<uint32_t>(q, 8, 0xe819c15e);
    }
    bool melee(const uint8_t q[0x90]) {
        flightReq.reset();
        if (!f->hooks->meleeTransition(*reinterpret_cast<const st::WamAttack*>(q))) return false;
        if (!flightReq) meleeReq = true;  // TM +0x198 requested HeroStateWebRushToMelee instead
        return true;
    }

    // ---- HTM +0x4f0 / +0x4f8
    struct TsfTm final : st::TraversalStrikeTmEnv {
        Impl& o;
        explicit TsfTm(Impl& p) : o(p) {}
        void QueryInit(uint8_t q[0x90]) override { initQuery(q); }
        bool WamQuery(uint8_t q[0x90], uint64_t t) override {
            return o.wam().queryTarget(*reinterpret_cast<st::WamAttack*>(q), 1, 2, t, 0x20);
        }
        uint64_t TargetHandle(uint32_t id) override { return id; }
        uint32_t ActorId(uint64_t a) override { return idOf(a); }
        const uint8_t* HeroComp(uint32_t cls) override {
            if (cls == kLineFireClass && o.phase == Phase::LineFire) return reinterpret_cast<const uint8_t*>(&o.wlf);
            return nullptr;
        }
        const uint8_t* ActorComp(uint64_t, uint32_t) override { return nullptr; }  // TargetData: none on a ped
        bool RequestState(uint32_t cls, const uint8_t* d) override {
            if (cls != st::kTraversalStrikeFlight && cls != st::kWebRushToMelee)
                unhosted("a state other than HeroStateTraversalStrikeFlight / HeroStateWebRushToMelee");
            st::WebRushData r;
            std::memcpy(r.bytes, d, sizeof r.bytes);
            o.flightReq = r;
            o.flightRush = cls == st::kWebRushToMelee;
            return true;
        }
        uint32_t TmF7c0() override { return uint32_t(o.f->tm->f7c0); }
        Vec3 HeroPosition() override { return o.heroPos(); }
        bool MoveExists(uint32_t m) override { return o.wam().move(m) != nullptr; }
        int32_t MoveTargetCount(uint32_t m) override { return o.wam().move(m)->targetCount; }
        uint32_t MoveTarget0(uint32_t m) override { return o.wam().move(m)->targets[0]; }
        uint64_t Resolve(uint32_t id) override { return o.resolve(id); }
        const uint8_t* Coll140(uint32_t) override { return nullptr; }
        bool Coll140Flag(const uint8_t*) override { return false; }
        // 0x10d2f20: the ranged collider's entry; STAND-IN: +0xb5 set for a live ped (the strike may hand it over).
        const uint8_t* CollEntry(uint32_t id) override {
            static const auto live = [] {
                std::array<uint8_t, 0x100> b{};
                b[0xb5] = 1;
                return b;
            }();
            return o.resolve(id) ? live.data() : nullptr;
        }
        bool TmVf168(const uint8_t q[0x90]) override { return o.melee(q); }
        const uint8_t* MoveWamData(uint32_t m, uint32_t type) override {
            const void* obj = Get<const void*>(o.wam().move(m)->def, 0x258);
            return o.wam().isA(obj, type) ? static_cast<const uint8_t*>(obj) : nullptr;
        }
        uint32_t FollowMove(uint32_t m) override { return o.wam().nextMove(m); }
        float Mover6dc() override { return Get<float>(o.f->mover, 0x6dc); }
        Vec3 ActorPosition(uint64_t a) override { return o.actorPos(a); }
        Vec3 TmHeroPosition() override { return o.heroPos(); }  // TM +0x710: the hero's position this frame
        bool TmVf4f8(uint32_t follow, const Vec3& aim, float range) override {
            return st::TransitionStrikeMelee(follow, aim, range, *this);
        }
        bool Cache1c0() override { return false; }
    };

    // ---- HeroStateTraversalStrikeFlight and its Local
    struct FlightEngine final : st::TraversalStrikeEngine {
        Impl& o;
        explicit FlightEngine(Impl& p) : o(p) {}
        void StateOnEnter() override {}
        void ProcessorBaseOnExit() override {}
        void LocalOnEnter() override {}
        void LocalOnExit() override {}
        void SetProcFlags(uint32_t) override {}
        // 0x29ba030: batch 0 of the class's parent on this instance (the TSF's: the rush's motion batch A and the rush
        // Local's batch); the rush's parents' batches (HeroStateBase / HeroStateBaseLocal) are the host's frame.
        void DriverUpdate(uint32_t cls, float dt) override {
            if (cls == st::kTraversalStrikeFlight) st::RushBatchAOne(o.tsf, dt, *this, true);
            else if (cls == st::kTraversalStrikeFlightLocal) st::RushLocalBatch(o.tsfl, dt, *this, true);
        }
        float TimeInState() override { return o.tis(); }
        float TimeInPhase() override { return o.tis(); }
        float StateDt() override { return o.f->dt; }
        uint32_t Base1c() override { return 0; }
        float TimeScale() override { return 1.0f; }
        uint8_t BaseFlags25() override { return 1; }
        st::WebRushProc* Processor() override { return &o.tsf; }
        bool NextIs(uint32_t) override { return false; }
        bool HasNext() override { return true; }
        uint64_t ResolveHandle(uint64_t h) override { return o.resolve(uint32_t(h)); }
        uint32_t IdOfHandle(uint64_t h) override { return uint32_t(h); }
        uint32_t ActorId(uint64_t a) override { return idOf(a); }
        Vec3 HeroPosition() override { return o.heroPos(); }
        Vec3 ActorPosition(uint64_t a) override { return o.actorPos(a); }
        const uint8_t* HeroXform() override { return nullptr; }
        const uint8_t* ActorXform(uint64_t a) override { return o.actorXform(a); }
        bool MoveExists(uint32_t m) override { return o.wam().move(m) != nullptr; }
        uint32_t MoveFlags(uint32_t m) override { return Get<uint32_t>(reinterpret_cast<const uint8_t*>(o.wam().move(m)), 0xd0); }
        uint32_t MoveVariety(uint32_t m) override { return Get<uint32_t>(o.wam().move(m)->variety, 0x14); }
        const uint8_t* MoveWamData(uint32_t m, uint32_t type) override {
            const void* obj = Get<const void*>(o.wam().move(m)->def, 0x258);
            return o.wam().isA(obj, type) ? static_cast<const uint8_t*>(obj) : nullptr;
        }
        uint32_t FollowMove(uint32_t m) override { return o.wam().nextMove(m); }
        void MoveFbd600(uint32_t) override {}
        const uint8_t* MeleeConfig() override { return o.wam().meleeConfig(); }
        void MeleeMoveStart(uint32_t m) override { o.wam().start(m, 5); }
        bool MeleeManager() override { return true; }
        void MeleeMoveEnd() override { o.wam().endMove(); }
        uint8_t* HeroEvent(uint32_t) override { return o.scratch(); }
        uint8_t* TargetEvent(uint32_t, uint32_t) override { return o.scratch(); }
        void EventVec(uint8_t* field, const Vec3& v) override { std::memcpy(field, &v, 12); }
        void StrikeDamage(const uint8_t*, uint32_t, uint32_t) override {}
        uint8_t* StrikeImpulse(uint32_t, const Vec3&) override { return nullptr; }
        void StrikeDamageEnd() override {}
        void StrikeEnd(const uint8_t*, uint32_t) override {}
        const uint8_t* ActorComp(uint64_t a, uint32_t cls) override {
            if (cls == 0xb2173d0) return o.wam().wamTargetOf(a);  // the WAMTarget (the anchor's sub-locations)
            return nullptr;
        }
        const uint8_t* HeroComp(uint32_t) override { return nullptr; }
        uint8_t* HeroCompMut(uint32_t) override { return nullptr; }
        void Combat228Start(uint32_t, uint32_t) override {}
        void Combat228End() override {}
        void Cache1f0Flag(uint32_t) override {}
        void AdjustDir(uint64_t, Vec3*, uint32_t) override {}
        bool Cache1f0() override { return false; }
        void Cache1f0Dist(float) override {}
        // The hero's rope manager: the line fire's stopped lines (released with keep, 0xab25e0) are the flight's until
        // its StopWebLineEvent time.
        void Cache2e8Begin(uint32_t* a, uint32_t* b) override { o.f->ropes->TakeDelayed(a, b); }
        bool Cache2e8() override { return true; }
        void Cache2e8End(uint32_t* h) override { o.f->ropes->Release(h, false, false); }
        void Cache230(uint32_t) override {}
        uint8_t* Mover() override { return o.f->mover; }
        void ActorSet3520520(float) override {}
        void Actor351fd90() override {}
        void ActorFbb030(uint32_t) override {}
        void Comp1013280(const uint8_t*) override {}
        void Cache160(uint8_t) override {}
        bool Cache160Exists() override { return false; }
        uint32_t CacheA8Lock(uint32_t) override { return 0; }
        bool CacheA8() override { return false; }
        void CacheA8Unlock(uint32_t) override {}
        void CacheF0End() override {}
        bool Cache1a0() override { return false; }
        void Cache1a0Target(uint64_t) override {}
        uint8_t Cache1a0Byte() override { return 0; }
        void Cache1a0End() override {}
        void GraphTag(uint32_t tag, uint32_t v) override { o.f->anim->tag(tag, v); }
        void GraphRequest(uint32_t cls, float blend) override { o.g().Request(cls, blend); }
        float ClipEvent(uint32_t key) override { return o.clipEvent(key); }
        float GraphDuration() override { return o.g().LayerDuration(0); }
        float GraphTime() override { return o.g().LayerTime(0); }
        void GraphRate(float r) override { o.g().SetRate(r, 0); }
        int FollowSync(uint32_t cls, Vec3* out) override {
            const ag::Instance& in = o.g().Probe(cls);
            const Mat4 m = o.f->anim->instancePose(in, 0.0f).Joint(kSyncJoint);
            *out = {m.r[3].x, m.r[3].y, m.r[3].z};
            return 2;
        }
        uint32_t PlatformId(const uint8_t*) override { return 0; }
        Vec3 StrikePoint(const uint8_t*) override { unhosted("TimedTraversalStrikeTarget"); }
        bool AnchorBone(const uint8_t*, uint64_t, uint32_t, Vec3*) override { return false; }
        bool AnchorAdds(const uint8_t*) override { return false; }
        Vec3 AnchorOffset(const uint8_t*) override { return {0, 0, 0}; }
        bool OnPlatform(uint64_t) override { return false; }
        Vec3 PlatformPoint(const uint8_t*, const Vec3& p) override { return p; }
        Vec3 PlatformVector(const uint8_t*, const Vec3&, const Vec3& v) override { return v; }
        uint8_t* Handle(uint32_t) override { return nullptr; }
        Vec3 HandlePoint(uint8_t*, const Vec3& p) override { return p; }
        const uint8_t* HeroPlatform() override { return nullptr; }
        Vec3 MoverVelocity(const uint8_t*) override { return o.f->moverVel; }
        void SweepFilterHero() override {}
        void SweepFilterTarget(uint64_t) override {}
        uint32_t IssueSweep(const Vec3& a, const Vec3& b, float r, uint32_t) override { return o.sweep(a, b, r); }
        void SweepFilterEnd() override {}
        void LockTarget(uint64_t) override {}
        void Unlock() override {}
        bool InputAllows(uint32_t) override { return true; }
        bool Cache1c0() override { return false; }
        bool Global99e7880() override { return false; }
        bool Global99e7881() override { return false; }
        bool Fn108ac00() override { return false; }
        void HeroPush(const uint8_t*, uint64_t, const Vec3&) override {}
        void DilationEnd() override {}
        void CameraExit() override {  // TSF Local OnExit 0x13c3c10: 0xf7bfc0(+0x3a8, 1), 0xf79850(+0xfa0)
            o.f->hooks->camClearMode();
            o.f->hooks->camStrikeRelease();
        }
        // 0x1060870(c, 1, 1, 0), then 0x105c660(c, -1) (the camera's reset blend; not hosted: the host camera keeps
        // its blend).
        void CameraRelease() override { o.f->hooks->camFollower(true, true); }
        void Focus9d8() override {}
        void Cache110End() override {}
        void Cache250End() override {}
        void Rumble300() override {}
        bool TmVf6f8(uint32_t, uint32_t) override { return false; }
        bool TmVf700() override { return false; }
        bool TmVf668() override { return false; }
        bool TmVfC8() override { return false; }
        bool TmVf140(uint64_t) override { return false; }
        bool TmVf788(uint64_t) override { return false; }
        bool TmVfF8() override { return false; }
        bool TmVf4f8(uint32_t follow, const Vec3& aim, float range) override {
            TsfTm e(o);
            return st::TransitionStrikeMelee(follow, aim, range, e);
        }
        void FallRequestCtor() override {}
        bool TmVfB0() override {
            o.fallReq = true;
            return true;
        }
        bool TmVf68() override {
            o.fallReq = true;
            return true;
        }
        // ---- HeroStateWebRushToMelee's own
        const uint8_t* CollResult(const uint32_t* h) override {
            const auto it = o.sweepRes.find(*h);
            return it == o.sweepRes.end() ? nullptr : it->second.rec;
        }
        Vec3 CollHitPosition(const uint8_t* r) override { return reinterpret_cast<const SweepRes*>(r)->pos; }
        // 0x2c82a80(0xc0b28b0): the game clock's frame rate; the host's is this frame's.
        float FrameRate() override { return 1.0f / o.f->dt; }
        float G99e8088() override { return 0.1f; }   // .data 0x99e8088 as the exe ships it
        float G99e808c() override { return 50.0f; }  // .data 0x99e808c
        void MoverMove(const Vec3& d, const Vec3& face) override { o.f->hooks->move(d, face, true); }
        uint8_t* MoverPlatform() override { return nullptr; }  // the host's hero stands on no MSM2 platform
        Vec3 MoverVf78() override { unhosted("a mover platform"); }
        Vec3 PlatformPointVf68(uint8_t*, const Vec3&) override { unhosted("a mover platform"); }
        // The hero's TargetSpaceChecker (HeroComp 0xae97840 is null on the host): never reached.
        const uint8_t* SpaceEntry(const uint8_t*, uint32_t) override { unhosted("TargetSpaceChecker"); }
        void SpaceMark(const uint8_t*, uint32_t) override { unhosted("TargetSpaceChecker"); }
        void F0Clear() override {}  // [cache+0xf0] the combat camera's warning: the host camera is GTA's
        void F0Begin() override {}
        void F0Point(const Vec3&) override {}
        bool G99e8080() override { return true; }  // .data 0x99e8080 = 1
        // The rush camera: cm +0x80 = 1, +0x84 = 2, 0x1060870(cm, 0, 1, 0); the "Web Rush Fly" shake is not hosted.
        void RushCamera() override {
            o.f->hooks->camTargetMode(1, 2);
            o.f->hooks->camFollower(false, true);
        }
        const st::WebRushProc* TsfProcessor() override { return o.rush ? nullptr : &o.tsf; }
        void StrikeCameraMode() override { o.f->hooks->camForceMode(0xb); }
        void StrikeCameraTarget(uint32_t id) override { o.f->hooks->camStrikeTarget(id); }
        void StrikeShake() override {}  // the "Traversal Strike" shake (HeroCameraConfig +0x200) is not hosted
        void StrikeTimer(float t) override { o.f->hooks->camStrikeTimer(t); }
        uint32_t MoveDef34(uint32_t m) override { return Get<uint32_t>(o.wam().move(m)->def, 0x34); }
        void Rumble300Start(uint32_t, uint32_t) override {}
        bool Cache110Obj() override { return false; }
        void Cache110ObjTarget(uint32_t) override {}
        void Cache250Start(const uint8_t*) override {}
        bool CameraFovActive() override { return false; }
        void CameraFov(float) override {}
        bool ButtonPressed(uint32_t h, float w) override { return o.f->input->pressed(h, w, false, false); }
        bool ButtonHeld(uint32_t h, float minHold, float maxAge, bool ev, bool ih) override {
            return msm2::input::ButtonHeld(o.f->input->cache(), h, minHold, maxAge, ev, ih, o.f->input->now());
        }
    };
    uint8_t* scratch() {
        std::memset(msg, 0, sizeof msg);
        return msg;
    }

};

HostWebStrike::HostWebStrike() : m_(std::make_unique<Impl>()) {}
HostWebStrike::~HostWebStrike() = default;

void HostWebStrike::reset() {
    Impl& m = *m_;
    if (m.f) {
        wl::Reset(m.mgr, m);
        m.purge();
    }
    m.phase = Impl::Phase::None;
    m.mgrLive = false;
    m.lineReq.reset();
    m.flightReq.reset();
}

bool HostWebStrike::transition(const WebStrikeFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    m.lineReq.reset();
    return m.transition(0, 1);
}

void HostWebStrike::enter(const WebStrikeFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    if (!m.lineReq) throw std::logic_error("HostWebStrike: entered without its request");
    m.phase = Impl::Phase::LineFire;
    m.enterTime = f.now;
    m.meleeReq = m.fallReq = false;
    m.yankHeld = false;
    m.flightReq.reset();
    std::memset(&m.wlf, 0, sizeof m.wlf);
    std::memset(&m.wlfl, 0, sizeof m.wlfl);
    Impl::ProcEngine pe(m);
    Impl::LocalEngine le(m);
    const st::WlfGlobals g{kWlfF8078, kWlfF807c, kWlfF190c};
    st::WlfInitProcessor(m.wlf, pe);
    st::WlflInitDriver(m.wlfl, le);
    st::WlfOnEnter(m.wlf, *m.lineReq, g, pe);
    st::WlflOnEnter(m.wlfl, *m.lineReq, le);
}

HostWebStrike::Next HostWebStrike::check(const WebStrikeFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    m.meleeReq = m.fallReq = m.windowReq = m.yankReq = false;
    if (m.phase == Impl::Phase::LineFire) {
        Impl::LocalEngine le(m);
        const st::WebLineFireLocalGlobals g{kDirYank, kStrikeCamera, kPullTime, kYankHold, f.frame, kRetargetOn};
        m.yankHeld = m.yankHeld || msm2::input::ButtonHeld(f.input->cache(), kWebYankBot, kYankHold, -1.0f, true, true, f.input->now());
        m.flightReq.reset();
        if (!st::WlflCheckTransitions(m.wlfl, g, le)) return Next::None;
        if (m.meleeReq) return Next::Melee;
        if (m.windowReq) return Next::Window;
        if (m.yankReq) return Next::Yank;
        if (!m.flightReq) unhosted("a HeroStateWebLineFireLocal exit other than the flight, the melee move and its window");
        // The line fire's OnExit (to the flight or the rush), then its OnEnter.
        Impl::ProcEngine pe(m);
        m.rush = m.flightRush;
        st::WlflOnExit(m.wlfl, m.rush ? st::kWebRushToMeleeLocal : st::kTraversalStrikeFlightLocal, le);
        st::WlfOnExit(m.wlf, m.rush ? st::kWebRushToMelee : st::kTraversalStrikeFlight, pe);
        m.phase = Impl::Phase::Flight;
        m.enterTime = f.now;
        std::memset(&m.tsf, 0, sizeof m.tsf);
        std::memset(&m.tsfl, 0, sizeof m.tsfl);
        for (auto& s : m.tsf.sweeps) s.fwd = s.back = 0xffff;  // 0x12900a0's +0x1ea / +0x1ee
        Impl::FlightEngine fe(m);
        if (m.rush) st::RushEnter(m.tsf, *m.flightReq, fe);
        else st::TsfOnEnter(m.tsf, *m.flightReq, fe);
        st::TsflOnEnter(m.tsfl, *m.flightReq, fe);  // 0x1294780 for both
        return Next::None;
    }
    if (m.phase == Impl::Phase::Flight) {
        Impl::FlightEngine fe(m);
        if (!(m.rush ? st::RushLocalCheckTransitions(m.tsfl, fe) : st::TsflCheckTransitions(m.tsfl, fe))) return Next::None;
        if (m.meleeReq) return Next::Melee;
        if (m.fallReq) return Next::Fall;
        unhosted("a HeroStateTraversalStrikeFlightLocal / HeroStateWebRushToMeleeLocal exit other than the melee move and the fall");
    }
    throw std::logic_error("HostWebStrike: check() without a state");
}

void HostWebStrike::step(const WebStrikeFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    if (m.phase == Impl::Phase::LineFire) {
        Impl::LocalEngine le(m);
        Impl::ProcEngine pe(m);
        const st::WebLineFireLocalGlobals g{kDirYank, kStrikeCamera, kPullTime, kYankHold, f.frame, kRetargetOn};
        const st::WlfGlobals pg{kWlfF8078, kWlfF807c, kWlfF190c};
        st::WlflBatchA(m.wlfl, f.dt, g, le);
        st::WlfUpdate(m.wlf, f.dt, pg, pe);
        st::WlflBatchB(m.wlfl, f.dt, g, le);
        return;
    }
    if (m.phase == Impl::Phase::Flight) {
        Impl::FlightEngine fe(m);
        if (m.rush) {
            st::RushBatchAOne(m.tsf, f.dt, fe, false);
            st::RushLocalBatch(m.tsfl, f.dt, fe, false);
            st::RushBatchBOne(m.tsf, f.dt, fe);
        } else {
            st::TsfBatchA(m.tsf, f.dt, fe);
            st::TsflBatch(m.tsfl, f.dt, fe);
            st::TsfBatchB(m.tsf, f.dt, fe);
        }
        return;
    }
    throw std::logic_error("HostWebStrike: step() without a state");
}

void HostWebStrike::exit(const WebStrikeFrame& f, bool intoYankBase) {
    Impl& m = *m_;
    m.f = &f;
    if (m.phase == Impl::Phase::LineFire) {
        Impl::LocalEngine le(m);
        Impl::ProcEngine pe(m);
        // The next state is one of the host's. A melee, the kick throw (HeroStateSyncedThrow is no yank base), a fall, a ground state: none of the classes the
        // exits ask about (NextIs), so the manager goes and its lines stop. The web throw of a ped is a HeroStateWebYankBase: the manager and its lines stay.
        const uint32_t next = intoYankBase ? kYankBaseNext : kHostedNext;
        st::WlflOnExit(m.wlfl, next, le);
        st::WlfOnExit(m.wlf, next, pe);
    } else if (m.phase == Impl::Phase::Flight) {
        Impl::FlightEngine fe(m);
        if (m.rush) {
            st::RushLocalOnExit(m.tsfl, fe);
            st::RushExit(m.tsf, fe);
        } else {
            st::TsflOnExit(m.tsfl, fe);
            st::TsfOnExit(m.tsf, fe);
        }
    }
    m.phase = Impl::Phase::None;
}

void HostWebStrike::linesEnd(const WebStrikeFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    if (!m.mgrLive) return;
    wl::Reset(m.mgr, m);
    m.purge();
    m.mgrLive = false;
}

bool HostWebStrike::rushTransition(const st::WamAttack& q) {
    Impl& m = *m_;
    Impl::TsfTm e(m);
    const st::TraversalStrikeIds ids{0, 0};
    return st::TransitionWebRushToMelee(reinterpret_cast<const uint8_t*>(&q), ids, e);
}

void HostWebStrike::clipEvent(const WebStrikeFrame& f, const ag::ClipEvent& ev) {
    Impl& m = *m_;
    m.f = &f;
    if (!m.mgrLive) return;
    const wl::WebLineEvent e = Impl::lineEvent(ev);
    if (ev.type == kStartWebLine) wl::StartWebLine(m.mgr, e, m);
    else if (ev.type == kStopWebLine) wl::StopWebLine(m.mgr, e, m);
    m.purge();
}

void HostWebStrike::startLine(const WebStrikeFrame& f, uint32_t hand) {
    Impl& m = *m_;
    m.f = &f;
    if (!m.mgrLive) return;
    wl::WebLineEvent e{};
    e.hand = hand;
    wl::StartWebLine(m.mgr, e, m);
    m.purge();
}

void HostWebStrike::lineBatch(const WebStrikeFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    std::vector<wl::WebShooterLine*> v = m.Lines();
    wl::UpdateBatch(v.data(), int32_t(v.size()), f.dt, m);
    m.purge();
}

bool HostWebStrike::active() const { return m_->phase != Impl::Phase::None; }
bool HostWebStrike::flight() const { return m_->phase == Impl::Phase::Flight; }
const char* HostWebStrike::stateName() const {
    if (m_->phase != Impl::Phase::Flight) return "web_line_fire";
    return m_->rush ? "web_rush_to_melee" : "traversal_strike_flight";
}

}  // namespace msm2host
