#include "swing_anim_graph.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

namespace msm2host {
namespace {

namespace ag = msm2::animgraph;

constexpr uint32_t kFallMode = 0xcf48f8a7, kFallModeAirPose = 0xc2b934e1, kIndex = 0x6db5aa73,
                   kIndexOne = 0x0434dc07;

std::shared_ptr<const ag::Data> loadData(const std::string& dir) { return ag::Data::Load(dir + "/peter.tsag"); }

ag::Pick picker() {
    auto rng = std::make_shared<std::minstd_rand>(1);
    return [rng](int count) { return int((*rng)() % unsigned(count)); };
}

}  // namespace

GraphSwingAnim::GraphSwingAnim(const std::string& dir)
    : graph_(loadData(dir), picker()), engineStandIn_(makeSwingAnimStandIn()) {
    // Actor tags: MSM2's fall state sets kFallMode from the traversal tracker (not hosted); the host flies in
    // the air pose.
    graph_.SetTag(kFallMode, kFallModeAirPose);
    graph_.SetTag(kIndex, kIndexOne);
    std::ifstream f(dir + "/peter_clips.tsv");
    if (!f) throw std::runtime_error("cannot read " + dir + "/peter_clips.tsv");
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream s(line);
        std::string cls, clip, var;
        s >> cls >> clip >> var;
        baked_[uint32_t(std::stoul(cls, nullptr, 16))] = {clip, uint32_t(std::stoul(var, nullptr, 16))};
    }
}

std::vector<ClipPlay> GraphSwingAnim::layer0() const {
    const std::vector<ag::Instance*>& list = graph_.Layer(0);
    std::vector<ClipPlay> out;
    float above = 1.0f;  // product of (1 - weight) of the newer instances
    for (size_t i = list.size(); i-- > 0;) {
        const ag::Instance& in = *list[i];
        auto it = baked_.find(in.cls->hash());
        if (it == baked_.end()) {
            std::fprintf(stderr, "swing anim: class %08x has no baked clip (anim/bake_classes.py)\n", in.cls->hash());
            std::abort();
        }
        bool partial = in.flags & (ag::kBlendIn | ag::kBlendOut | ag::kWeightHeld);
        float w = partial ? in.weight : 1.0f;
        float phase = it->second.phaseVar ? graph_.Var(it->second.phaseVar) : in.phase;
        out.insert(out.begin(), {it->second.clip, phase, w * above, in.blendSecs, in.handle});
        above *= 1.0f - w;
    }
    return out;
}

}  // namespace msm2host
