// HeroStateWallRunTopMount on the host: TryTopMount, its processor and driver calls over the wall run host, the hero
// graph and the LS LedgePaths.
#include "wallrun_topmount.h"

#include <cstring>
#include <map>
#include <stdexcept>

#include "camera.h"
#include "msm2/animgraph.h"
#include "msm2/state_air.h"
#include "msm2/state_mount.h"
#include "ported.h"
#include "traversal.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace wr = msm2::wallrun;

namespace {

constexpr uint32_t kJump = 0xd69724b0;
constexpr uint32_t kRoll = 0x5f911068;
constexpr uint32_t kSyncJoint = 0xbc899af4;

}  // namespace

struct HostWallRunTopMount::Impl final : wr::WallRunTopMountTryCalls,
                                          wr::WallRunTopMountCalls,
                                          wr::WallRunTopMountLocalCalls {
    SwingAnim& anim;
    ag::Graph& graph;
    msm2::ledge::RefLookup& ledges;
    WallRunTopMountHost* h = nullptr;
    alignas(16) wr::WallRunTopMountLocal d{};
    alignas(16) wr::WallRunTopMount p{};
    wr::WallRunTopMountData req{};
    msm2::state::LedgeRef ledge{};
    bool requested = false;
    bool on = false;
    // Ground sweeps by handle: issued on `frame`, readable from the next one.
    struct Line {
        bool hit;
        Vec3 pos;
        uint32_t frame;
    };
    std::map<uint32_t, Line> lines;
    std::map<uint64_t, Vec3> hits;
    uint32_t nextHandle = 1;
    uint64_t nextHit = 1;

    Impl(SwingAnim& a, msm2::ledge::RefLookup& l) : anim(a), graph(a.heroGraph()), ledges(l) {}

    const WallRunFrame& f() { return h->Frame(); }
    static const ag::Instance& instance(const void* c) { return *static_cast<const ag::Instance*>(c); }
    const ag::Instance& layer0() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("wall run top mount: layer 0 is empty");
        return *c;
    }

    // WallRunTopMountTryCalls
    const msm2::wallprobe::ContourResult& ProbeLedge() override { return h->TopContour(); }
    float TrackerF128() override { return h->Host().trackerF128(); }
    uint8_t Tm7ff() override { return f().tm->f7ff; }
    bool RollAnalog() override { return f().input->analogAbove(kRoll, 0.0f); }
    bool RollPressed() override { return f().input->pressed(kRoll, 0.3f); }
    bool JumpOverLedge(float speed, uint32_t id, float t, uint8_t flag, uint32_t anim) override {
        return h->Host().jumpOverLedge(speed, uint32_t(h->ResolveLedge(id)), t, flag != 0, anim);
    }
    void LedgeHandle(wr::WallRunTopMountData& q, const msm2::wallprobe::ContourResult& c) override {
        const uint64_t handle = h->ResolveLedge(c.id);
        std::memcpy(q.handle, &handle, 8);
    }
    bool RequestTopMount(const wr::WallRunTopMountData& q) override {
        if (on) throw std::logic_error("wall run top mount: request while in the state");
        req = q;
        requested = true;
        return true;
    }
    double Now() override { return f().now; }
    void SetTmA80(double v) override { msm2::state::TmSet<double>(*f().tm, 0xa80, v); }
    // The mount's stack MountTarget: only these fields are written. STAND-IN: the rest are stack bytes in MSM2; here
    // id 0xffffffff (matches no hunter target).
    bool Mount(const wr::WallRunMountData& m) override {
        msm2::state::MountTarget t{};
        t.entity = uint32_t(h->ResolveLedge(m.id));
        t.normal = m.side;
        t.point = m.point;
        t.t = m.t;
        t.flag = m.flag;
        t.id = 0xffffffff;
        t.ready = 1;
        return h->Host().mount(t);
    }
    bool TmE38() override { return false; }  // the host has no synced state machine
    void ConsumeGrab() override { f().input->consume(kJump, 0.0f, 0, false); }

    // Both sides
    const void* ClipFind(uint32_t a) override { return &graph.Probe(a); }  // the probe lives until Graph::Advance
    void ClipDone() override {}
    float ConfigRange(const void* c, uint32_t hash) override {
        const auto e = graph.FirstEvent(instance(c), hash);
        return e ? e->time : -1.0f;
    }
    float LayerTime() override { return graph.LayerTime(0); }
    void LedgePathOnExit() override {}

    // WallRunTopMountCalls
    void LedgePathOnEnter(wr::WallRunTopMount& q, const wr::WallRunTopMountData& r) override {
        uint64_t handle;
        std::memcpy(&handle, r.handle, 8);
        msm2::ledge::Entry e{};
        msm2::ledge::SetRef(e, handle, r.t, r.flag != 0, nullptr, ledges);
        h->Host().trackerLedge(e);
        static_assert(sizeof e == sizeof ledge);
        std::memcpy(&ledge, &e, sizeof ledge);
        q.ledge = &ledge;
    }
    // HeroMacroState vf10 / vf11 with bit 2, which the wall run states hold on the host (HostWallRun::probeFrame).
    void A8Enter() override {}
    void A8Exit() override {}
    float ClipLength(const void* c) override { return instance(c).duration; }
    // 0x28da300 of the 'sync' joint: a root joint with no rotation or scale, so its model-space matrix is its
    // translation, posed on a copy of the instance at time t.
    Mat4 SampleBone(const void* c, float t) override {
        ag::Instance in = instance(c);
        in.phase = in.prevPhase = t / in.duration;
        const Vec3 j = anim.jointPosition(in, kSyncJoint);
        Mat4 m = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
        m.r[3] = {j.x, j.y, j.z, 1.0f};
        return m;
    }
    void GraphReset() override { graph.Restart(0); }
    void GraphTag() override { graph.SetTag(0xe2e03384, 0x25270fc4); }
    void AnimRequest(uint32_t a) override { graph.Request(a, -1.0f); }
    void Advance(float) override {}
    bool SweepReady(uint32_t handle) override {
        const auto it = lines.find(handle);
        return it != lines.end() && it->second.frame != f().frame;
    }
    // Coll_GetResult: a result only for a query that hit; the caller's handle is released.
    uint64_t SweepResult(uint32_t* handle) override {
        const auto it = lines.find(*handle);
        *handle = 0xffff;
        if (it == lines.end()) return 0;
        const Line l = it->second;
        lines.erase(it);
        if (!l.hit) return 0;
        hits[nextHit] = l.pos;
        return nextHit++;
    }
    Vec3 SweepHitPosition(uint64_t r) override { return hits.at(r); }
    uint32_t Sweep(const Vec3& from, const Vec3& to) override {
        RayHit hit{};
        const bool ok = h->RayWorld().sweep(from, to, 0.2f, hit);
        const uint32_t handle = nextHandle;
        nextHandle = nextHandle == 0xfffe ? 1 : nextHandle + 1;
        lines[handle] = {ok, hit.pos, f().frame};
        return handle;
    }
    const Mat4* ActorMatrix() override { return &f().hero; }
    Vec3 ActorPosition() override { return {f().hero.r[3].x, f().hero.r[3].y, f().hero.r[3].z}; }
    // 0x425ee0 copies the graph's +0x538 record.
    Vec3 RootStep() override { return anim.frameRoot(layer0()).t; }
    msm2::launch::RootDelta Root(float t0, float t1) override {
        const ag::Graph::RootPose r = anim.rootMotion(layer0(), t0, t1);
        return {r.q, r.t};
    }
    void MoverRelease() override {
        f().mover->flags2 &= ~0xa0u;
        f().mover->flags &= ~1u;
    }
    void Move(const Vec3& step, const Vec3& facing) override { h->MoverMove(step, facing); }

    // WallRunTopMountLocalCalls
    void LedgePathOnEnter(const wr::WallRunTopMountData&) override {}
    void CameraEnter() override {
        HostCamera& c = *f().heroCamera;
        c.targetState().src.flags |= 0xa0;
        c.targetMode(1, 2);
    }
    void CameraExit() override { f().heroCamera->targetState().src.flags &= 0x5f; }
    bool LayerPlaying() override { return !graph.NearEnd(0.0f, 0); }  // graph +0xa0 bit 0 is set on the host
    bool GroundJump() override { return h->Host().groundJump(); }
    // tm +0x70 0x1103340(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
    bool Run() override {
        return h->Host().run({1, false, false, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f});
    }
    // tm +0x68 0x1103080(1, 0, 0, 1, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
    bool Idle() override {
        return h->Host().idle({true, false, false, true, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
};

HostWallRunTopMount::HostWallRunTopMount(SwingAnim& anim, msm2::ledge::RefLookup& ledges)
    : m_(std::make_unique<Impl>(anim, ledges)) {
    reset();
}
HostWallRunTopMount::~HostWallRunTopMount() = default;

// No recording enters TopMount: its processor and driver start at zero, the processor running at time scale 1.
void HostWallRunTopMount::reset() {
    Impl& m = *m_;
    m.d = {};
    m.p = {};
    m.p.time_scale = 1.0f;
    m.p.batch_flags = 1;
    m.requested = false;
    m.on = false;
    m.lines.clear();
    m.hits.clear();
}

bool HostWallRunTopMount::tryTopMount(const Vec3& velDir, float speed, bool low, WallRunTopMountHost& h) {
    Impl& m = *m_;
    m.h = &h;
    // The request's type id (u32 0xb25fb3c) is not read on the host.
    return wr::TryTopMount(velDir, speed, low, 0, m);
}

bool HostWallRunTopMount::requested() const { return m_->requested; }

void HostWallRunTopMount::enter(WallRunTopMountHost& h) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("wall run top mount: enter without a request");
    m.h = &h;
    m.requested = false;
    m.on = true;
    wr::TopMountLocalOnEnter(m.d, m.req, m);
    wr::TopMountOnEnter(m.p, m.req, m);
}

bool HostWallRunTopMount::check(WallRunTopMountHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run top mount: check outside the state");
    m.h = &h;
    if (!wr::TopMountCheckTransitions(m.d, m)) return false;
    leave(h);
    return true;
}

void HostWallRunTopMount::leave(WallRunTopMountHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run top mount: leave outside the state");
    m.h = &h;
    wr::TopMountLocalOnExit(m.d, m);
    wr::TopMountOnExit(m.p, m);
    m.on = false;
}

void HostWallRunTopMount::motion(WallRunTopMountHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::TopMountUpdate(m.p, h.Frame().dt, m);
}

void HostWallRunTopMount::batch(WallRunTopMountHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::TopMountBasisUpdate(m.p);
}

bool HostWallRunTopMount::active() const { return m_->on; }

}  // namespace msm2host
