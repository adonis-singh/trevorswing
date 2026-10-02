// MSM2 HeroStateJumpDismount on the host, all port code (port/state/jump_dismount.cpp, docs/re/swing-state-machine.md):
// the jump off a ledge drop that TransitionJumpDownFromLedge 0x1113f00 requests (jump types 8 and 10 on the test
// set). The state is a HeroStateJump driver (AirDriver's) with a tail at +0x3a0 (JumpDismountTail) and the
// HeroStateJump processor with two constant overrides. AirDriver runs the HeroStateJump parts; this file the
// dismount's around them:
//   OnEnter: driver 0x12e02e0 (HeroStateJumpLocal OnEnter, ability locks 0x1f and 0x1c, TM +0x9c), then processor
//            0x12dff40 (graph variables travel and -height, HeroStateJump OnEnter, the clip rate)
//   checks:  the base CheckTransitions 0x12e8950 with vf38 12 and vf64 0x12e03e0
//   OnExit:  driver 0x12e0360 releases the locks; processor 0x12e0070 is HeroStateJump's and the HeroTraversal
//            component's, neither hosted.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <stdexcept>

#include "msm2/ability_lock.h"
#include "msm2/animgraph.h"
#include "msm2/state_air.h"
#include "msm2/state_jump_dismount.h"

namespace msm2host {

class HostDismount {
public:
    static constexpr uint32_t kVf38 = 12;

    // jumpDriver(), jumpProc(): the HeroStateJumpLocal and HeroStateJump OnEnters as AirDriver runs them. now: the
    // game clock of the lock; dt: the frame dt.
    template <class D, class P>
    static void enter(const msm2::state::FallData& req, msm2::state::JumpDismountTail& tail,
                      msm2::state::TransitionManager& tm, msm2::animgraph::Graph& graph, msm2::abilitylock::Lock& lock,
                      double now, double dt, D jumpDriver, P jumpProc);
    static void exit(msm2::state::JumpDismountTail& tail, msm2::abilitylock::Lock& lock);
    // vf64 0x12e03e0; timeToLand: processor vf28 (JumpVf28).
    static bool vf64(float timeInState, float timeToLand);
};

template <class D, class P>
void HostDismount::enter(const msm2::state::FallData& req, msm2::state::JumpDismountTail& tail,
                         msm2::state::TransitionManager& tm, msm2::animgraph::Graph& graph,
                         msm2::abilitylock::Lock& lock, double now, double dt, D jumpDriver, P jumpProc) {
    struct DriverCalls final : msm2::state::JumpDismountDriverCalls {
        msm2::abilitylock::Lock& lock;
        double now;
        D& jump;
        DriverCalls(msm2::abilitylock::Lock& lock, double now, D& jump) : lock(lock), now(now), jump(jump) {}
        void JumpOnEnter() override { jump(); }
        void LockAdd(uint32_t index, int32_t set, float time) override {
            msm2::abilitylock::Add(lock, index, set, time, now);
        }
        void JumpOnExit() override { throw std::logic_error("dismount: OnExit call in OnEnter"); }
        bool HasLock() override { return true; }
        void LockRelease(uint32_t, int32_t) override { throw std::logic_error("dismount: OnExit call in OnEnter"); }
    } drv{lock, now, jumpDriver};
    float tm9c;
    msm2::state::JumpDismountOnEnter(tail, tm9c, 0.2f, drv);  // .data 0x99e7aac
    msm2::state::TmSet<float>(tm, 0x9c, tm9c);

    struct ProcCalls final : msm2::state::JumpDismountProcCalls {
        msm2::animgraph::Graph& graph;
        double dt;
        P& jump;
        msm2::state::GraphStateEntity e{};
        ProcCalls(msm2::animgraph::Graph& graph, double dt, P& jump) : graph(graph), dt(dt), jump(jump) {}
        // Layer 0's current instance: +0x3f4 phase, +0x400 duration, +0x404 rate.
        const msm2::state::GraphStateEntity* Entity() override {
            const msm2::animgraph::Instance* in = graph.Current(0);
            if (!in) return nullptr;
            e.f3f4 = in->phase;
            e.f400 = in->duration;
            e.f404 = in->rate;
            return &e;
        }
        double FrameDt() override { return dt; }
        void SetVar(uint32_t hash, float v) override { graph.SetVar(hash, v); }
        void JumpOnEnter() override { jump(); }
        void SetRate(float r) override { graph.SetRate(r, 0); }
        void Cache1f0Enter() override {}  // STAND-IN: the HeroTraversal component [cache+0x1f0] is not hosted
        void JumpOnExit() override { throw std::logic_error("dismount: OnExit call in OnEnter"); }
        bool HasCache1f0() override { return false; }
        void Cache1f0Exit() override { throw std::logic_error("dismount: OnExit call in OnEnter"); }
    } proc{graph, dt, jumpProc};
    msm2::state::JumpDismountProcOnEnter(req, proc);
}

inline void HostDismount::exit(msm2::state::JumpDismountTail& tail, msm2::abilitylock::Lock& lock) {
    struct Calls final : msm2::state::JumpDismountDriverCalls {
        msm2::abilitylock::Lock& lock;
        explicit Calls(msm2::abilitylock::Lock& lock) : lock(lock) {}
        void JumpOnEnter() override { throw std::logic_error("dismount: OnEnter call in OnExit"); }
        void LockAdd(uint32_t, int32_t, float) override { throw std::logic_error("dismount: OnEnter call in OnExit"); }
        void JumpOnExit() override {}  // STAND-IN: HeroStateJumpLocal OnExit 0x12e8050 is not hosted for any air state
        bool HasLock() override { return true; }
        void LockRelease(uint32_t index, int32_t set) override { msm2::abilitylock::Release(lock, index, set); }
    } c{lock};
    msm2::state::JumpDismountOnExit(tail, c);
}

inline bool HostDismount::vf64(float timeInState, float timeToLand) {
    struct Calls final : msm2::state::JumpDismountVf64Calls {
        float time, land;
        Calls(float time, float land) : time(time), land(land) {}
        bool Cache178Busy() override { return false; }  // 0x10b7f30: the combat component [cache+0x178] is not hosted
        float TimeInState() override { return time; }
        float ProcessorVf28() override { return land; }
    } c{timeInState, timeToLand};
    return msm2::state::JumpDismountVf64(c);
}

}  // namespace msm2host
