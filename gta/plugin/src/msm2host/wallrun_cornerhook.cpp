// HeroStateWallRunCornerHook on the host: its processor and driver calls over the wall run host and the hero graph.
#include "wallrun_cornerhook.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "camera.h"
#include "msm2/animgraph.h"
#include "ported.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace wr = msm2::wallrun;

namespace {

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("wall run corner hook: ") + what + " is not reached on the host");
}

}  // namespace

void CornerCameraHint(HostCamera& cam, const wr::WallRunCornerCameraHint& hint, double time) {
    cam::CameraSettleDesc d{};
    d.dir = hint.dir;
    d.acc = hint.f0c, d.dec = hint.f10, d.vmax = hint.f14, d.tolerance = hint.f18;
    d.yaw_off_max = hint.f1c, d.pitch_off_max = hint.f20[0], d.off_rate = hint.f20[1];
    d.min_active = hint.f20[2], d.delay = hint.f20[3], d.timer = hint.f30;
    d.flags = hint.f34;
    d.mode = int32_t(hint.f40);
    cam.settleSlot(0, d, time);
}

struct HostWallRunCornerHook::Impl final : wr::WallRunCornerHookCalls, wr::WallRunCornerHookLocalCalls {
    ag::Graph& graph;
    const WallRunTuning& t;
    WallRunCornerHost* h = nullptr;
    alignas(16) wr::WallRunCornerHookLocal d{};
    alignas(16) wr::WallRunCornerHook p{};
    wr::WallRunCornerHookData req{};
    bool requested = false;
    bool on = false;
    // The web line at the corner ([cache+0x2e8]): one at a time, so its id is 1; its hand and world end.
    WebLine line{};
    bool lineRight = false;
    bool scheduled = false;  // the driver's camera batch, until its Unschedule

    Impl(SwingAnim& a, const WallRunTuning& tuning) : graph(a.heroGraph()), t(tuning) {}

    const WallRunFrame& f() { return h->Frame(); }
    static const ag::Instance& instance(const void* c) { return *static_cast<const ag::Instance*>(c); }

    // Both sides
    float TimeInState() override { return h->TimeInState(); }

    // WallRunCornerHookCalls
    const Mat4* ActorMatrix() override { return &f().hero; }
    // The clip is the probe instance (it lives until the next Graph::Advance).
    const void* ClipFind(uint32_t a) override { return &graph.Probe(a); }
    float ClipLength(const void* c) override { return instance(c).duration; }
    float ConfigRange(const void* c, uint32_t hash) override {
        const auto e = graph.FirstEvent(instance(c), hash);
        return e ? e->time : -1.0f;
    }
    void AnimRequest(uint32_t a) override { graph.Request(a, -1.0f); }
    void AnimRate(float rate) override { graph.SetRate(rate, 0); }
    bool HasGraph() override { return true; }
    float LayerTime() override { return graph.LayerTime(0); }
    // HeroMacroState vf10 / vf11 with bit 2, which the wall run states hold on the host (HostWallRun::probeFrame).
    void A8Enter() override {}
    void A8Exit() override {}
    void MoverFlagsSet() override { wallRunMoverFlags(f(), true); }
    void MoverFlagsClear() override { wallRunMoverFlags(f(), false); }
    void BaseExit() override {}
    void Move(const Vec3& disp, const Vec3& facing) override { h->MoverMove(disp, facing); }
    bool HasCache80() override { return true; }
    bool HasWebLines() override { return true; }
    void LineStart(uint32_t* id, bool right) override {
        *id = 1;
        lineRight = right;
        line = {};
    }
    void LineTarget(uint32_t, const Vec3& p) override { line = {true, p}; }
    void LineRelease(uint32_t* id) override {
        *id = 0;
        line = {};
    }

    // WallRunCornerHookLocalCalls
    bool TryWallRun() override { return h->WallRunFrom(0); }
    wr::WallRunCornerData CornerJump() override { return t.cornerSling; }
    float HeroGravity() override { return h->Host().heroGravity(); }
    bool RequestJump(const msm2::state::FallData& jd) override { return h->Host().jump(jd); }
    void BaseLocalExit() override {}
    // cm+0xe64 is SwingCam +0x1cc (cm+0xc98).
    void CameraCorner(bool on) override { f().heroCamera->controller().swingcam.aim_off = on; }
    Mat4 CameraMatrix() override { return f().camera; }
    void CameraHint(const wr::WallRunCornerCameraHint& hint) override {
        CornerCameraHint(*f().heroCamera, hint, f().now);
    }
    void Unschedule() override { scheduled = false; }
};

HostWallRunCornerHook::HostWallRunCornerHook(SwingAnim& anim, const WallRunTuning& tuning)
    : m_(std::make_unique<Impl>(anim, tuning)) {
    reset();
}
HostWallRunCornerHook::~HostWallRunCornerHook() = default;

void HostWallRunCornerHook::reset() {
    Impl& m = *m_;
    // No snapshot has CornerHook's state: its driver and processor bases are the wall run jump's, which share the
    // layout, and its own fields start at zero.
    m.d = {};
    std::memcpy(&m.d, &m.t.jumpDrv, offsetof(wr::WallRunCornerHookLocal, tm) + sizeof m.d.tm);
    m.p = {};
    m.line = {};
    std::memcpy(&m.p, &m.t.jumpProc, offsetof(wr::WallRunCornerHook, from_dir));
    m.requested = false;
    m.on = false;
    m.scheduled = false;
}

void HostWallRunCornerHook::request(const wr::WallRunCornerHookRequest& q) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run corner hook: request while in the state");
    // The request's type id (u32 0xb25da1c) is not read on the host.
    m.req = wr::NewCornerHookData(0);
    m.req.point = q.point;
    m.req.normal = q.dir;
    m.req.vel_dir = q.vel_dir;
    m.req.cam_dir = q.cam_dir;
    m.req.speed = q.f54;
    m.requested = true;
}

bool HostWallRunCornerHook::requested() const { return m_->requested; }

void HostWallRunCornerHook::enter(WallRunCornerHost& h) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("wall run corner hook: enter without a request");
    m.h = &h;
    m.requested = false;
    m.on = true;
    m.scheduled = true;
    wr::CornerHookLocalOnEnter(m.d, m.req, m);
    wr::CornerHookOnEnter(m.p, m.req, m);
}

bool HostWallRunCornerHook::check(WallRunCornerHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run corner hook: check outside the state");
    m.h = &h;
    if (!wr::CornerHookCheckTransitions(m.d, m.p, m.t.jumpTypeId, m, m)) return false;
    wr::CornerHookLocalOnExit(m.d, m);
    wr::CornerHookOnExit(m.p, m);
    m.on = false;
    return true;
}

void HostWallRunCornerHook::motion(WallRunCornerHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::CornerHookUpdate(m.p, h.Frame().dt, m);
}

void HostWallRunCornerHook::batch(WallRunCornerHost& h) {
    Impl& m = *m_;
    m.h = &h;
    if (m.scheduled) wr::CornerHookCamera(m.d, m);
}

bool HostWallRunCornerHook::active() const { return m_->on; }

WebLine HostWallRunCornerHook::line(int hand) const { return m_->lineRight == (hand == 1) ? m_->line : WebLine{}; }

}  // namespace msm2host
