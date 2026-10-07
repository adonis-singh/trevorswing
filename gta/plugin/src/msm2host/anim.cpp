#include "anim.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace msm2host {

namespace {

constexpr float kBlend = 0.25f;   // one-shots

// The moves whose ported states request their classes on the hero graph's layer 0: the swing, the Jump and Fall
// states of the air driver (HostFallProc), the point launch (HostLaunch), the wall run (HostWallRun) and
// the wall crawl (HostWallCrawl), the sprint mount (HostSprintMount), the pivot before a ledge drop
// (HostPivotDismount), the perch (HostBeam), the ledge grab (HostScaledLedge, HostLedgeVault), the web zip (HostZip),
// the ledge crest (HostLedgeCrest), the slingshot (HostSlingshot), the vault dismount (HostVaultDismount), the swing
// kick (HostSwingKick), the web wings glide (HostWings) and the dodge onto a wall (HostDodgeToWall).
bool onGraph(Move m) {
    return m == Move::Swing || m == Move::Jump || m == Move::Fall || m == Move::SwingRelease ||
           m == Move::SwingJump || m == Move::Zip || m == Move::LedgeCrest || m == Move::LaunchAir ||
           m == Move::LaunchPull || m == Move::WallRun || m == Move::WallCrawl || m == Move::SprintMount ||
           m == Move::PivotDismount || m == Move::Perch || m == Move::ScaledLedge || m == Move::LedgeVault ||
           m == Move::Slingshot || m == Move::VaultDismount || m == Move::Ground || m == Move::SwingKick ||
           m == Move::Glide || m == Move::DodgeToWall || m == Move::MeleeSynced ||
           m == Move::WallFlop || m == Move::WebStrike;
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
                           const float (&phases)[3], float blend, char why) {
    start_ = why;
    for (int i = 0; i < 3; i++) blendDicts_[i] = dicts[i], blendClips_[i] = clips[i];
    if (!clip_) entryLeft_ = blend;
    blend = std::max(blend, entryLeft_);
    taskBlend_ = blend;
    sink_.playBlend(blendDicts_, blendClips_, weights, phases, blend, kBlend, kAnimHoldLast | kAnimSecondary);
    dict_ = blendDicts_[0].c_str();
    clip_ = blendClips_[0].c_str();
    ++plays_;
}

void AnimDriver::update(const AnimState& a, const GraphSwingAnim& swing, float dt) {
    entryLeft_ = std::max(0.0f, entryLeft_ - dt);
    start_ = '-';
    if (!onGraph(a.move)) {
        handle_ = 0;
        return;
    }
    // Each instance's share of the layer pose: Graph::Advance blends instance k onto the ones before it at its entry
    // weight f[k], so its share is f[k] times (1 - f[j]) of every later one; its clips split it by their grid weights.
    struct Slot {
        std::string dict, clip;
        float phase, weight, rate;
    };
    const std::vector<ClipPlay> layer = swing.layer();
    if (layer.empty()) return;  // the graph composed no new pose this frame: the playing clips stay
    // MSM2 mode's first frame: the graph composed it before the entered state set its variables (Idle's grid at X 0,
    // Lean 0, then X 0.5, Lean 0.7 from the next frame). A task for it was replaced by the next frame's, and each task
    // GTA starts jumps on its first blend frame (claude-swap: 0.15 m twice on the right hand). GTA's pose stays.
    if (!clip_ && !entryHeld_) {
        entryHeld_ = true;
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
    // GTA's task has three priorities. More clips (a crossfade between two grid blends): the three with the largest
    // shares, scaled to the whole, so the graph's crossfade stays in the weights (the newest instance's clips alone over
    // GTA's task blend showed MSM2's outgoing Run as Move_Outro's grid at a quarter on GTA's first blend frame: the feet
    // 0.20-0.35 m in a frame at stops where MSM2's moved 0.01-0.05 m, claude-swap).
    const ClipPlay top = swing.current();
    if (slots.size() > 3) {
        std::partial_sort(slots.begin(), slots.begin() + 3, slots.end(),
                          [](const Slot& x, const Slot& y) { return x.weight > y.weight; });
        slots.resize(3);
        const float sum = slots[0].weight + slots[1].weight + slots[2].weight;
        for (Slot& sl : slots) sl.weight /= sum;
    }
    // The playing task is kept while each slot's clip is at a priority of it (each priority once); a new one holds slot
    // k at priority k, its free priorities repeating slot 0 at weight 0.
    int at[3] = {-1, -1, -1};
    bool same = clip_ && clip_ == blendClips_[0].c_str();
    bool used[3] = {};
    for (size_t k = 0; same && k < slots.size(); k++) {
        for (int c = 0; c < 3 && at[k] < 0; c++)
            if (!used[c] && blendDicts_[c] == slots[k].dict && blendClips_[c] == slots[k].clip) at[k] = c;
        if (at[k] < 0) same = false;
        else used[at[k]] = true;
    }
    std::string dicts[3], clips[3];
    float weights[3] = {}, phases[3], rates[3];
    for (int c = 0; c < 3; c++) {
        dicts[c] = same ? blendDicts_[c] : slots[0].dict;
        clips[c] = same ? blendClips_[c] : slots[0].clip;
        phases[c] = slots[0].phase;
        rates[c] = slots[0].rate;
    }
    for (size_t k = 0; k < slots.size(); k++) {
        const int c = same ? at[k] : int(k);
        dicts[c] = slots[k].dict, clips[c] = slots[k].clip, weights[c] = slots[k].weight, phases[c] = slots[k].phase;
        rates[c] = slots[k].rate;
    }
    // A new task (GTA's clips cannot change in a playing one) holds the layer's clips at the graph's shares from its
    // first frame, so the graph's blends are in its weights and it cuts in. GTA shows it two frames late and keeps the
    // playing one until then; a blend-in on top only blended from that held pose (the feet 0.02-0.05 m further off
    // MSM2's per frame after a task start over 3 or 5 frames, claude-swap). The first after MSM2 mode starts blends in
    // over the class's blend-in from another class (its word 14: Idle 0.35 s, Fall_Cycle 0.25 s; the instance's own is
    // 0 for a state that requests its class with a cut, as the Fall entry), GTA's pose being another class MSM2 never
    // has; cut, the whole pose went to MSM2's Idle in one frame (claude-swap: the right hand 0.4 m from a rifle hold),
    // and the root turned 26-90 deg at the entries after the wheel, the phone, a car and a respawn (claude-ground
    // modeswitch-20261006). Tasks started inside it blend over what is left of it (playBlend).
    // A class the graph cuts to (its authored blend-in 0 s: Fastfall_Land_Roll, Crawl_ToWallJump) is logged as 'C'.
    const bool cut = top.handle != handle_ && top.blendIn == 0.0f;
    if (!same) playBlend(dicts, clips, weights, phases, clip_ ? 0.0f : top.classBlend, !clip_ ? 'E' : cut ? 'C' : 'N');
    handle_ = top.handle;
    sink_.setWeights(weights);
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
    char buf[128];
    snprintf(buf, sizeof buf, "anim=%s:%s anim_plays=%d", dict_ ? dict_ : "-", clip_ ? clip_ : "-", plays_);
    return buf;
}

}  // namespace msm2host
