#include "anim.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace msm2host {

namespace {

constexpr float kBlend = 0.25f;   // one-shots
constexpr float kRegrid = 0.1f;   // crossfade when the graph's variables move into another grid triangle

// The moves whose ported states request their classes on the hero graph's layer 0: the swing, the Jump and Fall
// states of the air driver (HostFallProc), the point launch (HostLaunch), the wall run (HostWallRun) and
// the wall crawl (HostWallCrawl), the sprint mount (HostSprintMount), the pivot before a ledge drop
// (HostPivotDismount), the perch (HostBeam), the ledge grab (HostScaledLedge, HostLedgeVault), the web zip (HostZip),
// the ledge crest (HostLedgeCrest), the slingshot (HostSlingshot), the vault dismount (HostVaultDismount), the swing
// kick (HostSwingKick), the web wings glide (HostWings), the dodge onto a wall (HostDodgeToWall) and the web whip (HostWebWhip).
bool onGraph(Move m) {
    return m == Move::Swing || m == Move::Jump || m == Move::Fall || m == Move::SwingRelease ||
           m == Move::SwingJump || m == Move::Zip || m == Move::LedgeCrest || m == Move::LaunchAir ||
           m == Move::LaunchPull || m == Move::WallRun || m == Move::WallCrawl || m == Move::SprintMount ||
           m == Move::PivotDismount || m == Move::Perch || m == Move::ScaledLedge || m == Move::LedgeVault ||
           m == Move::Slingshot || m == Move::VaultDismount || m == Move::Ground || m == Move::SwingKick ||
           m == Move::Glide || m == Move::DodgeToWall || m == Move::MeleeSynced ||
           m == Move::WallFlop || m == Move::WebStrike || m == Move::WebFire || m == Move::SyncedThrow || m == Move::WebWhip ||
           m == Move::JumpToAirTarget;
}

}  // namespace

bool AnimDriver::load(const GraphSwingAnim& swing) {
    bool all = true;
    for (const std::string& d : swing.bakedDicts()) all &= sink_.load(d.c_str());
    return all;
}

// AF_SECONDARY: on the secondary task slot (full body), so GTA's own in-air fall task, which replaces primary
// tasks once the ped falls, does not end the clip.
void AnimDriver::play(const char* dict, const char* clip, float blend, int flags, float phase) {
    sink_.play(dict, clip, blend, kBlend, flags | kAnimSecondary, phase);
    dict_ = dict;
    clip_ = clip;
    ++plays_;
}

void AnimDriver::playBlend(const std::string (&dicts)[3], const std::string (&clips)[3], const float (&weights)[3],
                           const float (&phases)[3], float blend, const uint32_t (&filters)[3]) {
    for (int i = 0; i < 3; i++) blendDicts_[i] = dicts[i], blendClips_[i] = clips[i], blendFilters_[i] = filters[i];
    if (!clip_) entryLeft_ = blend;
    blend = std::max(blend, entryLeft_);
    taskBlend_ = blend;
    sink_.setFilters(filters);
    sink_.playBlend(blendDicts_, blendClips_, weights, phases, blend, kBlend, kAnimHoldLast | kAnimSecondary);
    dict_ = blendDicts_[0].c_str();
    clip_ = blendClips_[0].c_str();
    ++plays_;
}

void AnimDriver::stack(const GraphSwingAnim& swing) {
    const ClipPlay top = swing.current();
    const float phases[3] = {top.phase, top.phase, top.phase};
    const std::string dicts[3] = {top.dict, top.dict, top.dict};
    const bool sameClips = !layered_ && clip_ == blendClips_[0].c_str() && top.dict == blendDicts_[0] &&
                           top.clips[0] == blendClips_[0] && top.clips[1] == blendClips_[1] &&
                           top.clips[2] == blendClips_[2];
    if (layered_ || top.handle != handle_ || top.variant != variant_)
        playBlend(dicts, top.clips, top.weights, phases, top.blendIn);
    else if (!sameClips) playBlend(dicts, top.clips, top.weights, phases, kRegrid);
    layered_ = false;
    handle_ = top.handle;
    variant_ = top.variant;
    sink_.setWeights(top.weights);
    for (int i = 0; i < 3; i++) blendWeights_[i] = top.weights[i], blendPhases_[i] = phases[i], blendRates_[i] = top.rate;
    sink_.setRate(0.0f);
    sink_.setTimes(phases);
}

void AnimDriver::update(const AnimState& a, const GraphSwingAnim& swing, float dt) {
    entryLeft_ = std::max(0.0f, entryLeft_ - dt);
    if (!onGraph(a.move)) {
        handle_ = 0;
        note_ = "off_graph";
        return;
    }
    // Each instance's share of the layer pose: Graph::Advance blends instance k onto the ones before it at its entry
    // weight f[k], so its share is f[k] times (1 - f[j]) of every later one; its clips split it by their grid weights.
    struct Slot {
        std::string dict, clip;
        float phase, weight, rate;
    };
    const std::vector<ClipPlay> layer = swing.layer();
    if (layer.empty()) {  // the graph composed no new pose this frame: the playing clips stay
        note_ = "no_new_pose";
        return;
    }
    // MSM2 mode's first frame: the graph composed it before the entered state set its variables (Idle's grid at X 0,
    // Lean 0, then X 0.5, Lean 0.7 from the next frame). A task for it was replaced by the next frame's, and each task
    // GTA starts jumps on its first blend frame (claude-swap: 0.15 m twice on the right hand). GTA's pose stays.
    if (!clip_ && !entryHeld_) {
        entryHeld_ = true;
        note_ = "entry_held";
        return;
    }
    std::vector<Slot> slots;
    float rest = 1.0f;
    for (size_t k = layer.size(); k-- > 0;) {
        const float f = k == 0 ? 1.0f : layer[k].weight;
        for (int i = 0; i < 3; i++) {
            const float w = rest * f * layer[k].weights[i];
            if (!(w > 0.0f)) continue;
            auto same = std::find_if(slots.begin(), slots.end(), [&](const Slot& s) {
                return s.dict == layer[k].dict && s.clip == layer[k].clips[i] && s.phase == layer[k].phase;
            });
            if (same != slots.end()) same->weight += w;
            else slots.push_back({layer[k].dict, layer[k].clips[i], layer[k].phase, w, layer[k].rate});
        }
        rest *= 1.0f - f;
    }
    // The fire animations' overlays take the top priorities (at most two: one per hand); the base keeps its heaviest clips on the
    // priorities left, at shares that sum to 1 again (also across a crossfade between two grid blends, which stack() would play
    // as a task of its own without the overlays).
    std::vector<FirePlay> over = swing.fire();
    if (over.size() > 2) over.resize(2);
    if (slots.size() > 3 && over.empty()) {
        note_ = "stack";
        return stack(swing);
    }
    note_ = "layered";
    const size_t nb = 3 - over.size();
    if (slots.size() > nb) {
        std::stable_sort(slots.begin(), slots.end(), [](const Slot& x, const Slot& y) { return x.weight > y.weight; });
        slots.resize(nb);
        float sum = 0.0f;
        for (const Slot& s : slots) sum += s.weight;
        for (Slot& s : slots) s.weight /= sum;
    }
    // The playing task is kept while each of the layer's clips is at a priority of it (each priority once); a new one
    // holds slot k at priority k, its free priorities repeating slot 0 at weight 0.
    int at[3] = {-1, -1, -1};
    bool same = layered_ && clip_ == blendClips_[0].c_str();
    bool used[3] = {};
    for (size_t k = 0; same && k < slots.size(); k++) {
        for (size_t c = 0; c < nb && at[k] < 0; c++)
            if (!used[c] && !blendFilters_[c] && blendDicts_[c] == slots[k].dict && blendClips_[c] == slots[k].clip) at[k] = int(c);
        if (at[k] < 0) same = false;
        else used[at[k]] = true;
    }
    for (size_t c = 0; same && c < nb; c++) same = !blendFilters_[c];  // a priority the base does not use holds no overlay
    for (size_t j = 0; same && j < over.size(); j++) {
        const size_t c = nb + j;
        same = blendFilters_[c] == over[j].filter && blendDicts_[c] == over[j].dict && blendClips_[c] == over[j].clip;
    }
    std::string dicts[3], clips[3];
    float weights[3] = {}, phases[3], rates[3];
    uint32_t filters[3] = {};
    for (int c = 0; c < 3; c++) {
        dicts[c] = same ? blendDicts_[c] : slots[0].dict;
        clips[c] = same ? blendClips_[c] : slots[0].clip;
        phases[c] = slots[0].phase;
        rates[c] = slots[0].rate;
        filters[c] = same ? blendFilters_[c] : 0u;
    }
    for (size_t k = 0; k < slots.size(); k++) {
        const int c = same ? at[k] : int(k);
        dicts[c] = slots[k].dict, clips[c] = slots[k].clip, weights[c] = slots[k].weight, phases[c] = slots[k].phase;
        rates[c] = slots[k].rate;
    }
    float layers[3] = {1.0f, 0.0f, 0.0f};  // the priorities' own weights, each over the ones below (overlays only)
    for (size_t j = 0; j < over.size(); j++) {
        const size_t c = nb + j;
        dicts[c] = over[j].dict, clips[c] = over[j].clip, phases[c] = over[j].phase, rates[c] = 0.0f, filters[c] = over[j].filter;
        weights[c] = 0.0f;  // not a grid clip of the base
        layers[c] = over[j].weight;
    }
    if (!over.empty() && nb == 2) layers[1] = weights[1];  // the base's two clips: barycentric weights sum to 1
    // A new task cuts (the weights are the graph's from its first frame), except the first after MSM2 mode starts: it
    // blends in over GTA's pose in the seconds the graph blends the newest instance in (MSM2's Idle 0.35 s), MSM2 having
    // no hand-over; cut, the whole pose went to MSM2's Idle in one frame (claude-swap: the right hand 0.4 m from a rifle
    // hold), and the root turned 26-90 deg at the entries after the wheel, the phone, a car and a respawn
    // (claude-ground modeswitch-20261006). Tasks started inside it blend over what is left of it (playBlend). An overlay that
    // ended (the task before held more) blends out over kRegrid: its weight was not 0 where the graph removed it.
    if (!same) {
        const bool overlayEnded = clip_ && std::count_if(std::begin(blendFilters_), std::end(blendFilters_), [](uint32_t f) { return f != 0; }) >
                                               std::count_if(std::begin(filters), std::end(filters), [](uint32_t f) { return f != 0; });
        // The task's first weights: the priorities' own (GtaClipSink turns grid weights into them: low 1, mid w1 / (w0 + w1), high w2).
        float first[3] = {1.0f - layers[1], layers[1], layers[2]};
        if (over.empty()) std::copy(weights, weights + 3, first);
        playBlend(dicts, clips, first, phases,
                  overlayEnded ? kRegrid : clip_ ? 0.0f : layer.back().blendIn, filters);
    }
    layered_ = true;
    handle_ = layer.back().handle;
    variant_ = layer.back().variant;
    overlays_ = int(over.size());
    overlayWeights_.clear();
    for (const FirePlay& o : over) {
        char one[24];
        std::snprintf(one, sizeof one, "%c%.3f:", o.hand, o.weight);
        overlayWeights_ += (overlayWeights_.empty() ? "" : ";") + std::string(one) + o.clip;
    }
    if (overlayWeights_.empty()) overlayWeights_ = "-";
    overlayClip_ = over.empty() ? "-" : over.front().clip;
    overlayWhy_ = swing.fireWhy().empty() ? "-" : swing.fireWhy();
    std::replace(overlayWhy_.begin(), overlayWhy_.end(), ' ', '_');
    if (over.empty()) sink_.setWeights(weights);
    else sink_.setLayers(layers);
    for (int i = 0; i < 3; i++) blendWeights_[i] = weights[i], blendPhases_[i] = phases[i], blendRates_[i] = rates[i];
    sink_.setRate(0.0f);
    sink_.setTimes(phases);
}

void AnimDriver::handBack(const GraphSwingAnim& swing) {
    if (!blendClips()) return stop();
    releaseSecs_ = swing.hero().Current(0)->blendSecs;
    const int top = int(std::max_element(blendWeights_, blendWeights_ + 3) - blendWeights_);
    const std::string dict = blendDicts_[top], clip = blendClips_[top];
    const float phase = blendPhases_[top], rate = blendRates_[top];
    blendDicts_[0] = dict, blendClips_[0] = clip;
    play(blendDicts_[0].c_str(), blendClips_[0].c_str(), 0.0f, kAnimHoldLast, phase);
    sink_.setRate(rate);
    handle_ = 0;
}

void AnimDriver::release() {
    if (clip_) sink_.stop(releaseSecs_);
    dict_ = clip_ = nullptr;
    entryLeft_ = 0.0f;
    entryHeld_ = false;
}

void AnimDriver::stop() {
    if (clip_) sink_.stop(kBlend);
    dict_ = clip_ = nullptr;
    entryLeft_ = 0.0f;
    entryHeld_ = false;
    handle_ = 0;
}

std::string AnimDriver::status() const {
    char buf[384];
    snprintf(buf, sizeof buf, "anim=%s:%s anim_plays=%d anim_note=%s fire_overlays=%d fire_clip=%s fire_why=%s", dict_ ? dict_ : "-",
             clip_ ? clip_ : "-", plays_, note_, overlays_, overlayClip_.c_str(), overlayWhy_.c_str());
    return buf;
}

}  // namespace msm2host
