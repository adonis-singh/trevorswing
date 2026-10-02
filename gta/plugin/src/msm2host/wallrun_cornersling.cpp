// HeroStateWallRunCornerSling on the host: its transition, processor and driver calls over the wall run host and the
// hero graph.
#include "wallrun_cornersling.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "coords.h"
#include "msm2/anim_facing.h"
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
    bool scheduled = false;  // the driver's camera batch, until its Unschedule

    // 0x28c8f30's graph reads on the host graph's layer 0.
    struct FacingW final : msm2::anim::FacingWorld {
        Impl& m;
        msm2::anim::ClipClock clock{};
        explicit FacingW(Impl& i) : m(i) {}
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
        msm2::Quat ClipRoot(float t0, float t1) override {
            const ag::Instance* c = m.graph.Current(0);
            return c ? m.anim.rootMotion(*c, t0, t1).q : msm2::Quat{0, 0, 0, 1};
        }
        msm2::Quat RootToEnd() override { unreachable("0x28ccbe0 without the graph +0x48 hold"); }
        msm2::Quat FrameRoot() override { return m.frameRoot().q; }
    } facing{*this};

    Impl(SwingAnim& a, const WallRunTuning& tuning) : anim(a), graph(a.heroGraph()), t(tuning) {}

    const WallRunFrame& f() { return h->Frame(); }
    const ag::Instance& clip() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("wall run corner sling: layer 0 is empty");
        return *c;
    }
    // Graph +0x538 record (rotation +0x53c, translation +0x54c): layer 0's root motion over this frame's step, the
    // translation in the root's frame at the step's start (testset swing_walls' sling: 4.94 m along vel_dir and
    // 5.46 m along sling, the gains' 5 m each; clip space gives -2.8 m and 1.9 m on the host).
    ag::Graph::RootPose frameRoot() const {
        const ag::Instance& c = clip();
        const float t0 = c.prevPhase * c.duration, t1 = c.Time();
        if (t1 < t0) throw std::logic_error("wall run corner sling: the clip wrapped");
        ag::Graph::RootPose r = anim.rootMotion(c, t0, t1);
        const msm2::Quat q0 = anim.rootMotion(c, 0.0f, t0).q;
        r.t = msm2::Rotate(r.t, {-q0.x, -q0.y, -q0.z, q0.w});
        return r;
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
    void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach or flags on the host
    void ArmAngle(float a) override { graph.SetVar(kArmAngle, a); }
    void AnimRequest(uint32_t a) override { graph.Request(a, -1.0f); }
    void AnimRate(float rate) override { graph.SetRate(rate, 0); }
    // HeroMacroState vf10 / vf11 with bit 2, which the wall run states hold on the host (HostWallRun::probeFrame).
    void A8Enter() override {}
    void MoverFlagsSet() override {}
    // STAND-IN: no HeroCameraManager, so no 180 camera and its fov is not read.
    bool HasCamera180() override { return false; }
    float CameraFov() override { return 0.0f; }
    void CameraCorner(float) override { unreachable("the 180 camera"); }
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
    // STAND-IN: no web line system, so the line at the corner is never shot.
    bool HasWebLines() override { return false; }
    bool HasCache80() override { return true; }
    void LineStart(uint32_t*, bool) override { unreachable("web line start"); }
    void LineTarget(uint32_t, uint32_t, const Vec3&) override { unreachable("web line target"); }
    void LineRelease(uint32_t*) override { unreachable("web line release"); }
    const Mat4* ActorMatrix() override { return &f().hero; }
    Vec3 GraphVelocity() override { return frameRoot().t; }
    uint8_t Facing(Vec3* fwd, const wr::FacingRequest& r) override {
        return msm2::anim::RequestFacing(r, fwd, facing);
    }
    void Move(const Vec3& disp, const Vec3& fwd, uint8_t) override { h->MoverMove(disp, fwd); }
    void BaseExit() override {}
    void A8Exit() override {}
    void MoverFlagsClear() override {}
    void MoverWallDetach() override {}
    // The processor entered with the driver.
    float TimeInPhase() override { return h->TimeInState(); }

    // WallRunCornerSlingLocalCalls
    void CameraCorner(bool) override {}  // STAND-IN: no camera manager +0xe64 or hint on the host
    bool TryWallRun() override { return h->CornerWallRun(); }
    wr::WallRunCornerData CornerJump() override { return t.cornerSling; }
    float HeroGravity() override { return h->Host().heroGravity(); }
    bool PlatformVelocity(Vec3*) override { return false; }
    bool RequestJump(const msm2::state::FallData& jd) override { return h->Host().jump(jd); }
    void BaseLocalExit() override {}
    float LayerPhase() override { return graph.LayerPhase(0); }
    void CameraHint(const wr::WallRunCornerCameraHint&) override {}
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

}  // namespace msm2host
