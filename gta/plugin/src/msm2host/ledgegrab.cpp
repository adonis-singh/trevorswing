#include "coll_answer.h"
#include "ledgegrab.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

#include "contour.h"
#include "msm2/wallprobe_contour.h"
#include "tminput.h"

namespace msm2host {

namespace st = msm2::state;
namespace lg = msm2::ledge;
namespace wp = msm2::wallprobe;

namespace {

constexpr uint32_t kActJump = 0xd69724b0;

template <class T>
T Load(const uint8_t* p, size_t off) {
    T v;
    std::memcpy(&v, p + off, sizeof v);
    return v;
}

}  // namespace

std::unique_ptr<LedgeGrabTuning> loadLedgeGrabTuning(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    char magic[8];
    uint8_t f1c0 = 0;
    auto t = std::make_unique<LedgeGrabTuning>();
    in.read(magic, 8);
    in.read(reinterpret_cast<char*>(&t->cfg), sizeof t->cfg);
    in.read(reinterpret_cast<char*>(&t->g181c), 4);
    in.read(reinterpret_cast<char*>(&t->g7a90), 4);
    in.read(reinterpret_cast<char*>(&f1c0), 1);
    in.read(reinterpret_cast<char*>(&t->typeId), 4);
    in.read(reinterpret_cast<char*>(&t->ledgeJump), sizeof t->ledgeJump);
    if (!in || std::memcmp(magic, "TSLG0002", 8) != 0 || in.peek() != EOF) {
        std::fprintf(stderr, "ledgegrab: bad tuning file %s\n", path.c_str());
        std::abort();
    }
    t->f1c0 = f1c0 != 0;
    return t;
}

struct HostLedgeGrab::Impl {
    const LedgeGrabTuning* t;
    HostContourWorld contour;
    st::ScaledLedgeJumpData req{};
    bool jump = false;

    Impl(const LedgeGrabTuning& tuning, tslp::LedgeWorld& ledges, float moverHeight)
        : t(&tuning), contour(ledges, moverHeight) {}
    struct Calls;
};

struct HostLedgeGrab::Impl::Calls final : st::LedgeGrabWorld {
    Impl& m;
    const LedgeGrabFrame& f;
    LedgeMount& mount;
    LedgeWallRun& wallRun;
    std::vector<Vec3> hits;  // capsule hit positions by id - 1

    Calls(Impl& m, const LedgeGrabFrame& f, LedgeMount& mount, LedgeWallRun& wallRun)
        : m(m), f(f), mount(mount), wallRun(wallRun) {}

    bool InNoTraversalVolume() override { return false; }
    bool GrabPressed() override { return f.input->pressed(kActJump, 0.2f); }
    bool HasHunter() override { return f.hunter != nullptr; }
    bool HunterQuery(const wp::LedgeQuery& q, wp::LedgeHit* hit) override {
        return wp::query(q, 1, m.contour, nullptr, 0, hit);
    }
    void FromHit(lg::Entry& e, const wp::LedgeHit& h) override { m.contour.from_hit(e, h); }
    bool Walk(lg::Entry& e, int dir, float dist, float* walked) override { return m.contour.walk(e, dir, dist, walked); }
    void WalkOn(lg::Entry& e, float dist) override { m.contour.walk_on(e, dist); }
    uint64_t Resolve(uint64_t handle) override { return m.contour.resolve(handle); }
    const uint8_t* LedgePath(uint64_t entity) override { return m.contour.ledgePath(entity); }
    bool PathFlag(const uint8_t* path, uint32_t bit) override { return (Load<uint64_t>(path, 0x78) >> bit) & 1; }
    bool StandingLedge(const lg::Entry&, float) override { return false; }
    bool HangValid(const Vec3&, const Vec3&) override { return true; }  // STAND-IN: no character volumes
    bool WallRunLedge(const lg::Entry& e, float radius, float height, bool b4) override {
        return wallRun.wallRunLedge(e, radius, height, b4);
    }
    int Capsule(const Vec3& from, const Vec3& to, float radius) override {
        coll::Hit h;
        if (!coll::sweep(*f.world, from, to, radius, coll::presetMask(3), h)) return 0;
        hits.push_back(h.pos);
        return int(hits.size());
    }
    Vec3 HitPosition(int hit) override { return hits[hit - 1]; }
    bool HasF1c0() override { return m.t->f1c0; }
    uint32_t EntityId(uint64_t handle) override { return m.contour.entity_id(handle); }
    bool Mount(const st::LedgeMountData& d) override { return mount.mount(d); }
    // An LS path's entity handle is the entity: low dword path index + 1, high dword 0.
    bool RequestScaledLedge(const st::LedgeGrabRequest& r) override {
        uint8_t handle[8] = {};
        std::memcpy(handle, &r.entity, 4);
        m.req = st::LedgeGrabRequestData(r, m.t->typeId, handle);
        m.jump = r.jump;
        return true;
    }
    bool KeepButton() override { return false; }  // SyncStateMachine +0xe38: the host has no synced state machine
    void ConsumeGrab() override { f.input->consume(kActJump, 0.0f, 0, false); }
};

HostLedgeGrab::HostLedgeGrab(const LedgeGrabTuning& tuning, tslp::LedgeWorld& ledges, float moverHeight)
    : m_(std::make_unique<Impl>(tuning, ledges, moverHeight)) {}

HostLedgeGrab::~HostLedgeGrab() = default;

bool HostLedgeGrab::transition(uint32_t flags, const LedgeGrabFrame& f, LedgeMount& mount, LedgeWallRun& wallRun) {
    const auto* tm = reinterpret_cast<const uint8_t*>(f.tm);
    st::LedgeGrabInput in{};
    in.basis = Load<Mat4>(tm, 0x6e0);
    in.dir = f.tm->stick;
    in.f7c0 = uint32_t(f.tm->f7c0), in.f7c4 = f.tm->f7c4, in.f7d0 = f.tm->f7d0, in.f7d4 = f.tm->f7d4;
    in.f7ff = f.tm->f7ff, in.f802 = f.tm->f802;
    in.g181c = m_->t->g181c, in.g7a90 = m_->t->g7a90;
    in.moverHeight = Load<float>(f.mover, 0x70), in.moverRadius = Load<float>(f.mover, 0x78);
    in.mover380 = Load<float>(f.mover, 0x380), in.mover45f = f.mover[0x45f];
    m_->contour.setHunter(f.hunter);
    Impl::Calls c(*m_, f, mount, wallRun);
    return st::TransitionLedgeGrab(flags, in, reinterpret_cast<uint8_t*>(f.tm)[0x7fe], m_->t->cfg, c);
}

const st::ScaledLedgeJumpData& HostLedgeGrab::request() const { return m_->req; }
bool HostLedgeGrab::jump() const { return m_->jump; }

}  // namespace msm2host
