// HeroStateWallRunLeap on the host: its entry, processor and driver calls over the wall run host and the hero graph.
#include "wallrun_leap.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

#include "coords.h"
#include "msm2/animgraph.h"
#include "ported.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace wr = msm2::wallrun;

namespace {

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("wall run leap: ") + what + " is not reached on the host");
}

// The hero's entity handle. Host wall handles are World entities (24 bits), so they never equal it.
constexpr uint32_t kHeroKey = 0x80000000u;

// StartWebLineEvent +0x138 HandType: enum 0x1d9b2bb0, the index of its name hash (table 0x9c7b250), 0 by default.
constexpr uint32_t kHandType = 0xe20806ea;
constexpr uint32_t kHandNames[] = {0x5a5b5a9f, 0xcd169386, 0xeb643a7d, 0x3a04c160,
                                   0x1dc10b11, 0x86c1a209, 0xe7ce3672, 0x7cce9f6a};

}  // namespace

struct HostWallRunLeap::Impl final : wr::WallRunLeapTransitionCalls, wr::WallRunLeapCalls, wr::WallRunLeapLocalCalls {
    SwingAnim& anim;
    ag::Graph& graph;
    const WallRunTuning& t;
    WallRunLeapHost* h = nullptr;
    alignas(16) wr::WallRunLeapLocal d{};
    alignas(16) wr::WallRunLeap p{};
    wr::WallRunLeapRequest req{};
    wr::WallRunLeapContact contact{};
    ag::Graph::Event found{};  // the last FindWingsuit entry
    bool requested = false;
    bool on = false;

    Impl(SwingAnim& a, const WallRunTuning& tuning) : anim(a), graph(a.heroGraph()), t(tuning) {}

    const WallRunFrame& f() { return h->Frame(); }
    static const ag::Instance& instance(const void* c) { return *static_cast<const ag::Instance*>(c); }

    // WallRunLeapTransitionCalls. EntityHandle_FromEntity of an entity is its handle.
    bool LeapPressed() override { return h->LeapPressed(); }
    Vec3 WallNormal() override { return h->Host().trackerWallNormal(); }
    bool ProbeTarget(Vec3* point, Vec3* normal, uint32_t* handle) override { return h->LeapTarget(point, normal, handle); }
    const wr::WallRunLeapContact* Contact() override {
        const msm2::wallprobe::ContourResult& c = h->LedgeContour();
        contact.active = c.ok;
        contact.done = c.ok2;
        return &contact;
    }
    uint32_t HeroKey() override { return kHeroKey; }
    uint64_t EntityRef(uint32_t key) override { return key; }
    // 0x3535ac0 / 0x35361d0: world into the entity's frame (the hero's rows are orthonormal).
    Vec3 DirToEntity(const Vec3& v, uint32_t key) override {
        if (key != kHeroKey) return v;
        const Mat4& m = f().hero;
        return {dot(v, row(m, 0)), dot(v, row(m, 1)), dot(v, row(m, 2))};
    }
    Vec3 PointToEntity(const Vec3& v, uint32_t key) override {
        if (key != kHeroKey) return v;
        const Vec3 o = row(f().hero, 3);
        return DirToEntity({v.x - o.x, v.y - o.y, v.z - o.z}, key);
    }
    bool Request(const wr::WallRunLeapRequest& q) override {
        req = q;
        requested = true;
        return true;
    }
    bool SsmE38() override { return false; }
    void LeapConsume() override { h->LeapConsume(); }

    // WallRunLeapCalls
    uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }
    Vec3 ActorPosition() override { return row(f().hero, 3); }
    bool EntityMatrix(uint32_t handle, Mat4* m) override {
        if (handle != kHeroKey) return false;
        *m = f().hero;
        return true;
    }
    void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach on the host
    void MoverFlagsSet() override { wallRunMoverFlags(f(), true); }
    void MoverFlagsClear() override { wallRunMoverFlags(f(), false); }
    void MoverWallDetach() override {}
    // W +0x88: nothing in the probe reads it.
    void ProbeLeap(bool) override {}
    // HeroMacroState vf10 / vf11 with bit 2, which the wall run states hold on the host (HostWallRun::probeFrame).
    void A8Enter() override {}
    void A8Exit() override {}
    void AnimRequest(uint32_t a) override { graph.Request(a, -1.0f); }
    void AnimRate(float rate) override { graph.SetRate(rate, 0); }
    bool AnimReady() override { return graph.NearEnd(0.0f, 0); }
    // The clip is the probe instance (it lives until the next Graph::Advance).
    const void* ClipFind(uint32_t a) override { return &graph.Probe(a); }
    float ClipLength(const void* c) override { return instance(c).duration; }
    void ClipRelease() override {}
    const void* FindWingsuit(const void* c, uint32_t hash) override {
        const auto e = graph.FirstEvent(instance(c), hash);
        if (!e) return nullptr;
        found = *e;
        return &found;
    }
    uint32_t WingsuitTime(const void* e) override {
        uint32_t bits;
        std::memcpy(&bits, &static_cast<const ag::Graph::Event*>(e)->time, 4);
        return bits;
    }
    int32_t WingsuitHand(const void* e) override {
        const uint32_t* v = static_cast<const ag::Graph::Event*>(e)->ev->Field(kHandType);
        if (!v) return 0;
        const auto it = std::find(std::begin(kHandNames), std::end(kHandNames), *v);
        if (it == std::end(kHandNames)) throw std::logic_error("wall run leap: StartWebLineEvent HandType not in enum 0x1d9b2bb0");
        return int32_t(it - std::begin(kHandNames));
    }
    float ConfigRange(const void* c, uint32_t hash) override {
        const auto e = graph.FirstEvent(instance(c), hash);
        return e ? e->time : -1.0f;
    }
    Vec3 MoverVelocity() override { return f().moverVel; }
    void EnterSound() override {}  // STAND-IN: no sounds or rumble on the host
    void BaseExit() override {}
    void LaunchRumble() override {}
    void Move(const Vec3& disp, const Vec3& facing) override { h->MoverMove(disp, facing); }
    void Feet(const Vec3&) override {}  // STAND-IN: HeroMoverManager feet
    float TimeInPhase() override { return graph.LayerTime(0); }
    // 0x1414080: wall run config (0x107dd60) +0xb0.
    float HandReach() override {
        float v;
        std::memcpy(&v, reinterpret_cast<const uint8_t*>(&t.run) + 0xb0, 4);
        return v;
    }
    // STAND-IN: no hand IK; every acquisition fails, so no target is set.
    bool HasIk() override { return false; }
    bool IkAcquire(uint32_t*, uint32_t) override { return false; }
    void IkTarget(uint32_t, uint32_t, const Vec3&) override { unreachable("hand IK target"); }
    void IkRelease(uint32_t*) override {}
    float FrameRate() override { return kMsm2FrameRate; }

    // WallRunLeapLocalCalls
    bool TryWallRun() override { return h->LeapWallRun(); }
    bool Fall(const Vec3& vel) override { return h->Host().fall(vel); }
    void WallInfo(const Vec3& n, const Vec3& v) override { h->Host().trackerWallInfo(n, v, nullptr); }
};

HostWallRunLeap::HostWallRunLeap(SwingAnim& anim, const WallRunTuning& tuning)
    : m_(std::make_unique<Impl>(anim, tuning)) {
    reset();
}
HostWallRunLeap::~HostWallRunLeap() = default;

void HostWallRunLeap::reset() {
    Impl& m = *m_;
    // No snapshot has the Leap's state: its driver and processor bases are the wall run jump's, which share the
    // layout, and its own fields start at zero.
    m.d = {};
    std::memcpy(&m.d, &m.t.jumpDrv, offsetof(wr::WallRunLeapLocal, tm) + sizeof m.d.tm);
    m.p = {};
    std::memcpy(&m.p, &m.t.jumpProc, offsetof(wr::WallRunLeap, hero_handle));
    m.requested = false;
    m.on = false;
}

bool HostWallRunLeap::request(WallRunLeapHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run leap: request while in the state");
    m.h = &h;
    m.requested = false;
    // The request's type id (u32 0xb24c2bc) is not read on the host.
    return wr::TransitionWallRunLeap(h.LeapTm(), 0, m) && m.requested;
}

bool HostWallRunLeap::requested() const { return m_->requested; }

void HostWallRunLeap::enter(WallRunLeapHost& h) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("wall run leap: enter without a request");
    m.h = &h;
    m.requested = false;
    m.on = true;
    wr::LeapOnEnter(m.p, m.req, m);
}

bool HostWallRunLeap::check(WallRunLeapHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run leap: check outside the state");
    m.h = &h;
    if (!wr::LeapCheckTransitions(m.p, m, m)) return false;
    wr::LeapOnExit(m.p, m);
    m.on = false;
    return true;
}

void HostWallRunLeap::motion(WallRunLeapHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::LeapUpdate(m.p, h.Frame().dt, m);
}

void HostWallRunLeap::batch(WallRunLeapHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::LeapRefresh(m.p, m);
    wr::LeapFace(m.d, m.p, m);
}

Vec3 HostWallRunLeap::probeNormal(WallRunLeapHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::LeapFrames(m.p, m);
    wr::LeapToWorld(m.p);
    return m.p.normal;
}

bool HostWallRunLeap::active() const { return m_->on; }

}  // namespace msm2host
