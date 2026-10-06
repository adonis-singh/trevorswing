#include "vaultdismount.h"

#include "scaledledge_base.h"

namespace msm2host {

struct HostVaultDismount::Impl final : st::VaultDismountWorld, st::VaultDismountDriverWorld {
    SwingAnim& anim;
    ag::Graph& graph;
    alignas(16) st::VaultDismountProc p{};
    alignas(16) st::VaultDismountDriver d{};
    HostSweeps sweeps;
    HostClips clips;
    double enterNow = 0.0;
    bool active = false;
    const VaultDismountFrame* f = nullptr;
    VaultDismountHost* h = nullptr;
    VaultDismountCamera* cam = nullptr;
    HostScaledLedge::Motion out{};

    explicit Impl(SwingAnim& a) : anim(a), graph(a.heroGraph()) {}

    const ag::Instance& layer0() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("HostVaultDismount: no clip on layer 0");
        return *c;
    }
    float range(const st::AnimClip* c, uint32_t hash) const {
        const auto e = graph.FirstEvent(HostClips::instance(c), hash);
        return e ? e->time : -1.0f;
    }

    // Processor. The HeroStateBase flags are not hosted: the batch always runs, at dt scale 1.
    void BaseOnEnter() override {}
    void BaseOnExit() override {}
    Vec3 ActorPosition() override { return {f->hero.r[3].x, f->hero.r[3].y, f->hero.r[3].z}; }
    Mat4 ActorMatrix() override { return f->hero; }
    void SetProcFlags() override { p.base[0xf8] |= 1; }
    uint32_t GraphHandle() override { return 1; }
    void Request(uint32_t a) override {
        if (!graph.data().classes.count(a)) throw std::logic_error("HostVaultDismount: clip not in the hero graph");
        graph.Request(a, -1.0f);
    }
    const st::AnimClip* ClipFor(uint32_t a, uint32_t* handle) override { return clips.clipFor(graph, a, handle); }
    void ClipDone(uint32_t) override {}
    float Range(const st::AnimClip* c, uint32_t hash) override { return range(c, hash); }
    void MoverFlags(bool b0, bool b7, bool b5) override { MoverProcFlags(f->moverImage, b0, b7, b5); }
    void FallMode() override { msm2::tracker::SetFallMode(*f->tracker, *f->trackerHost, 3, 0, false); }
    bool Traversal() override { return false; }  // STAND-IN: the HeroTraversal component [cache+0x1f0] is not hosted
    void TraversalEnter() override {}
    void TraversalExit() override { ScaledLedgeBase::unreachable("traversal exit"); }
    void Message(uint32_t) override {}  // STAND-IN: game events 0x2a3eea0 have no listeners
    Vec3 RootStep() override { return Layer0FrameRoot(anim, graph).t; }
    const st::AnimClip* CurrentClip() override { return clips.clip(graph.Current(0)); }
    Vec3 RootDelta(float t0, float t1) override { return anim.rootMotion(layer0(), t0, t1).t; }
    void GraphVar(uint32_t hash, float v) override { graph.SetVar(hash, v); }
    bool SweepReady(uint32_t handle) override { return sweeps.ready(handle, f->frame); }
    uint64_t SweepResult(uint32_t* handle) override { return sweeps.result(handle); }
    Vec3 HitPosition(uint64_t r) override { return sweeps.hits.at(r); }
    uint32_t Sweep(float radius, const Vec3& from, const Vec3& to) override {
        return sweeps.sweep(*f->world, f->frame, radius, from, to, coll::presetMask(3));
    }
    void Move(const Vec3& step, const Vec3& facing) override { out = {step, facing}; }

    // Driver.
    const st::VaultDismountProc& Processor() override { return p; }
    float TimeInState() override { return float(f->now - enterNow); }
    void RegisterCamera() override {}
    bool Graph() override { return true; }
    bool ClipEvent(const st::AnimClip* c, st::SprintMountEvent* e) override {
        return TransitionEvent(graph, HostClips::instance(c), e);
    }
    Mat4 SampleBone(const st::AnimClip* c, float t, uint32_t bone) override {
        return HostClips::sample(anim, c, t, bone);
    }
    float LayerTime() override { return graph.LayerTime(0); }
    bool LayerDone() override { return graph.NearEnd(0.0f, 0); }
    Vec3 CameraTarget() override { return cam->target(); }
    void CameraMode() override { cam->enter(); }
    Vec3 CameraDirection() override { return f->camera.r[2]; }
    void CameraTargetAt(const Vec3& t, bool blend) override { cam->targetAt(t, blend); }
    uint32_t CameraHandle() override { return cam->handle(); }
    void CameraRelease() override { cam->release(); }
    bool FacingUpdate(uint32_t handle, const Vec3& dir) override { return cam->facingUpdate(handle, dir); }
    uint32_t FacingCreate(const Vec3& dir) override { return cam->facingCreate(dir); }
    uint8_t MoverF716() override { return f->moverF716; }
    bool Strafe() override { return false; }  // STAND-IN: the strafe component [cache+0x128] is not hosted
    uint32_t LookHash() override { return 0; }  // STAND-IN: the look component [cache+0x2c8] is not hosted
    void Tm113a470(float t) override { st::TmSet<float>(*f->tm, 0x9c, 0.2f > t ? 0.2f : t); }
    // 0x1138380: 0x144ec00 is true without a look component target (none in the host).
    bool TmStick() override { return 0.02f < f->tm->f7d4; }
    bool Tm70(uint8_t type, uint32_t a) override { return h->move(type, a); }
    bool Tm6f0(bool strafe) override { return h->strafe(strafe); }
    bool Tm68(uint32_t a) override { return h->idle(a); }
    bool TmB0() override { return h->fall(); }
    bool RequestLandIdle(uint32_t a, uint8_t f33) override { return h->landIdle(a, f33); }
    bool RequestLand(uint32_t a, uint8_t f45) override { return h->land(a, f45); }

    void begin(const VaultDismountFrame& fr, VaultDismountCamera& c) {
        f = &fr;
        cam = &c;
    }
    void batches() {
        if (!active) throw std::logic_error("HostVaultDismount: motion without an active state");
        sweeps.hits.clear();
        out = {{0.0f, 0.0f, 0.0f}, {f->hero.r[2].x, f->hero.r[2].y, f->hero.r[2].z}};
        st::VaultDismountDriverUpdate(*this);
        st::VaultDismountUpdate(p, *this);
        clips.clips.clear();
        st::VaultDismountCamera(d, f->dt, *this);
        clips.clips.clear();
    }
};

HostVaultDismount::HostVaultDismount(SwingAnim& anim) : m_(std::make_unique<Impl>(anim)) {}

HostVaultDismount::~HostVaultDismount() = default;

void HostVaultDismount::enter(uint32_t anim, float radius, uint8_t bits, const Vec3* dir, const VaultDismountFrame& f,
                              VaultDismountCamera& cam) {
    Impl& m = *m_;
    st::VaultDismountData q;
    std::memset(&q, 0, sizeof q);
    q.anim = anim;
    q.radius = radius;
    q.bits = bits & 3;
    if (dir) q.dir = *dir;
    std::memset(&m.p, 0, sizeof m.p);
    std::memset(&m.d, 0, sizeof m.d);
    m.sweeps = {};
    m.enterNow = f.now;
    m.active = true;
    m.begin(f, cam);
    st::VaultDismountDriverOnEnter(m.d, q, m);
    m.clips.clips.clear();
    st::VaultDismountOnEnter(m.p, q, m);
    m.clips.clips.clear();
}

bool HostVaultDismount::check(const VaultDismountFrame& f, VaultDismountHost& h, VaultDismountCamera& cam) {
    Impl& m = *m_;
    if (!m.active) throw std::logic_error("HostVaultDismount: check without an active state");
    m.begin(f, cam);
    m.h = &h;
    const bool left = st::VaultDismountCheckTransitions(m.d, m);
    m.clips.clips.clear();
    if (!left) return false;
    st::VaultDismountDriverOnExit(m.d, m);
    st::VaultDismountOnExit(m);
    m.active = false;
    return true;
}

void HostVaultDismount::leave(const VaultDismountFrame& f, VaultDismountHost& h, VaultDismountCamera& cam) {
    Impl& m = *m_;
    if (!m.active) throw std::logic_error("HostVaultDismount: leave without an active state");
    m.begin(f, cam);
    m.h = &h;
    st::VaultDismountDriverOnExit(m.d, m);
    st::VaultDismountOnExit(m);
    m.active = false;
}

HostScaledLedge::Motion HostVaultDismount::motion(const VaultDismountFrame& f, VaultDismountCamera& cam) {
    Impl& m = *m_;
    m.begin(f, cam);
    m.batches();
    return m.out;
}

}  // namespace msm2host
