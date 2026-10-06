// HeroStateWallRunRangedEntry on the host: its transition, processor and driver calls over the wall run host, the
// world's sweeps and the hero graph.
#include "coll_answer.h"
#include "wallrun_rangedentry.h"

#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "camera.h"
#include "coords.h"
#include "msm2/anim_warp.h"
#include "msm2/animgraph.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "traversal.h"
#include "wallprobe.h"
#include "webropes.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace wr = msm2::wallrun;

namespace {

constexpr uint32_t kStartWebLine = 0xc2b52c3b, kStopWebLine = 0x430d2232;

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("wall run ranged entry: ") + what + " is not reached on the host");
}

}  // namespace

struct HostWallRunRangedEntry::Impl final : wr::WallRunLedgeTransitionCalls,
                                            wr::WallRunRangedEntryCalls,
                                            wr::WallRunRangedEntryLocalCalls {
    SwingAnim& anim;
    ag::Graph& graph;
    World& world;
    const WallRunTuning& t;
    WallRunCornerHost* h = nullptr;
    alignas(16) wr::WallRunRangedEntryLocal d{};
    alignas(16) wr::WallRunRangedEntry p{};
    wr::WallRunRangedEntryData req{};
    std::optional<wr::WallRunReentry> reentry;
    std::vector<coll::Hit> hits;  // the transition's sweep hits by id - 1
    bool requested = false;
    bool on = false;
    // OnEnter's callbacks 0x1347190 / 0x13471c0 see the graph advances after OnEnter, so the events of the entry
    // frame's advance are not delivered.
    bool events = false, eventsLive = false;

    // 0x28c7f70's graph reads on the host graph's layer 0.
    struct WarpW final : msm2::anim::WarpWorld {
        Impl& m;
        msm2::anim::ClipClock clock{};
        explicit WarpW(Impl& i) : m(i) {}
        Mat4 ActorMatrix() override { return m.f().hero; }
        Mat4 ActorTransform() override { return m.f().hero; }
        float Dt() override { return m.f().dt; }
        const msm2::anim::ClipClock* Clip() override {
            const ag::Instance* c = m.graph.Current(0);
            if (!c) return nullptr;
            clock = {c->prevPhase, c->phase, c->duration};
            return &clock;
        }
        bool RootHold() override { return false; }  // STAND-IN: graph +0x48 bit 1 is not in the graph port
        msm2::Quat ClipRoot(float t0, float t1) override { return ClipMotion(t0, t1).q; }
        msm2::Quat RootToEnd() override { unreachable("0x28ccbe0 without the graph +0x48 hold"); }
        msm2::Quat FrameRoot() override { return m.anim.frameRoot(m.clip()).q; }
        msm2::Vec3 ActorScale() override { return {1.0f, 1.0f, 1.0f}; }  // the hero has no MSM2 transform scale
        // The translation in the root's frame at t0, as 0x28cbe50 gives it.
        msm2::launch::RootDelta ClipMotion(float t0, float t1) override {
            const ag::Instance* c = m.graph.Current(0);
            if (!c) return {{0, 0, 0, 1}, {0, 0, 0}};
            const ag::Graph::RootPose r = m.anim.rootMotion(*c, t0, t1);
            return {r.q, msm2::RotateInverse(r.t, m.anim.rootMotion(*c, 0.0f, t0).q)};
        }
        msm2::launch::RootDelta MotionToEnd() override { unreachable("0x28ccbe0 without the graph +0x48 hold"); }
        msm2::launch::RootDelta FrameMotion() override {
            const ag::Graph::RootPose r = m.anim.frameRoot(m.clip());
            return {r.q, r.t};
        }
        msm2::Quat ClipPose() override { return m.anim.rootMotion(m.clip(), 0.0f, m.clip().Time()).q; }
    } warp{*this};

    Impl(SwingAnim& a, World& w, const WallRunTuning& tuning) : anim(a), graph(a.heroGraph()), world(w), t(tuning) {}

    const WallRunFrame& f() { return h->Frame(); }
    const ag::Instance& clip() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("wall run ranged entry: layer 0 is empty");
        return *c;
    }

    // WallRunLedgeTransitionCalls
    bool Blocked() override { return (f().tm->f7c0 >> 22) & 1; }
    Vec3 Hero() override { return f().tm->pos; }
    // The world's sweeps leave out the hero, as the query 0x2bcdee0(3) with the actor excluded.
    int Sweep(const Vec3& from, const Vec3& to, float radius) override {
        coll::Hit hit;
        if (!coll::sweep(world, from, to, radius, coll::presetMask(3), hit)) return 0;
        hits.push_back(hit);
        return int(hits.size());
    }
    uint8_t HitFlags(int hit) override {
        return uint8_t(hits[hit - 1].flags);
    }
    uint32_t LedgeHandle(uint64_t) override { return 0; }  // the host's walls are not entities
    uint64_t WallRef(uint32_t handle) override { return handle; }
    // Entity space is world space for the host's walls.
    Vec3 ToEntityPoint(const Vec3& v, uint32_t) override { return v; }
    Vec3 ToEntity(const Vec3& v, uint32_t) override { return v; }
    bool TmF7d0Bit12() override { return (f().tm->f7d0 >> 12) & 1; }
    bool RequestWallRun(const wr::WallRunReentry& q) override {
        reentry = q;
        return true;
    }
    void WallRunTaken() override {}
    bool Request(const wr::WallRunRangedEntryData& q) override {
        req = q;
        requested = true;
        return true;
    }

    // Both sides
    uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }

    // WallRunRangedEntryCalls
    bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
    void MoverFlagsSet() override { wallRunMoverFlags(f(), true); }
    void MoverFlagsClear() override { wallRunMoverFlags(f(), false); }
    void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach on the host
    void MoverWallDetach() override {}
    void BaseExit() override {}
    bool ClipLength(uint32_t a, float* length) override {
        if (!graph.data().classes.count(a)) return false;
        *length = graph.Probe(a).duration;
        return true;
    }
    float ConfigRange(uint32_t a, uint32_t hash) override {
        const auto e = graph.FirstEvent(graph.Probe(a), hash);
        return e ? e->time : -1.0f;
    }
    void AnimRequest(uint32_t a) override { graph.Request(a, -1.0f); }
    void AnimRate(float rate) override { graph.SetRate(rate, 0); }
    void RegisterEvents() override { events = true; }
    void deliverEvents() {
        for (const ag::Graph::Event& e : anim.events()) {
            if (e.ev->type == kStartWebLine) wr::RangedEntryLineEvent(p, WebLineHandOf(*e.ev));
            if (e.ev->type == kStopWebLine) wr::RangedEntryLineEventEnd(p);
        }
    }
    Vec3 ActorPosition() override { return row(f().hero, 3); }
    float LayerTime() override { return graph.LayerTime(0); }
    // Graph +0xa0 bit 0 is set while layer 0 plays; +0xa8 bit 0 once its clip is at its end.
    bool GraphA0Bit() override { return true; }
    bool GraphA8Bit() override { return graph.NearEnd(0.0f, 0); }
    bool Warp(const msm2::anim::WarpRequest& r, Vec3* disp, Vec3* facing) override {
        return msm2::anim::RequestWarp(r, disp, facing, nullptr, warp);
    }
    // 0x28cbd60 out +0x14 and graph +0x5c4: the clip's root translation from its start.
    Vec3 LayerRoot(float t0, float t1) override { return anim.rootMotion(clip(), t0, t1).t; }
    Vec3 LayerRootPosition() override { return anim.rootMotion(clip(), 0.0f, clip().Time()).t; }
    Vec3 FrameRootTranslation() override { return anim.frameRoot(clip()).t; }
    void Move(const Vec3& disp, const Vec3& facing, bool) override { h->MoverMove(disp, facing); }
    bool WebLines() override { return true; }
    void StartLine(uint32_t* line, int hand) override { f().webs->acquire(line, 3, hand, 0, 0, 0); }
    void AimLine(uint32_t line, uint32_t entity, const Vec3& point) override { f().webs->farEntity(line, entity, point, false); }
    void ReleaseLine(uint32_t* line) override { f().webs->release(line, false, false); }

    // WallRunRangedEntryLocalCalls
    void CameraEnter() override { f().heroCamera->targetMode(1, 2); }
    bool TryWallRun(uint32_t flags) override { return h->WallRunFrom(flags); }
    bool TryFall() override { return h->Host().fall({0.0f, 0.0f, 0.0f}); }
    void BaseLocalExit() override {}
    void CameraExit() override { f().heroCamera->clearMode(1); }
    void HunterExit() override { h->Hunter().setWanted({0.0f, 0.0f, 0.0f}); }
    void WallInfo(const Vec3& n, const Vec3& up) override { h->Host().trackerWallInfo(n, up, nullptr); }
    void HunterNormal(const Vec3& n) override { h->Hunter().setWanted(n); }
};

HostWallRunRangedEntry::HostWallRunRangedEntry(SwingAnim& anim, World& world, const WallRunTuning& tuning)
    : m_(std::make_unique<Impl>(anim, world, tuning)) {
    reset();
}
HostWallRunRangedEntry::~HostWallRunRangedEntry() = default;

void HostWallRunRangedEntry::reset() {
    Impl& m = *m_;
    // No snapshot has RangedEntry's state: its driver and processor bases are the wall run jump's, which share the
    // layout up to the wall handle, and its own fields start at zero.
    m.d = {};
    std::memcpy(&m.d, &m.t.jumpDrv, offsetof(wr::WallRunRangedEntryLocal, wall_handle));
    m.p = {};
    std::memcpy(&m.p, &m.t.jumpProc, offsetof(wr::WallRunRangedEntry, wall_handle));
    m.reentry.reset();
    m.requested = false;
    m.on = false;
    m.events = m.eventsLive = false;
}

// The request's type id (u32 0xb24c4bc) is not read on the host.
bool HostWallRunRangedEntry::request(const msm2::ledge::Entry& e, float radius, float height, bool b4,
                                     WallRunCornerHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run ranged entry: request while in the state");
    m.h = &h;
    m.hits.clear();
    m.reentry.reset();
    m.requested = false;
    return wr::TransitionWallRunLedge(e, radius, height, b4, 0, m);
}

const wr::WallRunReentry* HostWallRunRangedEntry::reentry() const { return m_->reentry ? &*m_->reentry : nullptr; }
bool HostWallRunRangedEntry::requested() const { return m_->requested; }

void HostWallRunRangedEntry::enter(WallRunCornerHost& h) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("wall run ranged entry: enter without a request");
    m.h = &h;
    m.requested = false;
    m.on = true;
    wr::RangedEntryLocalOnEnter(m.d, m.req, m);
    wr::RangedEntryOnEnter(m.p, m.req, m);
}

bool HostWallRunRangedEntry::check(WallRunCornerHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run ranged entry: check outside the state");
    m.h = &h;
    if (!wr::RangedEntryCheckTransitions(m.d, m.p, m, m)) return false;
    leave(h);
    return true;
}

void HostWallRunRangedEntry::leave(WallRunCornerHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run ranged entry: leave outside the state");
    m.h = &h;
    wr::RangedEntryLocalOnExit(m);
    wr::RangedEntryOnExit(m.p, m);
    m.on = false;
    m.events = m.eventsLive = false;
}

void HostWallRunRangedEntry::motion(WallRunCornerHost& h) {
    Impl& m = *m_;
    m.h = &h;
    if (m.eventsLive) m.deliverEvents();
    m.eventsLive = m.events;
    wr::RangedEntryUpdate(m.p, m);
}

void HostWallRunRangedEntry::batch(WallRunCornerHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::RangedEntryRefresh(m.p, m);
    wr::RangedEntryDriverFrame(m.d, m);
}

bool HostWallRunRangedEntry::active() const { return m_->on; }

}  // namespace msm2host
