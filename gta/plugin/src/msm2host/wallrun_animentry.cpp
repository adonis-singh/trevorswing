// HeroStateWallRunAnimEntry on the host: its processor and driver calls over the wall run host and the hero graph.
#include "wallrun_animentry.h"

#include <cstring>
#include <stdexcept>

#include "camera.h"
#include "coords.h"
#include "msm2/animgraph.h"
#include "ported.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace wr = msm2::wallrun;

namespace {

constexpr uint32_t kAnimEntryClip = 0x2b2ad57;  // ToLedge CheckTransitions 0x1432800 sets it on the request

}  // namespace

struct HostWallRunAnimEntry::Impl final : wr::WallRunAnimEntryCalls, wr::WallRunAnimEntryLocalCalls {
    SwingAnim& anim;
    ag::Graph& graph;
    const WallRunTuning& t;
    WallRunAnimToHost* h = nullptr;
    alignas(16) wr::WallRunAnimEntryLocal d{};
    alignas(16) wr::WallRunAnimEntry p{};
    wr::WallRunAnimEntryRequest req{};
    bool requested = false;
    bool on = false;

    Impl(SwingAnim& a, const WallRunTuning& tuning) : anim(a), graph(a.heroGraph()), t(tuning) {}

    const WallRunFrame& f() { return h->Frame(); }
    HostCamera& cam() { return *f().heroCamera; }
    const ag::Instance& clip() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("wall run anim entry: layer 0 is empty");
        return *c;
    }
    msm2::launch::RootDelta root(float t0, float t1) const {
        const ag::Graph::RootPose r = anim.rootMotion(clip(), t0, t1);
        return {r.q, r.t};
    }

    // Both sides
    uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }
    bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
    float AnimLength() override { return graph.LayerDuration(0); }
    float AnimTime() override { return graph.LayerTime(0); }
    float ActorEvent(uint32_t hash) override {
        const auto e = graph.FirstEvent(clip(), hash);
        return e ? e->time : -1.0f;
    }
    // 0x1414080: the wall run config's +0xb0.
    float HandReach() override {
        float v;
        std::memcpy(&v, reinterpret_cast<const uint8_t*>(&t.run) + 0xb0, 4);
        return v;
    }
    const Mat4* ActorMatrix() override { return &f().hero; }

    // WallRunAnimEntryCalls
    void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach on the host
    void MoverFlagsSet() override { wallRunMoverFlags(f(), true); }
    void ExitA8() override {}
    void MoverWallDetach() override {}
    void MoverFlagsClear() override { wallRunMoverFlags(f(), false); }
    float ActorScaleZ() override { return 1.0f; }  // the host's hero has no scale
    void WallInfo(const Vec3& n, const Vec3& v) override { h->Host().trackerWallInfo(n, v, nullptr); }
    void AnimRequest(uint32_t a) override { graph.Request(a, -1.0f); }
    msm2::launch::RootDelta FrameRoot() override {
        const ag::Graph::RootPose r = anim.frameRoot(clip());
        return {r.q, r.t};
    }
    void PlayingClip(float* length, float* phase) override {
        const ag::Instance& c = clip();
        *length = c.duration;
        *phase = c.prevPhase;
    }
    msm2::launch::RootDelta Root(float t0, float t1) override { return root(t0, t1); }
    void Move(const Vec3& disp, const Vec3& facing) override { h->MoverMove(disp, facing); }

    // WallRunAnimEntryLocalCalls
    bool RequestWallRun(const wr::WallRunReentry& q) override { return h->RequestWallRun(q); }
    float TimeInState() override { return h->TimeInState(); }
    bool CacheActionHeld(uint32_t hash) override { return h->CacheActionHeld(hash); }
    Vec3 StickWorld(float* mag, float* angle) override { return h->StickWorld(mag, angle); }
    void AbilityLock() override { h->Host().lock(true); }
    void CameraEnterFlags() override {
        cam().targetState().src.flags |= 0x80;
        cam().targetMode(1, 2);
    }
    void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) override {
        h->ProbeSetWall(point, normal, disp);
    }
    void Cache2d8Enter() override {}
    void BaseExit() override {}
    void AbilityUnlock() override { h->Host().lock(false); }
    void Cache2d8Exit() override {}
    Vec3 CameraPoint() override { return row(cam().target().mat, 3); }
    void CameraBack(const Vec3& back) override {
        const uint16_t off = 0;
        std::memcpy(cam().managerBytes() + 0x13c, &back, sizeof back);
        std::memcpy(cam().managerBytes() + 0x148, &off, sizeof off);
    }
    float Clearance() override { return h->WallProbe().clearance; }
    void Feet(const Vec3& v) override { wallRunFeet(f(), v); }
    void RegisterEvent() override {}    // batch() runs the event each frame
    void CameraHintClear() override { std::memset(cam().managerBytes() + 0x13c, 0, 0xc); }
    void ManagerExit(float t) override { wallRunManagerExit(f(), t); }
    void CameraMove(const Vec3& target) override { f().cameraTarget->at(target, 0); }
    const wr::WallRunAnimEntry& Remote() override { return p; }
    // The processor entered with the driver.
    float RemoteTimeInPhase() override { return h->TimeInState(); }
    float TmF7d4() override { return f().tm->f7d4; }
    bool Fall() override { return h->Host().fall({0.0f, 0.0f, 0.0f}); }
};

HostWallRunAnimEntry::HostWallRunAnimEntry(SwingAnim& anim, const WallRunTuning& tuning)
    : m_(std::make_unique<Impl>(anim, tuning)) {
    reset();
}
HostWallRunAnimEntry::~HostWallRunAnimEntry() = default;

void HostWallRunAnimEntry::reset() {
    Impl& m = *m_;
    // The driver and processor bases are the wall run jump's from the tuning snapshot, which share the layout; the
    // state's own fields start at zero.
    m.d = {};
    std::memcpy(&m.d, &m.t.jumpDrv, offsetof(wr::WallRunAnimEntryLocal, reenter_handle));
    m.p = {};
    std::memcpy(&m.p, &m.t.jumpProc, offsetof(wr::WallRunAnimEntry, to_local) + sizeof(Mat4));
    m.requested = false;
    m.on = false;
}

// The ctor 0x140ee00 and the setter 0x14140a0 (entity space, which is world space for the host's walls); the type
// id [0xb25d11c] is not read on the host.
bool HostWallRunAnimEntry::request(const Vec3& point, const Vec3& normal, uint32_t handle) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run anim entry: request while in the state");
    m.req = wr::NewAnimEntryRequest(0);
    m.req.wall_ref = handle;
    m.req.point = point;
    m.req.normal = normal;
    m.req.anim = kAnimEntryClip;
    m.requested = true;
    return true;
}

bool HostWallRunAnimEntry::requested() const { return m_->requested; }

void HostWallRunAnimEntry::enter(WallRunAnimToHost& h) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("wall run anim entry: enter without a request");
    m.h = &h;
    m.requested = false;
    m.on = true;
    wr::AnimEntryDriverOnEnter(m.d, m.req, m);
    wr::AnimEntryOnEnter(m.p, m.req, m);
}

bool HostWallRunAnimEntry::check(const wr::WallRunReentryTm& tm, WallRunAnimToHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run anim entry: check outside the state");
    m.h = &h;
    if (!wr::AnimEntryDriverCheckTransitions(m.d, h.WallProbe(), tm, m)) return false;
    leave(h);
    return true;
}

void HostWallRunAnimEntry::leave(WallRunAnimToHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run anim entry: leave outside the state");
    m.h = &h;
    wr::AnimEntryDriverOnExit(m);
    wr::AnimEntryOnExit(m);
    m.on = false;
}

void HostWallRunAnimEntry::motion(WallRunAnimToHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::AnimEntryUpdate(m.p, h.Frame().dt, m);
}

void HostWallRunAnimEntry::batch(WallRunAnimToHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::AnimEntryDriverUpdate(m.d, h.WallProbe(), m);
    wr::AnimEntryRefresh(m.p, m);
    wr::AnimEntryDriverRefresh(m.d, m);
    wr::AnimEntryDriverEvent(m.d, h.Frame().dt, m);
}

Vec3 HostWallRunAnimEntry::probeNormal(WallRunAnimToHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::AnimEntryFrames(m.p, m);
    return m.p.normal;
}

bool HostWallRunAnimEntry::active() const { return m_->on; }

}  // namespace msm2host
