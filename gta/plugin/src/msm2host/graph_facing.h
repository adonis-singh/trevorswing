// The hero graph's layer 0 as the facing request 0x28c8f30 (msm2/anim_facing.h) reads it, and the graph +0x538
// record of layer 0's root motion over the frame's step. MSM2 space.
#pragma once
#include <stdexcept>

#include "msm2/anim_facing.h"
#include "msm2/animgraph.h"
#include "ported.h"

namespace msm2host {

// Graph +0x538 record: layer 0's root motion over this frame's step, none without a clip. STAND-IN past a loop
// wrap: the two pieces' translations are summed and the rotation is the second piece's.
inline msm2::animgraph::Graph::RootPose Layer0FrameRoot(const SwingAnim& anim, const msm2::animgraph::Graph& graph) {
    const msm2::animgraph::Instance* c = graph.Current(0);
    if (!c) return {{0, 0, 0, 1}, {0, 0, 0}};
    const float t0 = c->prevPhase * c->duration, t1 = c->Time();
    if (t1 >= t0) return anim.rootMotion(*c, t0, t1);
    const msm2::animgraph::Graph::RootPose a = anim.rootMotion(*c, t0, c->duration), b = anim.rootMotion(*c, 0.0f, t1);
    return {b.q, a.t + b.t};
}

// 0x28ccbe0(graph, out, 1): layer 0's root motion from now to its clip's end plus this frame's step, from graph
// +0x628 (rootMotion over [0, 1e6]), +0x5b0 (rootMotion from the clip's start to now) and +0x538 (frameRoot).
inline msm2::launch::RootDelta Layer0RootToEnd(const SwingAnim& anim, const msm2::animgraph::Graph& graph) {
    const msm2::animgraph::Instance* c = graph.Current(0);
    if (!c) throw std::logic_error("0x28ccbe0 with layer 0 empty");
    const auto d = [](const msm2::animgraph::Graph::RootPose& p) { return msm2::launch::RootDelta{p.q, p.t}; };
    const msm2::launch::RootDelta step = d(anim.frameRoot(*c));
    return msm2::anim::RootToEnd(d(anim.rootMotion(*c, 0.0f, 1e6f)), d(anim.rootMotion(*c, 0.0f, c->Time())), &step);
}

struct GraphFacing final : msm2::anim::FacingWorld {
    const SwingAnim& anim;
    const msm2::animgraph::Graph& graph;
    Mat4 hero;  // the actor's world matrix (feet origin)
    float dt;   // State_Dt 0x29ba820
    msm2::anim::ClipClock clock{};
    GraphFacing(const SwingAnim& a, const msm2::animgraph::Graph& g, const Mat4& h, float d)
        : anim(a), graph(g), hero(h), dt(d) {}
    Mat4 ActorMatrix() override { return hero; }
    Mat4 ActorTransform() override { return hero; }
    float Dt() override { return dt; }
    const msm2::anim::ClipClock* Clip() override {
        const msm2::animgraph::Instance* c = graph.Current(0);
        if (!c) return nullptr;
        clock = {c->prevPhase, c->phase, c->duration};
        return &clock;
    }
    bool RootHold() override { return false; }  // STAND-IN: graph +0x48 bit 1 is not in the graph port
    msm2::Quat ClipRoot(float t0, float t1) override {
        const msm2::animgraph::Instance* c = graph.Current(0);
        return c ? anim.rootMotion(*c, t0, t1).q : msm2::Quat{0, 0, 0, 1};
    }
    msm2::Quat RootToEnd() override { return Layer0RootToEnd(anim, graph).q; }
    msm2::Quat FrameRoot() override { return Layer0FrameRoot(anim, graph).q; }
};

}  // namespace msm2host
