// The swing animation side over the ported MSM2 hero graph (port/animgraph): ported.h's SwingAnim with the real
// graph runtime, and the layer-0 instances as baked clips (anim/bake_classes.py, dictionary trevorswing@class)
// for whoever plays them (the GTA ped in anim.cpp, the engine's ped).
#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "msm2/anim_initanim.h"
#include "msm2/animgraph.h"
#include "ported.h"

namespace msm2host {

// One layer-0 instance as a baked clip.
struct ClipPlay {
    std::string clip;  // clip name in trevorswing@class
    float phase;       // 0..1: Swing_Time for classes whose clips follow it, else the instance phase
    float weight;      // output weight: the instance's blend weight times (1 - weight) of every newer instance
    float blendIn;     // seconds the instance blends in over (0 = cut)
    uint32_t handle;   // graph instance handle; a new handle on top is a new request
};

class GraphSwingAnim final : public SwingAnim {
public:
    // dir: data/anim/graph (peter.tsag from anim/graph_data.py, peter_clips.tsv from anim/bake_classes.py,
    // swinganims.tsal from anim/swing_anim_list.py).
    explicit GraphSwingAnim(const std::string& dir);
    msm2::anim::AnimGraph& graph() override { return graph_; }
    msm2::anim::SwingAnimEngine& engine() override { return engineStandIn_->engine(); }
    void frameStart(float dt) override { graph_.Advance(dt); }
    void initAnim(msm2::anim::SwingAnimProc& p, const msm2::anim::SwingAnimIn& in, const InitAnimHero& hero) override;
    void tag(uint32_t key, uint32_t value) override { graph_.SetTag(key, value); }

    const msm2::animgraph::Graph& hero() const { return graph_; }
    // Layer 0 oldest first, the current request last. Aborts on a class with no baked clip.
    std::vector<ClipPlay> layer0() const;

private:
    struct Baked {
        std::string clip;
        uint32_t phaseVar;  // 0: instance phase
    };
    msm2::animgraph::Graph graph_;
    std::unordered_map<uint32_t, Baked> baked_;
    std::vector<msm2::anim::SwingAnimEntry> list_;
    // MSM2 globals 0xb24b668 (selection) and 0xc149df8 (the game-wide xorshift128, here only InitAnim's).
    msm2::anim::SwingAnimSelectState select_{};
    // STAND-IN joints and attach space until the ped's skeleton is hosted (swing_anim_standin.cpp).
    std::unique_ptr<SwingAnim> engineStandIn_;
};

}  // namespace msm2host
