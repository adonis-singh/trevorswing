#include "pivot_dismount.h"

#include <cstring>
#include <stdexcept>

#include "graph_facing.h"
#include "msm2/anim_facing.h"

namespace msm2host {

namespace st = msm2::state;
namespace ag = msm2::animgraph;

namespace {

constexpr uint32_t kMoverF154 = 0x154, kMoverF77c = 0x77c;

void moverFlags(uint8_t* mover, bool on) {
    uint32_t a, b;
    std::memcpy(&a, mover + kMoverF154, 4);
    std::memcpy(&b, mover + kMoverF77c, 4);
    a = on ? a | 1u : a & ~1u;
    b = on ? b | 0xa0u : b & ~0xa0u;
    std::memcpy(mover + kMoverF154, &a, 4);
    std::memcpy(mover + kMoverF77c, &b, 4);
}

struct ProcCalls final : st::PivotDismountProcCalls {
    ag::Graph& graph;
    const PivotDismountFrame& f;
    st::GraphStateEntity e{};
    ProcCalls(ag::Graph& g, const PivotDismountFrame& f) : graph(g), f(f) {}
    void StateOnEnter() override {}
    void MoverFlagsOn() override { moverFlags(f.mover, true); }
    bool HasMover() override { return true; }
    void MoverFlagsOff() override { moverFlags(f.mover, false); }
    // Layer 0's current instance: +0x3f4 phase, +0x400 duration, +0x404 rate.
    const st::GraphStateEntity* Entity() override {
        const ag::Instance* in = graph.Current(0);
        if (!in) return nullptr;
        e.f3f4 = in->phase;
        e.f400 = in->duration;
        e.f404 = in->rate;
        return &e;
    }
    double FrameDt() override { return f.frameDt; }
    void SetVar(uint32_t hash, float v) override { graph.SetVar(hash, v); }
    uint32_t RequestClip(uint32_t anim) override { return graph.Request(anim, -1.0f); }
    bool HasEntity(uint32_t handle) override { return graph.HandleInstance(handle); }
    void SetRate(float r) override { graph.SetRate(r, 0); }
    void SetProcFlags() override {}  // HeroState_SetProcFlags 0x119e120: the host keeps no processor flags
    void Cache1f0Enter() override {}  // STAND-IN: the HeroTraversal component [cache+0x1f0] is not hosted
    void BaseOnExit() override {}
    bool HasCache1f0() override { return false; }
    void Cache1f0Exit() override { throw std::logic_error("pivot dismount: [cache+0x1f0] is not hosted"); }
};

}  // namespace

HostPivotDismount::Motion HostPivotDismount::enter(const st::PivotDismountRequest& r, const PivotDismountFrame& f,
                                                   PivotDismountHost& h) {
    if (active_) throw std::logic_error("pivot dismount: entered while active");
    struct DriverCalls final : st::PivotDismountDriverCalls {
        const PivotDismountFrame& f;
        PivotDismountHost& h;
        DriverCalls(const PivotDismountFrame& f, PivotDismountHost& h) : f(f), h(h) {}
        void BaseOnEnter() override {}
        const Mat4& ActorTransform() override { return f.hero; }
        void Motion() override {}  // the batch's message classes: motion() sends HeroSimpleMotionAction itself
        void Cache108Modes() override { h.cameraModes(); }
        void CacheD8Flags() override {}  // STAND-IN: [cache+0xd8] +0x744 is not on the host
        void FreeRunEnter() override { h.freeRunEnter(); }
    } drv{f, h};
    st::PivotDismountOnEnter(drv_, r, drv);
    ProcCalls proc{anim_.heroGraph(), f};
    st::PivotDismountProcOnEnter(proc_, r, proc);
    active_ = true;
    h.animAdvance();
    const Motion m = motion(f);
    st::PivotDismountProcUpdate(proc);
    return m;
}

bool HostPivotDismount::frame(const PivotDismountFrame& f, PivotDismountHost& h, Motion* m) {
    if (!active_) throw std::logic_error("pivot dismount: frame while not active");
    struct CheckCalls final : st::PivotDismountCheckCalls {
        ag::Graph& graph;
        PivotDismountHost& h;
        CheckCalls(ag::Graph& g, PivotDismountHost& h) : graph(g), h(h) {}
        bool ClipPlaying() override { return !graph.NearEnd(0.0f, 0); }  // graph +0xa0 bit 0 is set on the host
        float AnimTime() override { return graph.LayerTime(0); }        // 0x28cc750(graph, 0)
        bool TmVf47() override { return false; }                        // 0x11097d0 returns 0
        bool TmVf223() override { return false; }  // STAND-IN: 0x112eb90 (the slot before Swim) is not ported
        bool TmVf224() override { return false; }  // Swim 0x112ede0: no water states on the host
        bool JumpDown(const st::JumpDownParams& p) override { return h.jumpDown(p); }
    } c{anim_.heroGraph(), h};
    if (st::PivotDismountCheck(drv_, c)) {
        exit(f);
        return false;
    }
    h.animAdvance();
    *m = motion(f);
    ProcCalls proc{anim_.heroGraph(), f};
    st::PivotDismountProcUpdate(proc);
    return true;
}

void HostPivotDismount::exit(const PivotDismountFrame& f) {
    if (!active_) throw std::logic_error("pivot dismount: exit while not active");
    ProcCalls proc{anim_.heroGraph(), f};
    st::PivotDismountProcOnExit(proc);
    active_ = false;
}

HostPivotDismount::Motion HostPivotDismount::motion(const PivotDismountFrame& f) {
    struct MotionCalls final : st::PivotDismountMotionCalls {
        const SwingAnim& anim;
        const ag::Graph& graph;
        const PivotDismountFrame& f;
        Motion out{};
        MotionCalls(const SwingAnim& a, const ag::Graph& g, const PivotDismountFrame& f) : anim(a), graph(g), f(f) {}
        const ag::Instance& layer0() const {
            const ag::Instance* c = graph.Current(0);
            if (!c) throw std::logic_error("pivot dismount: no clip on layer 0");
            return *c;
        }
        float EventTime(uint32_t event) override {
            const auto e = graph.FirstEvent(layer0(), event);
            return e ? e->time : -1.0f;
        }
        Vec3 PlatformDelta() override { return f.platformDelta; }
        Vec3 ActorPosition() override { return {f.hero.r[3].x, f.hero.r[3].y, f.hero.r[3].z}; }
        Vec3 GraphRootPos() override { return anim.rootMotion(layer0(), 0.0f, layer0().Time()).t; }  // graph +0x5c4
        bool RequestFacing(Vec3* facing, const msm2::wallrun::FacingRequest& r) override {
            GraphFacing w{anim, graph, f.hero, f.dt};
            return msm2::anim::RequestFacing(r, facing, w);
        }
        void Send(const Vec3& disp, const Vec3& facing, bool turned) override { out = {disp, facing, turned}; }
    } c{anim_, anim_.heroGraph(), f};
    st::PivotDismountMotion(drv_, c);
    return c.out;
}

}  // namespace msm2host
