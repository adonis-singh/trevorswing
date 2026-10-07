#include "actor_events.h"
#include "slingshot.h"

#include <cmath>
#include <cstring>
#include <stdexcept>

#include "graph_facing.h"
#include "msm2/anim_facing.h"
#include "msm2/buttons.h"
#include "msm2/web_aim.h"
#include "perks.h"
#include "ported.h"
#include "scaledledge_base.h"
#include "swing_anim_graph.h"

namespace msm2host {

namespace ab = msm2::abilities;
namespace ag = msm2::animgraph;
namespace z = msm2::zip;

namespace {
constexpr uint32_t kActJump = 0xd69724b0;
Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
}  // namespace

struct HostSlingshot::Impl {
    ab::SlingshotConfig cfg;
    SwingAnim& anim;
    ag::Graph& graph;
    const SlingshotFrame* f = nullptr;
    SlingshotHost* h = nullptr;
    ab::SlingshotLocal d{};
    ab::SlingshotProc p{};
    ab::SlingshotTD td{};
    bool active = false;
    float time = 0;  // State_TimeInPhase 0x3673d20(p, 0)
    Mat4 pose{};
    // HeroWebShooterManager [cache+0x1f8] +0xd4 aim state. The zip keeps its own copy (HostZip): both states reset it
    // on entry (flags bit 0) and set the yaw limits before every update, and nothing writes the pitch limits.
    msm2::webline::AimState aim;

    Impl(const ab::SlingshotConfig& c, SwingAnim& a) : cfg(c), anim(a), graph(a.heroGraph()) {}

    struct Transition final : ab::SlingshotTransitionEnv {
        Impl& m;
        z::ZipTDWorld* w = nullptr;
        bool requested = false;
        explicit Transition(Impl& i) : m(i) {}
        const z::ZipEntry* Target() override { return w->Target(); }
        bool ZipPointEntity(const uint32_t handle[2]) override { return w->ZipPointEntity(handle); }
        bool ZipPointFrame(const uint32_t handle[2], float t, Mat4& mat, Vec3& local) override {
            return w->ZipPointFrame(handle, t, mat, local);
        }
        uint64_t AttachHandle(uint32_t id) override { return w->AttachHandle(id); }
        ab::EntityTransform AttachEntity(uint32_t id) override { return w->AttachEntity(id); }
        uint32_t Random() override { return w->Random(); }
        bool ActionDown(uint32_t action) override { return m.f->input->down(action, true); }
        bool CombatBlocked() override { return false; }  // STAND-IN: no combat component on the host
        uint8_t TargetingZipComp() override { return m.f->zipComp; }
        bool Perk() override { return m.f->perks->has(Perk::SlingshotLaunch); }
        Mat4 EntityWorld(uint32_t) override { throw std::logic_error("zip-to-perch slingshot entity on the host"); }
        bool JumpHeld() override {
            return msm2::input::ButtonHeld(m.f->input->cache(), kActJump, 0.2f, -1.0f, false, false, m.f->input->now());
        }
        void Rumble() override {}  // STAND-IN: no rumble
        void Tracker88(uint32_t handle[2], float* param) override {
            const uint8_t* t = reinterpret_cast<const uint8_t*>(m.f->tracker);
            std::memcpy(handle, t + 0x88, 8);
            std::memcpy(param, t + 0x90, 4);
        }
        bool Request(const ab::SlingshotTD& r) override {
            m.td = r;
            requested = true;
            return true;
        }
    } transition{*this};

    // STAND-IN for the rumble, sound and the base state OnEnter.
    struct Enter final : ab::SlingshotEnterEnv {
        Impl& m;
        explicit Enter(Impl& i) : m(i) {}
        void BaseEnter() override {}
        Vec3 ActorPosition() override { return pos(m.pose); }
        void Rumble() override {}
        // 0x1063030 returns at once without the camera's moving surface (cm+0x310): the host has no MSM2 platforms.
        void CameraHold() override {}
        void CameraBlendIn(const ab::SlingshotConfig& c) override {
            m.f->camera->blockIn(cameraFloat(c, 0x1e0), cameraFloat(c, 0x1e4), inverseTime(cameraFloat(c, 0x1e8)));
        }
        void EnterSound() override { sendActorEvent(0xc05fd6bc); }
    } enterEnv{*this};

    static float cameraFloat(const ab::SlingshotConfig& c, size_t off) {
        float v;
        std::memcpy(&v, reinterpret_cast<const uint8_t*>(&c) + off, 4);
        return v;
    }
    static float inverseTime(float t) { return std::fabs(t) > 1e-10f ? 1.0f / t : 0.0f; }

    struct Step final : ab::SlingshotStepEnv {
        Impl& m;
        explicit Step(Impl& i) : m(i) {}
        bool ActionDown(uint32_t action) override { return m.f->input->down(action, false); }
        const ab::PerkModifier* FastChargePerk() override { return m.f->perks->slingshotFastCharge(); }
        float Axis(uint32_t action) override { return m.f->input->value(action); }
        Vec3 ActorPosition() override { return pos(m.pose); }
        uint32_t AimViewRequest(const Vec3& aim) override {
            msm2::camera::CameraSettleDesc d{};
            d.dir = aim;
            d.acc = 1080.0f;
            d.dec = d.vmax = 540.0f;
            d.tolerance = 3.0f;
            d.min_active = d.timer = -1.0f;
            d.delay = 2.0f;
            d.flags = 2;
            return m.f->camera->settle(d);
        }
        void AimViewUpdate(uint32_t h, const Vec3& aim) override { m.f->camera->settleDir(h, aim); }
    } stepEnv{*this};

    struct Check final : ab::SlingshotCheckEnv {
        Impl& m;
        explicit Check(Impl& i) : m(i) {}
        bool ChargeBoostPerk() override { return m.f->perks->has(Perk::TraversalChargeBoost); }
        void TrackerReset() override { msm2::tracker::SetFallMode(*m.f->tracker, *m.f->trackerHost, 0, 0, false); }
        void TrackerLaunch(const Vec3& vel) override {
            msm2::tracker::MomentumReward(*m.f->tracker, *m.f->trackerHost, *m.f->momentum, vel, vel);
        }
        void Lockout(float t) override { m.h->zipLockout(t); }
        bool RequestSwingJump(const Vec3& vel, const msm2::state::SwingJumpData& jd) override {
            return m.h->swingJump(vel, jd);
        }
        void LaunchSound() override { sendActorEvent(0xb2d0c359); }  // HeroSlingshotPlantLaunchEvent
        void ReleaseBlend(float a, float b) override {
            msm2::tracker::SetReleaseBlend(*m.f->tracker, *m.f->trackerHost, a, b);
        }
        void MomentumReward(float boost, float cap, float decay, float retrigger) override {
            msm2::tracker::MomentumBoost(*m.f->tracker, *m.f->trackerHost, *m.f->momentum, boost, cap, decay,
                                         retrigger);
        }
        void AeroReward(float add, float max, float delay) override {
            msm2::tracker::AeroReward(*m.f->tracker, m.f->aeroMeterMax, add, max, delay);
        }
        bool Ready() override { return ab::SlingshotReady(m.p); }
        bool TransitionBeamIdle(float) override { throw std::logic_error("slingshot beam-idle exit from the ground"); }
        bool TransitionIdle() override { return m.h->idle(); }
    } checkEnv{*this};

    // STAND-IN for the base state OnExit, rumble and sound.
    struct Exit final : ab::SlingshotExitEnv {
        Impl& m;
        explicit Exit(Impl& i) : m(i) {}
        void BaseExit() override {}
        bool HasRumble() override { return false; }
        void RumbleStop() override {}
        void RumbleRelease() override {}
        bool HasCamera() override { return true; }
        void CameraRelease() override { m.f->camera->release(); }
        void CameraBlendOut(const ab::SlingshotConfig& c) override {
            m.f->camera->blockOut(cameraFloat(c, 0x1ec), cameraFloat(c, 0x1f0), inverseTime(cameraFloat(c, 0x1f4)),
                                  0.01f);
        }
        void CameraShake() override { m.f->camera->shake(); }
        void CancelSound() override { sendActorEvent(0x6cf989ce); }  // HeroSlingshotPlantCancelEvent
    } exitEnv{*this};

    struct Proc final : ab::SlingshotProcEnv {
        Impl& m;
        uint64_t clip = 0;  // the last requested clip
        explicit Proc(Impl& i) : m(i) {}
        void BaseEnter() override {}  // STAND-IN: base processor OnEnter / OnExit
        void BaseExit() override {}
        uint32_t HandleId(const uint32_t h[2]) override {
            if (h[0] | h[1]) throw std::logic_error("slingshot entity handle on the host");
            return 0;
        }
        uint32_t MacroSet(uint32_t) override { return 0; }  // STAND-IN: Ported::macro() reports the state's bits
        void MacroClear(uint32_t) override {}
        void MoverFlags(bool b0, bool b7, bool b5) override { MoverProcFlags(m.f->moverImage, b0, b7, b5); }
        void RiderAttach(uint32_t id) override {
            if (id) throw std::logic_error("slingshot rider entity on the host");
        }
        void RiderDetach() override {}  // no rider component on the host's hero
        void GraphReset() override { m.graph.Restart(0); }
        uint64_t RequestClip(uint32_t anim, float blend) override { return clip = m.graph.Request(anim, blend); }
        float ClipLength(uint64_t h) override {
            const ag::Instance* in = m.graph.ByHandle(uint32_t(h));
            return in ? in->duration : 1.0f;
        }
        void SetRate(float rate) override { m.graph.SetRate(rate, 0); }
        // The requested clip's event 0xc2b52c3b (0x3256dd0); the line asset stays 0 (the plugin draws plain lines).
        bool LineEvent(float* t, uint64_t* asset) override {
            const auto e = m.graph.FirstEvent(*m.graph.ByHandle(uint32_t(clip)), 0xc2b52c3b);
            if (!e) return false;
            *t = e->time;
            *asset = WebLineRopeOf(*e->ev);
            return true;
        }
        bool NearEnd(float thr) override { return m.graph.NearEnd(thr, 0); }
        float LayerLength() override { return m.graph.LayerDuration(0); }
        void SetGraphFloat(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
        void LookAtReset() override { m.aim.flags |= 1; }  // 0x1160dc0
        void LookAtLimits(float lo, float hi) override {   // 0x1160dd0
            m.aim.yawMin = lo;
            m.aim.yawMax = hi;
        }
        // 0x11618b0 -> 0x11618c0 (chest 1): Direction_Yaw / Direction_Pitch / Aim_Horizontal / Aim_Vertical toward
        // the anchors, which the charge classes blend on.
        void LookAt(float dt, const Vec3& target) override {
            msm2::webline::AimUpdate(m.aim, m.pose, target, dt, true, m.graph);
        }
        Vec3 ActorPosition() override { return pos(m.pose); }
        Mat4 HeroMatrix() override { return m.pose; }
        bool BeamComponentPoint(uint32_t id, float, Vec3*) override {
            if (id) throw std::logic_error("slingshot beam entity on the host");
            return false;
        }
        bool BeamZipPointFrame(uint32_t, float, Mat4&, Vec3&) override { return false; }
        uint8_t Facing(Vec3* facing, const msm2::wallrun::FacingRequest& r) override {
            GraphFacing w{m.anim, m.graph, m.pose, m.f->dt};
            return msm2::anim::RequestFacing(r, facing, w);
        }
        // STAND-IN for HeroState_Move 0x119e880: the displacement and, with face, the facing at once.
        void HeroMove(const Vec3& disp, const Vec3& facing, bool face) override {
            const Vec3 p = pos(m.pose) + disp;
            if (face) {
                const msm2::Mat3 rot = msm2::BasisFromDir(facing, {0.0f, 1.0f, 0.0f});
                for (int i = 0; i < 3; i++) m.pose.r[i] = {rot.r[i].x, rot.r[i].y, rot.r[i].z, 0.0f};
            }
            m.pose.r[3] = {p.x, p.y, p.z, 1.0f};
        }
        bool AnchorFollow(uint32_t id, Vec3*, uint32_t*) override {
            if (id) throw std::logic_error("slingshot anchor entity on the host");
            return false;
        }
        void WebLines(bool) override {}
        void WebLinesFire(float) override { ab::SlingshotLinesFire(m.p, m.time, *m.f->lines); }
        bool HasLineSystem() override { return true; }
        void LineRelease(uint32_t* h) override { m.f->lines->Release(h); }
    } procEnv{*this};

    void leave(bool next) {
        ab::SlingshotOnExit(d, next, cfg, exitEnv);
        ab::SlingshotProcOnExit(p, procEnv);
        active = false;
    }
};

HostSlingshot::HostSlingshot(const ab::SlingshotConfig& cfg, SwingAnim& anim)
    : m_(std::make_unique<Impl>(cfg, anim)) {}
HostSlingshot::~HostSlingshot() = default;

void HostSlingshot::reset() {
    m_->active = false;
    m_->transition.requested = false;
}

bool HostSlingshot::request(const SlingshotFrame& f, uint8_t (&zt)[0x64], z::ZipTDWorld& w) {
    Impl& m = *m_;
    m.f = &f;
    m.transition.w = &w;
    m.transition.requested = false;
    return ab::TransitionSlingshot(*f.tm, zt, 0, m.transition) && m.transition.requested;
}

void HostSlingshot::enter(const SlingshotFrame& f) {
    Impl& m = *m_;
    m.f = &f;
    m.pose = f.hero;
    m.d = {};
    m.p = {};
    m.time = 0;
    ab::SlingshotProcOnEnter(m.p, m.td, m.procEnv);
    ab::SlingshotOnEnter(m.d, m.td, m.cfg, m.enterEnv);
    m.active = true;
}

bool HostSlingshot::frame(const SlingshotFrame& f, bool entry, SlingshotHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    if (!entry && ab::SlingshotCheckTransitions(m.d, m.cfg, m.checkEnv)) {
        m.leave(true);
        return false;
    }
    if (!entry) m.time += f.dt;
    h.animAdvance();
    ab::SlingshotStep(m.d, m.cfg, f.dt, m.stepEnv);
    ab::SlingshotProcUpdate(m.p, f.dt, m.procEnv);
    return true;
}

void HostSlingshot::leave(const SlingshotFrame& f, SlingshotHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.leave(true);
}

bool HostSlingshot::active() const { return m_->active; }
const Mat4& HostSlingshot::pose() const { return m_->pose; }
const ab::SlingshotLocal& HostSlingshot::local() const { return m_->d; }
const ab::SlingshotProc& HostSlingshot::processor() const { return m_->p; }

}  // namespace msm2host
