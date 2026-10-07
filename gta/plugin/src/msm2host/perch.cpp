#include "coll_answer.h"
#include "perch.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "answers.h"
#include "ledgeworld.h"
#include "msm2/launch_gather.h"
#include "msm2/launch_snap.h"
#include "msm2/ledge.h"
#include "msm2/math.h"

namespace msm2host {

namespace L = msm2::launch;
namespace lg = msm2::ledge;

namespace {

// ---- tuning snapshot (tools/perch_tuning.py) ---------------------------------------------------------------

struct PerchTuning {
    L::PerchModeSet set;
    uint8_t traverseGlobal;
    uint32_t onlyFlag22;
    L::PerchRangeData range[3];
    L::PerchAngleData angle[3];
    alignas(16) uint8_t image[sizeof(L::PerchTargeting)];
    uint64_t imageAddr;
};

std::unique_ptr<PerchTuning> loadPerchTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short perch tuning file " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSPCH001", 8) != 0) throw std::runtime_error("bad perch tuning magic " + path);
    auto t = std::make_unique<PerchTuning>();
    take(&t->set, sizeof t->set);
    take(&t->traverseGlobal, 1);
    take(&t->onlyFlag22, 4);
    for (int m = 0; m < 3; m++) {
        take(&t->range[m], sizeof t->range[m]);
        take(&t->angle[m], sizeof t->angle[m]);
    }
    take(t->image, sizeof t->image);
    take(&t->imageAddr, 8);
    if (o != b.size()) throw std::runtime_error("trailing bytes in perch tuning file " + path);
    return t;
}

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("HostPerch: LS has no ") + what);
}

}  // namespace

struct HostPerch::Impl {
    std::unique_ptr<PerchTuning> tun;
    tslp::LedgeWorld& ledges;
    std::vector<L::LedgePathComponent> comps;  // per path (entity handle - 1)
    std::vector<L::LedgeWalkComp> walkComps;   // the same components as the ledge walkers see them
    int32_t walk = 0;                          // .data 0xb215cd4
    std::unique_ptr<lg::Hunter> hunter;
    alignas(16) L::PerchTargeting t;
    const PerchFrame* f = nullptr;
    World* world = nullptr;
    float dt = 0.0f;  // this frame's scaled dt, from update() for issue()

    // Collision queries of one issue: handle gen << 16 | slot (never 0 or 0xffff), result token slot + 1.
    struct Line {
        bool hit;
        Vec3 pos;
    };
    std::vector<Line> lines;
    uint32_t gen = 0;
    L::CollHitInfo mapHit{};  // RayHit carries no MSM2 entity: id 0 matches no record

    Impl(std::unique_ptr<PerchTuning> tuning, tslp::LedgeWorld& lw) : tun(std::move(tuning)), ledges(lw) {
        const tslp::View& v = ledges.view();
        comps.resize(v.header->path_count);
        walkComps.resize(v.header->path_count);
        for (uint32_t i = 0; i < v.header->path_count; i++) {
            const tslp::Path& p = v.paths[i];
            L::LedgePathComponent& c = comps[i];
            std::memset(&c, 0, sizeof c);
            c.Flags = uint32_t(p.flags);
            c.Flags2 = uint32_t(p.flags >> 32);
            uint8_t* raw = reinterpret_cast<uint8_t*>(&c);
            std::memcpy(raw + 0x82, &p.material, 2);
            raw[0x86] = p.flags2 | 0x80;
            c.Kind = p.perch_type;
            L::LedgeWalkComp& w = walkComps[i];
            std::memset(&w, 0, sizeof w);
            w.Flags = p.flags;
            w.Flags2 = p.flags2 | 0x80;
            w.Kind = p.perch_type;
        }
        hunter = std::make_unique<lg::Hunter>();
    }

    bool valid(uint64_t handle) const { return handle != 0 && handle <= comps.size(); }
    const L::TargetingView& view() const { return *f->view; }

    uint32_t issue(bool hit, const coll::Hit& h) {
        lines.push_back({hit, h.pos});
        return gen << 16 | uint32_t(lines.size() - 1);
    }
    const Line* line(uint32_t handle) const {
        const uint32_t slot = handle & 0xffff;
        if (handle >> 16 != gen || slot >= lines.size()) return nullptr;
        return &lines[slot];
    }

    struct SweepQ final : L::SweepQueries {
        Impl& m;
        explicit SweepQ(Impl& i) : m(i) {}
        bool Ready(uint32_t h) override { return m.line(h) != nullptr; }
        uint64_t Result(uint32_t h) override {
            const Line* l = m.line(h);
            return l && l->hit ? (h & 0xffff) + 1 : 0;
        }
        uint32_t HitKind(uint64_t) override { return 0; }  // STAND-IN: no material kinds (0x40 = sand)
        const L::CollHitInfo* Hit(uint64_t) override { return &m.mapHit; }
        Vec3 HitPos(uint64_t res) override { return m.lines[res - 1].pos; }
    };

    struct ChangeQ final : L::ChangeQueries {
        Impl& m;
        explicit ChangeQ(Impl& i) : m(i) {}
        bool Entity(uint32_t id) override { return m.valid(id); }
        void Post(uint32_t, uint32_t, uint32_t, uint32_t) override {}  // no listener on the host
    };

    struct SetupQ final : L::SetupQueries {
        Impl& m;
        explicit SetupQ(Impl& i) : m(i) {}
        uint64_t Config() override { return reinterpret_cast<uint64_t>(&m.tun->set) - 0x48; }
        Vec3 ActorPosition() override { return m.f->heroPos; }
        const L::PerchRangeData& RangeData(const Vec3&, uint32_t mode) override { return m.tun->range[mode - 1]; }
        const L::PerchAngleData& AngleData(const Vec3&, uint32_t mode) override { return m.tun->angle[mode - 1]; }
        bool OnlyFlag22() override { return m.tun->onlyFlag22 != 0; }
        Vec3 Velocity() override { return m.f->moverVel; }
        bool Entity(uint32_t id) override { return m.valid(id); }
        void HunterRange(float r) override { m.hunter->rangeOverride = msm2::fmax_sse(m.hunter->range, r); }
    };

    struct MarkupQ final : L::MarkupQueries {
        uint32_t MarkupCount() override { return 0; }
        const L::ZipToPerchMarkup& Markup(uint32_t) override { unreachable("ZipToPerchMarkup"); }
        bool OwnerActive(uint64_t) override { unreachable("ZipToPerchMarkup"); }
        Vec3 OwnerPosition(uint64_t) override { unreachable("ZipToPerchMarkup"); }
        uint64_t Entity(uint32_t) override { unreachable("ZipToPerchMarkup"); }
        uint64_t LedgePath(uint64_t) override { unreachable("ZipToPerchMarkup"); }
        const L::LedgePathComponent& Component(uint64_t) override { unreachable("ZipToPerchMarkup"); }
        uint32_t EntityId(uint64_t) override { unreachable("ZipToPerchMarkup"); }
        void SetLedge(lg::Entry&, uint64_t, float) override { unreachable("ZipToPerchMarkup"); }
        Mat4 OwnerWorld(uint64_t) override { unreachable("ZipToPerchMarkup"); }
        void Insert(L::PerchTargeting&, const L::PerchRecord&) override { unreachable("ZipToPerchMarkup"); }
    };

    struct BuildQ final : L::BuildQueries {
        Impl& m;
        explicit BuildQ(Impl& i) : m(i) {}
        bool CustomBlocked(uint64_t) override { unreachable("LedgePathCylinderCrawl"); }
        bool TargetingOverride(uint64_t, float*, float*) override { return false; }
        uint64_t CustomLaunch(uint64_t) override { return 0; }
        bool CustomLaunchPoint(Vec3&, uint64_t cpl) override {
            if (cpl != 0) unreachable("CustomPointLaunch");
            return true;  // 0x10c5ec0 without a component
        }
        void LedgeAdjust(Vec3&, Vec3&, Vec3&) override { unreachable("LedgePathCylinderCrawl"); }
        bool Blocked(const Vec3&) override { unreachable("LedgePathCylinderCrawl"); }
        bool CustomLaunchForward(uint64_t, Vec3*) override { unreachable("CustomPointLaunch"); }
        void Insert(const L::PerchRecord& r) override { L::InsertRanked(m.t.Records, m.t.Count, r, 10); }
    };

    struct SegmentQ final : L::SegmentQueries {
        Impl& m;
        uint64_t entity = 0;
        explicit SegmentQ(Impl& i) : m(i) {}
        Vec3 Point(int32_t i) override { return L::ControlPointWorld(m.ledges.xform(uint32_t(entity - 1)), i); }
        void SetLedge(lg::Entry& e, float t) override { lg::SetRef(e, entity, t, 0, nullptr, m.ledges); }
        void RefreshLedge(lg::Entry& e) override { lg::UpdateRef(e, m.ledges); }
    };

    // The LedgeRef walkers' world: LS paths are static, and the candidate query is the hunter's.
    struct SnapQ final : L::SnapWorld {
        Impl& m;
        explicit SnapQ(Impl& i) : m(i) { walk = &i.walk; }
        const lg::CurveXform* resolve(uint64_t h, Vec3* jointOffset) override {
            return m.ledges.resolve(h, jointOffset);
        }
        L::LedgeWalkComp* Component(uint64_t h) override { return m.valid(h) ? &m.walkComps[h - 1] : nullptr; }
        int Candidates(const lg::Sphere& s, const lg::CurveXform** out, int cap) override {
            return m.ledges.query(s, 4, out, cap);
        }
        uint64_t Entity(const lg::CurveXform& x) override { return x.entity; }
    };

    struct PostQ final : L::PostQueries {
        Impl& m;
        explicit PostQ(Impl& i) : m(i) {}
        bool LedgeSnap(L::PerchRecord& r) override {
            uint8_t* raw = reinterpret_cast<uint8_t*>(&r) + offsetof(L::PerchRecord, LedgeData);
            lg::Entry e;
            std::memcpy(&e, raw, sizeof e);
            SnapQ w(m);
            const bool moved = L::LedgeSnap(e, msm2::FloatFromBits(0x3f28f5c3), w);
            std::memcpy(raw, &e, sizeof e);
            return moved;
        }
        lg::Entry StandingLedge() override { return m.f->standing; }
        bool OnLedge(const L::PerchRecord& r, uint64_t handle) override {
            lg::Entry e;
            std::memcpy(&e, r.LedgeData, sizeof e);
            SnapQ w(m);
            return L::ReachesWalking(e, 0x81, handle, 4.0f, true, nullptr, w);
        }
        bool HeroBounds(Vec3* scale, float* radius) override {
            *scale = m.f->heroScale;
            *radius = m.f->heroRadius;
            return true;
        }
        // STAND-IN: no space reservations on the host. 0x1464c50 fails when an entity other than the hero holds a
        // reservation (sphere list 0x99e9d40 +0x10, ManualSpaceReservation 0x14650b0) touching the sphere; true on
        // all 106,415 recorded calls of testset.1002-1507.
        bool SphereOk(const Vec3&, float) override { return true; }
    };

    struct GatherQ final : L::GatherQueries {
        Impl& m;
        BuildQ build;
        SegmentQ seg;
        PostQ post;
        explicit GatherQ(Impl& i) : m(i), build(i), seg(i), post(i) {}
        uint64_t Standing() override { return 0; }
        const lg::Entry* List(int32_t* n) override {
            *n = m.hunter->count[3];
            return m.hunter->lists[3];
        }
        uint64_t Resolve(uint64_t handle) override { return m.valid(handle) ? handle : 0; }
        uint64_t ResolveId(uint32_t id) override { return m.valid(id) ? id : 0; }
        uint64_t LedgePath(uint64_t entity) override { return entity; }
        const L::LedgePathComponent& Component(uint64_t comp) override { return m.comps[comp - 1]; }
        uint32_t EntityId(uint64_t entity) override { return uint32_t(entity); }
        uint64_t Curve(uint64_t entity) override {
            return uint8_t(m.ledges.xform(uint32_t(entity - 1)).f5c >> 24) == 4 ? entity : 0;
        }
        const lg::CurveXform& CurveData(uint64_t curve) override { return m.ledges.xform(uint32_t(curve - 1)); }
        void SetLedge(lg::Entry& e, uint64_t entity, float t) override {
            lg::SetRef(e, entity, t, 0, nullptr, m.ledges);
        }
        bool Filter(L::PerchTargeting& t, L::CandidateCtx& c) override {
            seg.entity = c.Entity;
            return L::SegmentFilter(t, c, m.view(), CurveData(c.Path).curve, Component(c.Comp), seg);
        }
        void Build(L::PerchTargeting& t, L::CandidateCtx& c, bool alt) override {
            if (alt)
                L::BuildCandidateAlt(t, c, m.view(), Component(c.Comp), EntityId(c.Entity), build);
            else
                L::BuildCandidate(t, c, m.view(), m.tun->set.Common, reinterpret_cast<const L::PerchMode*>(c.Mode),
                                  Component(c.Comp), EntityId(c.Entity), build);
        }
        void Insert(L::PerchTargeting& t, const L::PerchRecord& r) override {
            L::InsertRanked(t.Records, t.Count, r, 10);
        }
        void PostFilter(L::PerchTargeting& t) override { L::PostFilter(t, m.view(), post); }
    };

    struct IssueQ final : L::IssueQueries {
        Impl& m;
        explicit IssueQ(Impl& i) : m(i) {}
        uint64_t Entity(uint32_t id) override { return m.valid(id) ? id : 0; }
        uint64_t Component(uint64_t, uint32_t) override { return 0; }
        uint64_t CustomLaunchIgnore(uint64_t) override { unreachable("CustomPointLaunch"); }
        bool CustomLaunchActive(uint64_t) override { unreachable("CustomPointLaunch"); }
        uint64_t CustomLaunchEntity(uint64_t) override { unreachable("CustomPointLaunch"); }
        const L::LaunchShape* Shape(uint64_t) override { unreachable("CustomPointLaunch"); }
        void Ignore(uint64_t) override { unreachable("CustomPointLaunch"); }
        void Unignore(uint64_t) override { unreachable("CustomPointLaunch"); }
        uint32_t Sweep(const Vec3& a, const Vec3& b, float radius) override {
            coll::Hit h{};
            const bool hit = coll::sweep(*m.world, a, b, radius, coll::presetMask(5), h);
            return m.issue(hit, h);
        }
        uint32_t Ray(const Vec3& a, const Vec3& b) override {
            coll::Hit h{};
            const bool hit = coll::ray(*m.world, a, b, coll::presetMask(5), h);
            return m.issue(hit, h);
        }
    };

    SweepQ sweepQ{*this};
    ChangeQ changeQ{*this};
    SetupQ setupQ{*this};
    MarkupQ markupQ;
    GatherQ gatherQ{*this};
    IssueQ issueQ{*this};

    void reset() {
        std::memcpy(&t, tun->image, sizeof t);
        const uint64_t base = tun->imageAddr + offsetof(L::PerchTargeting, Records);
        for (auto& r : t.Ranked)
            r = &t.Records[(reinterpret_cast<uint64_t>(r) - base) / sizeof(L::PerchRecord)];
        t.IssueFrame = 0;
        lg::InitHunter(*hunter, {}, kWallClimbSearch);  // list 0 (pole swing) is not read on the host
        lines.clear();
        gen = 1;
    }
};

HostPerch::HostPerch(const std::string& tuningPath, tslp::LedgeWorld& ledges)
    : m_(std::make_unique<Impl>(loadPerchTuning(tuningPath), ledges)) {
    reset();
}

HostPerch::~HostPerch() = default;

void HostPerch::reset() { m_->reset(); }

void HostPerch::update(const PerchFrame& f, World& w) {
    Impl& m = *m_;
    m.f = &f;
    m.world = &w;
    L::PerchTargeting& t = m.t;
    t.View = reinterpret_cast<uint64_t>(f.view);
    float scale;
    std::memcpy(&scale, reinterpret_cast<const uint8_t*>(&t) + 0x18, 4);
    m.dt = f.dt * scale;
    L::ResolveFrame(t, f.frame, m.dt, false, m.sweepQ, m.changeQ);
    lg::HunterFrame(*m.hunter, f.heroPos, f.view->Facing, m.ledges, m.ledges);
    m.f = nullptr;
    m.world = nullptr;
}

void HostPerch::issue(const PerchFrame& f, World& w) {
    Impl& m = *m_;
    m.f = &f;
    m.world = &w;
    L::PerchTargeting& t = m.t;
    L::SetupFrame(t, *f.view, m.dt, m.setupQ, m.markupQ);
    m.lines.clear();
    m.gen = m.gen == 0xffff ? 1 : m.gen + 1;
    // IssueFrame with the gather's answer between its two calls (IssueSweeps clears the target's Selected).
    const Vec3 origin = L::IssueOrigin(*f.view);
    L::Gather(t, *f.view, m.tun->set, m.tun->traverseGlobal != 0, m.gatherQ);
    answers::PerchGather a;
    std::memcpy(a.view, f.view, sizeof a.view);
    std::memcpy(a.tail, reinterpret_cast<const uint8_t*>(&t) + 0xf28, sizeof a.tail);
    a.target = t.Target;
    answers::put(answers::Kind::PerchGather, &a, sizeof a);
    L::IssueSweeps(t, *f.view, origin, f.frame, m.issueQ);
    m.f = nullptr;
    m.world = nullptr;
}

const lg::Hunter& HostPerch::hunter() const { return *m_->hunter; }

const L::LedgePathComponent* HostPerch::components() const { return m_->comps.data(); }

const L::PerchRecord* HostPerch::resolvedTarget(uint32_t frame) {
    return L::ResolvedTarget(m_->t, frame, false, m_->sweepQ);
}

const L::LedgePathComponent* HostPerch::component(uint32_t id) const {
    return m_->valid(id) ? &m_->comps[id - 1] : nullptr;
}

L::PerchTargeting& HostPerch::targeting() { return m_->t; }

}  // namespace msm2host
