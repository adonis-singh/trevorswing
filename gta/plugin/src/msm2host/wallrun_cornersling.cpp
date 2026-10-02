// HeroStateWallRunCornerSling on the host: its transition, processor and driver calls over the wall run host and the
// hero graph.
#include "wallrun_cornersling.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "camera.h"
#include "coords.h"
#include "graph_facing.h"
#include "msm2/animgraph.h"
#include "ported.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace wr = msm2::wallrun;

namespace {

constexpr uint32_t kRoll = 0x5f911068;
constexpr uint32_t kArmAngle = 0xd14282bf;  // 0x307b620("Arm_Angle", 0xedb88320)

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("wall run corner sling: ") + what + " is not reached on the host");
}

}  // namespace

struct HostWallRunCornerSling::Impl final : wr::WallRunCornerSlingTransitionCalls,
                                            wr::WallRunCornerSlingCalls,
                                            wr::WallRunCornerSlingLocalCalls {
    SwingAnim& anim;
    ag::Graph& graph;
    const WallRunTuning& t;
    WallRunCornerHost* h = nullptr;
    alignas(16) wr::WallRunCornerSlingLocal d{};
    alignas(16) wr::WallRunCornerSling p{};
    wr::WallRunCornerSlingData req{};
    bool blocked = false;
    Vec3 stick{};
    bool requested = false;
    bool on = false;
    // The web line at the corner ([cache+0x2e8]): one at a time, so its id is 1; its hand and world end.
    WebLine line{};
    bool lineRight = false;
    bool scheduled = false;  // the driver's camera batch, until its Unschedule

    Impl(SwingAnim& a, const WallRunTuning& tuning) : anim(a), graph(a.heroGraph()), t(tuning) {}

    const WallRunFrame& f() { return h->Frame(); }
    const ag::Instance& clip() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("wall run corner sling: layer 0 is empty");
        return *c;
    }
    // WallRunCornerSlingTransitionCalls
    bool Blocked() override { return blocked; }
    Vec3 Stick() override { return stick; }
    bool JumpAnalog() override { return f().input->analogAbove(kRoll, 0.0f); }
    bool JumpPressed() override { return f().input->pressed(kRoll, 0.3f); }
    uint32_t WallHandle() override { return 0; }  // the host's walls are not entities
    uint64_t WallRef(uint32_t handle) override { return handle; }
    // Entity space is world space for the host's walls.
    Vec3 ToEntity(const Vec3& v, uint32_t) override { return v; }
    Vec3 ToEntityRef(const Vec3& v, uint64_t) override { return v; }
    bool Request(const wr::WallRunCornerSlingData& q) override {
        req = q;
        requested = true;
        return true;
    }
    bool TmE38() override { return false; }
    void ConsumeJump() override { f().input->consume(kRoll, 0.0f, 0, false); }

    // Both sides
    uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }
    bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
    Vec3 MoverVelocity() override { return f().moverVel; }
    void SoundEvent(uint32_t) override {}  // STAND-IN: no event system on the host
    float TimeInState() override { return h->TimeInState(); }

    // WallRunCornerSlingCalls
    void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach on the host
    void ArmAngle(float a) override { graph.SetVar(kArmAngle, a); }
    void AnimRequest(uint32_t a) override { graph.Request(a, -1.0f); }
    void AnimRate(float rate) override { graph.SetRate(rate, 0); }
    // HeroMacroState vf10 / vf11 with bit 2, which the wall run states hold on the host (HostWallRun::probeFrame).
    void A8Enter() override {}
    void MoverFlagsSet() override { wallRunMoverFlags(f(), true); }
    // GTA has no meter [cache+0x180].
    bool HasMeter() override { return false; }
    float MeterAmount() override { return 0.0f; }
    void Meter(float) override { unreachable("the meter [cache+0x180]"); }
    const void* PlayingClip() override { return &clip(); }
    float ClipLength(const void* c) override { return static_cast<const ag::Instance*>(c)->duration; }
    float ConfigRange(const void* c, uint32_t hash) override {
        const auto e = graph.FirstEvent(*static_cast<const ag::Instance*>(c), hash);
        return e ? e->time : -1.0f;
    }
    bool AnimNearEnd(float s) override { return graph.NearEnd(s, 0); }
    // 0x28ccad0 out +0x14: the instance's whole root translation.
    Vec3 ClipRoot() override { return anim.rootMotion(clip(), 0.0f, 1e6f).t; }
    Vec3 ActorPosition() override { return row(f().hero, 3); }
    bool HasGraph() override { return true; }
    float LayerTime() override { return graph.LayerTime(0); }
    bool HasWebLines() override { return true; }
    bool HasCache80() override { return true; }
    void LineStart(uint32_t* id, bool right) override {
        *id = 1;
        lineRight = right;
        line = {};
    }
    void LineTarget(uint32_t, uint32_t, const Vec3& p) override { line = {true, p}; }
    void LineRelease(uint32_t* id) override {
        *id = 0;
        line = {};
    }
    const Mat4* ActorMatrix() override { return &f().hero; }
    Vec3 GraphVelocity() override { return anim.frameRoot(clip()).t; }
    uint8_t Facing(Vec3* fwd, const wr::FacingRequest& r) override {
        GraphFacing w{anim, graph, f().hero, f().dt};
        return msm2::anim::RequestFacing(r, fwd, w);
    }
    void Move(const Vec3& disp, const Vec3& fwd, uint8_t) override { h->MoverMove(disp, fwd); }
    void BaseExit() override {}
    void A8Exit() override {}
    void MoverFlagsClear() override { wallRunMoverFlags(f(), false); }
    void MoverWallDetach() override {}
    // The processor entered with the driver.
    float TimeInPhase() override { return h->TimeInState(); }

    // WallRunCornerSlingLocalCalls
    // cm+0xe64 is SwingCam +0x1cc (cm+0xc98).
    void CameraCorner(bool on) override { f().heroCamera->controller().swingcam.aim_off = on; }
    bool TryWallRun() override { return h->WallRunFrom(0); }
    wr::WallRunCornerData CornerJump() override { return t.cornerSling; }
    float HeroGravity() override { return h->Host().heroGravity(); }
    bool PlatformVelocity(Vec3*) override { return false; }
    bool RequestJump(const msm2::state::FallData& jd) override { return h->Host().jump(jd); }
    void BaseLocalExit() override {}
    float LayerPhase() override { return graph.LayerPhase(0); }
    void CameraHint(const wr::WallRunCornerCameraHint& hint) override {
        CornerCameraHint(*f().heroCamera, hint, f().now);
    }
    void Unschedule() override { scheduled = false; }
};

HostWallRunCornerSling::HostWallRunCornerSling(SwingAnim& anim, const WallRunTuning& tuning)
    : m_(std::make_unique<Impl>(anim, tuning)) {
    reset();
}
HostWallRunCornerSling::~HostWallRunCornerSling() = default;

void HostWallRunCornerSling::reset() {
    Impl& m = *m_;
    // No snapshot has CornerSling's state: its driver and processor bases are the wall run jump's, which share the
    // layout up to the wall handle, and its own fields start at zero.
    m.d = {};
    std::memcpy(&m.d, &m.t.jumpDrv, offsetof(wr::WallRunCornerSlingLocal, wall_handle));
    m.p = {};
    m.line = {};
    std::memcpy(&m.p, &m.t.jumpProc, offsetof(wr::WallRunCornerSling, wall_handle));
    m.requested = false;
    m.on = false;
    m.scheduled = false;
}

// The request's type id (u32 0xb24c0bc) is not read on the host.
bool HostWallRunCornerSling::request(const Vec3& velDir, const Vec3& dir, const Vec3& sling, bool blocked,
                                     const Vec3& stick, WallRunCornerHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run corner sling: request while in the state");
    m.h = &h;
    m.blocked = blocked;
    m.stick = stick;
    m.requested = false;
    return wr::TransitionCornerSling(velDir, dir, sling, false, 0, m) && m.requested;
}

bool HostWallRunCornerSling::requested() const { return m_->requested; }

void HostWallRunCornerSling::enter(WallRunCornerHost& h) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("wall run corner sling: enter without a request");
    m.h = &h;
    m.requested = false;
    m.on = true;
    m.scheduled = true;
    wr::CornerSlingLocalOnEnter(m.d, m.req, m);
    wr::CornerSlingOnEnter(m.p, m.req, m);
}

bool HostWallRunCornerSling::check(WallRunCornerHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run corner sling: check outside the state");
    m.h = &h;
    if (!wr::CornerSlingCheckTransitions(m.d, m.p, m.t.jumpTypeId, m, m)) return false;
    wr::CornerSlingLocalOnExit(m);
    wr::CornerSlingOnExit(m.p, m);
    m.on = false;
    return true;
}

void HostWallRunCornerSling::motion(WallRunCornerHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::CornerSlingUpdate(m.p, m);
}

void HostWallRunCornerSling::batch(WallRunCornerHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::CornerSlingRefresh(m.p, m);
    if (m.scheduled) wr::CornerSlingCamera(m.d, m);
}

bool HostWallRunCornerSling::active() const { return m_->on; }

WebLine HostWallRunCornerSling::line(int hand) const { return m_->lineRight == (hand == 1) ? m_->line : WebLine{}; }

}  // namespace msm2host
