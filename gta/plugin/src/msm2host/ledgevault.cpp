#include "ledgevault.h"

#include "scaledledge_base.h"

namespace msm2host {

struct HostLedgeVault::Impl final : st::LedgeVaultWorld, st::LedgeVaultDriverWorld {
    tslp::LedgeWorld& ledges;
    SwingAnim& anim;
    ag::Graph& graph;
    alignas(16) st::LedgeVaultProc p{};
    alignas(16) st::LedgeVaultDriver d{};
    st::LedgeRef ref{};
    LedgeVaultCamera* cam = nullptr;
    LedgeVaultExits* exits = nullptr;
    msm2::tracker::Tracker* tracker = nullptr;  // enter()'s
    double now = 0.0;
    Mat4 hero{};
    uint8_t* mover = nullptr;
    HostScaledLedge::Motion out{};

    Impl(tslp::LedgeWorld& lw, SwingAnim& a) : ledges(lw), anim(a), graph(a.heroGraph()) {}

    const ag::Instance& layer0() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("HostLedgeVault: no clip on layer 0");
        return *c;
    }
    float event(uint32_t hash) const {
        const auto e = graph.FirstEvent(layer0(), hash);
        return e ? e->time : -1.0f;
    }

    // Processor (0xfaa0a0 builds the ref from the request in the LedgePath base OnEnter).
    void LedgePathOnEnter(const st::LedgeVaultData& q) override {
        lg::Entry e{};
        lg::SetRef(e, q.head.handle, q.head.t, q.head.flag, &q.head.extra, ledges);
        static_assert(sizeof e == sizeof ref);
        std::memcpy(&ref, &e, sizeof ref);
        p.ledge = &ref;
        msm2::tracker::SetLedge(*tracker, e, now);
    }
    void Request(uint32_t anim) override {
        if (!graph.data().classes.count(anim)) throw std::logic_error("HostLedgeVault: clip not in the hero graph");
        graph.Request(anim, -1.0f);
    }
    float Event(uint32_t hash) override { return event(hash); }
    float ClipLength() override { return graph.LayerDuration(0); }
    void Message(uint32_t) override {}
    void LedgePathOnExit() override {}
    void BaseUpdate(float) override {}
    Mat4 ActorMatrix() override { return hero; }
    Vec3 RootStep() override { return Layer0FrameRoot(anim, graph).t; }
    float LayerTime() override { return graph.LayerTime(0); }
    Vec3 RootDelta(float t0, float t1) override { return anim.rootMotion(layer0(), t0, t1).t; }
    void MoverRelease() override {
        uint32_t v;
        std::memcpy(&v, mover + 0x77c, 4);
        v &= ~0xa0u;
        std::memcpy(mover + 0x77c, &v, 4);
    }
    void Move(const Vec3& step, const Vec3& facing) override { out = {step, facing}; }

    // Driver.
    void BaseOnEnter() override {}
    void CameraEnter() override { cam->enter(); }
    void BaseUpdateA(float) override {}
    void BaseUpdateB(float) override {}
    float ExitEvent() override { return event(0x3bff28c9); }
    bool LayerDone() override { return graph.NearEnd(0.0f, 0); }
    bool GroundJump() override { return exits->groundJump(); }
    bool Run() override { return exits->run(); }
    bool HasAttitude() override { return false; }
    void AttitudeTimer(float) override { throw std::logic_error("HostLedgeVault: Hero::Attitude"); }
    bool Idle() override { return exits->idle(); }
    void BaseOnExit() override {}
    bool HasCamera() override { return true; }
    void CameraExit() override { cam->exit(); }
};

HostLedgeVault::HostLedgeVault(tslp::LedgeWorld& ledges, SwingAnim& anim)
    : m_(std::make_unique<Impl>(ledges, anim)) {}

HostLedgeVault::~HostLedgeVault() = default;

void HostLedgeVault::enter(const st::LedgeVaultData& q, LedgeVaultCamera& cam, msm2::tracker::Tracker& tracker,
                           double now) {
    Impl& m = *m_;
    m.cam = &cam;
    m.tracker = &tracker;
    m.now = now;
    std::memset(&m.p, 0, sizeof m.p);
    std::memset(&m.d, 0, sizeof m.d);
    st::LedgeVaultDriverOnEnter(m.d, m);
    st::LedgeVaultOnEnter(m.p, q, m);
}

bool HostLedgeVault::check(LedgeVaultExits& exits, LedgeVaultCamera& cam) {
    Impl& m = *m_;
    m.cam = &cam;
    m.exits = &exits;
    if (!st::LedgeVaultCheckTransitions(m.d, m)) return false;
    st::LedgeVaultDriverOnExit(m);
    st::LedgeVaultOnExit(m);
    return true;
}

void HostLedgeVault::leave(LedgeVaultExits& exits, LedgeVaultCamera& cam) {
    Impl& m = *m_;
    m.cam = &cam;
    m.exits = &exits;
    st::LedgeVaultDriverOnExit(m);
    st::LedgeVaultOnExit(m);
}

HostScaledLedge::Motion HostLedgeVault::motion(float dt, const Mat4& hero, uint8_t* mover) {
    Impl& m = *m_;
    m.hero = hero;
    m.mover = mover;
    m.out = {{0.0f, 0.0f, 0.0f}, {hero.r[2].x, hero.r[2].y, hero.r[2].z}};
    st::LedgeVaultDriverUpdateA(m.d, dt, m);
    st::LedgeVaultUpdate(m.p, dt, m);
    st::LedgeVaultDriverUpdateB(dt, m);
    return m.out;
}

}  // namespace msm2host
