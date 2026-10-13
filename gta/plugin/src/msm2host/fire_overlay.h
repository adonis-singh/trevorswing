// The web shooter's fire animations (Dual_Fire_Right / Dual_Fire_Left: additive layer 4 / 3 classes of the hero graph) as
// clips GTA can play. The graph holds them; GTA has no additive playback for a retargeted delta, so anim/bake_fire.py
// bakes each one as the layer-0 base the hero shows (the aim hold Dual_Aim_Full, or its entry Stand_ToAimMode) with the
// fire animation added in MSM2's composition, and AnimDriver lays that clip over the base on the shooting arm's bones
// (a bone filter on a scripted animation's priority) at the graph's phase and weight.  (Implemented in swing_anim_graph.cpp: the explicit source lists of the test targets name that file.)
#pragma once
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "msm2/animgraph.h"

namespace msm2host {

// GTA's hash of a bone mask name (the filter slot of a scripted animation's ANIM_DATA): Jenkins one-at-a-time over the lower-case name.
constexpr uint32_t BoneMaskHash(const char* name) {
    uint32_t h = 0;
    for (; *name; ++name) {
        h += uint32_t((*name >= 'A' && *name <= 'Z') ? *name + 32 : *name);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
constexpr uint32_t kArmOnlyRight = BoneMaskHash("BONEMASK_ARMONLY_R"), kArmOnlyLeft = BoneMaskHash("BONEMASK_ARMONLY_L");

// The fire classes: Dual_Fire_Right (animset layer 4) and Dual_Fire_Left (layer 3), requested by HeroWeaponStateFiring.
constexpr uint32_t kFireRight = 0x7da387ea, kFireLeft = 0x10dfef3d;

// A fire animation on the hero graph as the overlay clip to play.
struct FirePlay {
    uint32_t handle = 0;     // the fire instance
    char hand = 'R';
    std::string dict, clip;  // the overlay clip
    uint32_t filter = 0;     // the bone mask of the hand's arm
    float phase = 0.0f;      // the fire instance's phase, 0..1 (the clip is the fire animation's 13 frames)
    float weight = 0.0f;     // its share of the pose: the instance's layer entry weight (1 when it is not blending) times the base's share of layer 0
    uint32_t base = 0;       // the class of the layer-0 instance the clip was baked over
};

// Instance `in`'s clip-group picks against a baked variant's: how many of the clip nodes its last clock reached resolved to a
// clip the variant does not hold (0: the variant was baked with the clips the instance plays; BakedClips and FireClips choose by it).
int ClipPickMisses(const std::vector<std::pair<uint32_t, uint32_t>>& picks, const msm2::animgraph::Instance& in);

// The overlays anim/bake_fire.py baked (<hero>_fire_clips.tsv), loaded on first use.
class FireClips {
public:
    explicit FireClips(std::string path) : path_(std::move(path)) {}
    // The dictionaries the overlays are in.
    std::vector<std::string> dicts() const;
    // Whether class `cls` is a fire animation with overlays.
    bool isFire(uint32_t cls) const;
    // Whether class `cls` is a base the overlays were baked over (the aim hold and its entry).
    bool isBase(uint32_t cls) const;
    // The overlay clip of fire instance `fire` over the layer-0 instance `base` (variant: the baked variant of its clips
    // as ClipPlay::variant has it, phase: the clip phase it shows), or false when there is none for that pair of classes
    // and clip variants. `why` gets the reason.
    bool pick(const msm2::animgraph::Graph& g, const msm2::animgraph::Instance& fire, const msm2::animgraph::Instance& base,
              uint32_t baseVariant, float basePhase, FirePlay& out, std::string& why) const;

private:
    struct Variant {
        uint32_t suffix;
        std::vector<std::pair<uint32_t, uint32_t>> picks;
    };
    struct Row {
        uint32_t hand = 0, base = 0;
        char baseTag = 'd';
        std::string dict;
        uint32_t ahVar = 0, avVar = 0;
        std::vector<float> ahs, avs, starts;
        std::vector<Variant> fireVariants;
        std::set<std::pair<uint32_t, uint32_t>> pairs;  // baked (fire variant suffix, base variant suffix)
    };
    void load() const;
    std::string path_;
    mutable std::vector<Row> rows_;
    mutable bool loaded_ = false;
};

}  // namespace msm2host
