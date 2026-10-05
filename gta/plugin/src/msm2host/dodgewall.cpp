// HeroStateDodgeToWall on the host (dodgewall.h).
#include "dodgewall.h"

#include <stdexcept>
#include <string>

#include "graph_facing.h"
#include "msm2/anim_warp.h"
#include "msm2/animgraph.h"
#include "msm2/state_air.h"
#include "msm2/state_direction.h"
#include "wallprobe.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace mv = msm2::mover;
namespace st = msm2::state;
using msm2::Quat;

namespace {

constexpr uint32_t kCombatLocation = 0x3b8958d4;  // the graph tag 0xfbb0a0 sets

[[noreturn]] void unhosted(const char* what) {
    throw std::logic_error(std::string("HeroStateDodgeToWall: ") + what + " is not hosted");
}

Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace

struct HostDodgeToWall::Impl final : st::DodgeToWallProcCalls, st::DodgeToWallDriverCalls {
    SwingAnim& anim;
    ag::Graph& graph;
    const st::DodgeConfig& config;
    alignas(16) st::DodgeToWallProc p{};
    alignas(16) st::DodgeToWallDriver d{};
    const DodgeWallFrame* f = nullptr;
    DodgeWallHost* h = nullptr;
    bool driverSide = false;  // BaseOnExit's object

    Impl(SwingAnim& a, const st::DodgeConfig& c) : anim(a), graph(a.heroGraph()), config(c) {}

    // 0x28c7f70's graph reads on the host graph's layer 0 (as HostWallRunRangedEntry's, with the graph's hold bit).
    struct WarpW final : msm2::anim::WarpWorld {
        Impl& m;
        msm2::anim::ClipClock clock{};
        explicit WarpW(Impl& i) : m(i) {}
        Mat4 ActorMatrix() override { return m.f->hero; }
        Mat4 ActorTransform() override { return m.f->hero; }
        float Dt() override { return m.f->dt; }
        const msm2::anim::ClipClock* Clip() override {
            const ag::Instance* c = m.graph.Current(0);
            if (!c) return nullptr;
            clock = {c->prevPhase, c->phase, c->duration};
            return &clock;
        }
        bool RootHold() override { return (m.graph.flags48 & 2) != 0; }
        Quat ClipRoot(float t0, float t1) override {
            const ag::Instance* c = m.graph.Current(0);
            return c ? m.anim.rootMotion(*c, t0, t1).q : Quat{0, 0, 0, 1};
        }
        Quat RootToEnd() override { return Layer0RootToEnd(m.anim, m.graph).q; }
        Quat FrameRoot() override { return Layer0FrameRoot(m.anim, m.graph).q; }
        Vec3 ActorScale() override { return {1.0f, 1.0f, 1.0f}; }  // the hero has no MSM2 transform scale
        // The translation in the root's frame at t0, as 0x28cbe50 gives it.
        msm2::launch::RootDelta ClipMotion(float t0, float t1) override {
            const ag::Instance* c = m.graph.Current(0);
            if (!c) return {{0, 0, 0, 1}, {0, 0, 0}};
            const ag::Graph::RootPose r = m.anim.rootMotion(*c, t0, t1);
            return {r.q, msm2::RotateInverse(r.t, m.anim.rootMotion(*c, 0.0f, t0).q)};
        }
        msm2::launch::RootDelta MotionToEnd() override { return Layer0RootToEnd(m.anim, m.graph); }
        msm2::launch::RootDelta FrameMotion() override {
            const ag::Graph::RootPose r = Layer0FrameRoot(m.anim, m.graph);
            return {r.q, r.t};
        }
        Quat ClipPose() override {
            const ag::Instance* c = m.graph.Current(0);
            if (!c) throw std::logic_error("HeroStateDodgeToWall: warp with layer 0 empty");
            return m.anim.rootMotion(*c, 0.0f, c->Time()).q;
        }
    } warp{*this};

    // ---- both sides
    // GTA's walls are no entities: the request's handle is 0 (TransitionDodgeToWall's 0x34d2ae0 of id 0).
    bool HandleLive(uint64_t handle) override {
        if (handle != 0) throw std::logic_error("HeroStateDodgeToWall: an entity's wall on the host");
        return false;
    }
    uint32_t HandleId(uint64_t) override { throw std::logic_error("unreachable"); }
    bool EntityFound(uint32_t id) override {
        if (id != 0) throw std::logic_error("HeroStateDodgeToWall: an entity's wall on the host");
        return false;
    }
    const Mat4* EntityXform() override { throw std::logic_error("unreachable"); }
    bool EntityLive() override { throw std::logic_error("unreachable"); }
    bool EntityJoint(int32_t) override { throw std::logic_error("unreachable"); }
    Mat4 EntityBone(int32_t) override { throw std::logic_error("unreachable"); }
    // 0x3256ed0: the first event of the payload type in layer 0's current instance, its time; -1 without one.
    float ActorValue(uint32_t hash) override {
        const ag::Instance* c = graph.Current(0);
        if (!c) return -1.0f;
        const auto e = graph.FirstEvent(*c, hash);
        return e ? e->time : -1.0f;
    }
    void BaseOnExit() override {}  // the state machine's bookkeeping (StateProcessorBase / HeroStateBaseLocal OnExit)

    // ---- processor
    void StateOnEnter() override {}
    void MacroSet(uint32_t) override {}  // Ported::macro() answers 0x20000 in the state
    Vec3 ActorPosition() override { return row(f->hero, 3); }
    void DirectionTag(const Vec3& dir) override {  // 0x119ed90(this, &dir, 0, 1, 0.707, null)
        const msm2::Mat3 rows{{row(f->hero, 0), row(f->hero, 1), row(f->hero, 2)}};
        graph.SetTag(st::kDirection, st::DirectionTag(st::DirectionLocal(dir, rows), false, true, 0.707f));
    }
    void Stance(uint32_t s) override { anim.tag(kCombatLocation, s); }  // 0xfbb0a0: the tag (and +0x124, unread)
    void RequestClip(uint32_t clip) override { graph.Request(clip, -1.0f); }
    float ClipDuration() override { return graph.LayerDuration(0); }
    float MoverVelocity(Vec3* dir) override {
        const Vec3 fwd = row(f->hero, 2);
        return mv::AverageDirection(*f->history, 0.2f, true, &fwd, 1.0f, dir);
    }
    msm2::launch::RootDelta RootDelta(float t0, float t1) override {  // 0x28cbd60: 0x28cbdd0 on layer 0's instance
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("HeroStateDodgeToWall: root delta with layer 0 empty");
        const ag::Graph::RootPose r = anim.rootMotion(*c, t0, t1);
        return {r.q, r.t};
    }
    void SetClipTime(float t) override { graph.SetLayerTime(0, t); }
    void MoverFlagsSet() override { f->mover->flags2 |= 0xa0; }
    void MoverLimits(float a, float b, float c) override { f->mover->facingRates = {a, b, c}; }
    void DodgeClearCooldown() override {}
    void DodgeStart(uint32_t, const Vec3&) override { unhosted("HeroDodgeManager_Start (request +0x50 0, TM +0xd8)"); }
    void BodySize() override {}
    uint32_t WebLine(const Vec3&) override { return 0; }
    float LayerTime() override { return graph.LayerTime(0); }
    void RemainingRoot() override {}  // its output is not read
    void SetRate(float rate) override { graph.SetRate(rate, 0); }
    bool HasMacro() override { return true; }
    void MacroClear(uint32_t) override {}
    bool HasDodgeManager() override { return false; }
    void DodgeContinue() override { throw std::logic_error("unreachable"); }
    bool HasTargetTracker() override { return false; }
    void TargetTrackerClear() override { throw std::logic_error("unreachable"); }
    void BodySizeClear() override {}
    void MoverFlagsClear() override { f->mover->flags2 &= ~0xa0u; }
    uint16_t ZBias() override { return 0; }
    void ZBiasClear() override { throw std::logic_error("unreachable"); }
    void Near() override {}
    void Release(uint32_t) override {}
    Mat4 ActorXform() override { return f->hero; }
    bool Warp(const msm2::anim::WarpRequest& q, Vec3* disp, Vec3* facing) override {
        return msm2::anim::RequestWarp(q, disp, facing, nullptr, warp);
    }
    // Graph +0xa0 bit 0 (layer 0 holds an instance) and +0xa8 bit 0 (a non-looping one ended).
    bool ClipPlaying() override { return !graph.Layer(0).empty() && !(graph.Completion().ended & 1); }
    void Move(const Vec3& disp, const Vec3& facing, bool turn) override { h->move(disp, facing, turn); }
    void Feet(const Vec3& v) override { mv::WallFeet(*f->lifts, *f->mover, v); }
    void Push(const Vec3&) override {}

    // ---- driver
    void BaseOnEnter() override {}
    void TmMinTime(float t) override { st::TmSet<float>(*f->tm, 0x9c, 0.2f > t ? 0.2f : t); }  // 0x113a470
    void CameraModes() override { h->cameraModes(); }
    void CameraReset() override {}
    void LookAway(const Vec3&) override {}
    void CollisionScale(float) override {}
    void CollisionScaleReset() override {}
    bool HasCache288() override { return true; }
    void Cache288Exit() override { f->hunter->setWanted({0.0f, 0.0f, 0.0f}); }  // 0xf5dfe0
    bool HasCache138() override { return true; }
    void Cache138Normal(const Vec3&) override {}
    bool HasCache1e8() override { return true; }
    void Cache1e8Exit() override {}
    void DodgeWallNormalClear() override { throw std::logic_error("unreachable"); }
    bool HasCache110() override { return true; }
    void Cache110Exit() override {}
    uint8_t ProcFlags() override { return p.flags; }
    float TimeInPhase() override { return graph.LayerTime(0); }  // 0x3673d20 -> 0x28cc750
    double Clock() override { return f->now; }
    Vec3 ProcNormal() override { return p.normal; }
    Vec3 ActorForward() override { return row(f->hero, 2); }
    void Cache288Normal(const Vec3& v) override { f->hunter->setWanted(v); }  // 0xf640c0
    void Cache1e8Normal(const Vec3&) override {}
    void DodgeWallNormal(const Vec3&) override {}
    bool LedgeGrab() override { return h->ledgeGrab(); }
    bool WallRun() override { return h->wallRun(); }
    bool Tm1c0() override { return false; }
    bool Parry() override { return false; }
    bool Tm1f8() override { return false; }
    bool Melee(float) override { return h->melee(); }
    bool Tm260() override { return false; }
    float MoverHeight() override { return f->mover->heightAbove; }
    bool Tm688(uint32_t) override { return false; }
    bool Roll() override { return false; }
    // 0x1108580(tm, &normal, 0x21, 0.2, 0): HeroStateJumpDodge off the wall on the jump press, when TM +0x7c0 bit 5
    // is clear, the normal is not steeply down (y >= -0.5, or TM +0x7d0 bit 14) and DodgeJumpFromWall is enabled.
    bool WallJump(const Vec3& n) override {
        const msm2::state::TransitionManager& tm = *f->tm;
        if ((tm.f7c0 >> 5) & 1) return false;
        if (!(((tm.f7d0 >> 14) & 1) || -0.5f <= n.y)) return false;
        if (!h->jumpPressed(0.2f)) return false;
        if (!config.entry(0x21).isEnabled) return false;
        unhosted("TM +0x158 0x1108580's HeroStateJumpDodge");
    }
    float MaxTimeOnWall() override { return config.maxTimeOnWall; }
    bool Fall(const Vec3& vel) override { return h->fall(vel); }
};

HostDodgeToWall::HostDodgeToWall(SwingAnim& anim, const st::DodgeConfig& config)
    : m_(std::make_unique<Impl>(anim, config)) {}
HostDodgeToWall::~HostDodgeToWall() = default;

const st::DodgeToWallProc& HostDodgeToWall::processor() const { return m_->p; }
const st::DodgeToWallDriver& HostDodgeToWall::driver() const { return m_->d; }

void HostDodgeToWall::enter(const st::DodgeToWallData& r, const DodgeWallFrame& f, DodgeWallHost& h) {
    Impl& m = *m_;
    m.f = &f, m.h = &h;
    m.p = {};
    m.d = {};
    st::DodgeToWallOnEnter(m.d, r, m);
    st::DodgeToWallProcOnEnter(m.p, r, m);
}

bool HostDodgeToWall::check(const DodgeWallFrame& f, DodgeWallHost& h) {
    Impl& m = *m_;
    m.f = &f, m.h = &h;
    return st::DodgeToWallCheck(m.d, m);
}

void HostDodgeToWall::frame(const DodgeWallFrame& f, DodgeWallHost& h) {
    Impl& m = *m_;
    m.f = &f, m.h = &h;
    h.animAdvance();
    st::DodgeToWallUpdate(m.d, m);
    st::DodgeToWallProcMotion(m.p, m);
    st::DodgeToWallProcFollow(m.p, m);
}

void HostDodgeToWall::exit(const DodgeWallFrame& f, DodgeWallHost& h) {
    Impl& m = *m_;
    m.f = &f, m.h = &h;
    st::DodgeToWallOnExit(m);
    st::DodgeToWallProcOnExit(m.p, m);
}

}  // namespace msm2host
