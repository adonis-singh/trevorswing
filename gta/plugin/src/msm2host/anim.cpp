#include "anim.h"

#include <cstdio>
#include <stdexcept>

namespace msm2host {

namespace {

constexpr const char* kClassDict = "trevorswing@class";
constexpr const char* kDicts[] = {kClassDict, "trevorswing@zip", "trevorswing@land"};
constexpr float kBlend = 0.25f;   // one-shots
constexpr float kRegrid = 0.1f;   // crossfade when the graph's variables move into another grid triangle

struct Clip {
    const char* dict;
    const char* clip;
};

// One-shot started when the traversal enters `m` (the states that do not request their class on the graph).
const Clip* entryClip(Move m) {
    static const Clip zip{"trevorswing@zip", "web_zip_fwd"};
    return m == Move::Zip ? &zip : nullptr;
}

// The moves whose ported states request their classes on the hero graph's layer 0: the swing, the Jump and Fall
// states of the air driver (SwingAnim::airEnter), the point launch (HostLaunch), the wall run (HostWallRun) and
// the wall crawl (HostWallCrawl) and the sprint mount (HostSprintMount).
bool onGraph(Move m) {
    return m == Move::Swing || m == Move::Jump || m == Move::Fall || m == Move::SwingRelease ||
           m == Move::SwingJump || m == Move::LaunchAir || m == Move::LaunchPull || m == Move::WallRun ||
           m == Move::WallCrawl || m == Move::SprintMount;
}

}  // namespace

bool AnimDriver::load() {
    bool all = true;
    for (const char* d : kDicts) all &= sink_.load(d);
    return all;
}

// AF_SECONDARY: on the secondary task slot (full body), so GTA's own in-air fall task, which replaces primary
// tasks once the ped falls, does not end the clip.
void AnimDriver::play(const char* dict, const char* clip, float blend, int flags) {
    sink_.play(dict, clip, blend, kBlend, flags | kAnimSecondary);
    dict_ = dict;
    clip_ = clip;
    ++plays_;
}

void AnimDriver::playBlend(const ClipPlay& c, float blend) {
    for (int i = 0; i < 3; i++) blendClips_[i] = c.clips[i];
    sink_.playBlend(kClassDict, blendClips_, c.weights, blend, kBlend, kAnimHoldLast | kAnimSecondary);
    dict_ = kClassDict;
    clip_ = blendClips_[0].c_str();
    ++plays_;
}

void AnimDriver::update(const AnimState& a, const GraphSwingAnim& swing) {
    static const char* toland = "air_toland";
    bool entered = a.move != move_;
    move_ = a.move;
    // The landing clip, once started, holds until the next state (MSM2's landing class stays layer 0's current).
    bool landing = clip_ == toland && !entered;
    if (onGraph(a.move) && !a.landSoon && !landing) {
        const ClipPlay top = swing.current();
        bool sameClips = clip_ == blendClips_[0].c_str() && top.clips[0] == blendClips_[0] &&
                         top.clips[1] == blendClips_[1] && top.clips[2] == blendClips_[2];
        if (top.handle != handle_) playBlend(top, top.blendIn);
        else if (!sameClips) playBlend(top, kRegrid);
        handle_ = top.handle;
        sink_.setWeights(top.weights);
        for (int i = 0; i < 3; i++) blendWeights_[i] = top.weights[i];
        sink_.setRate(0.0f);
        sink_.setTime(top.phase);
        return;
    }
    handle_ = 0;
    if (entered) {
        if (const Clip* c = entryClip(a.move)) {
            play(c->dict, c->clip, kBlend, kAnimHoldLast);
            return;
        }
    }
    if (a.landSoon && clip_ != toland) play("trevorswing@land", toland, kBlend, kAnimHoldLast);
}

void AnimDriver::land() {
    play("trevorswing@land", "land_tocrouch", kBlend, 0);
    move_ = Move::Fall;
    handle_ = 0;
}

void AnimDriver::stop() {
    if (clip_) sink_.stop(kBlend);
    dict_ = clip_ = nullptr;
    move_ = Move::Fall;
    handle_ = 0;
}

std::string AnimDriver::status() const {
    char buf[128];
    snprintf(buf, sizeof buf, "anim=%s:%s anim_plays=%d", dict_ ? dict_ : "-", clip_ ? clip_ : "-", plays_);
    return buf;
}

}  // namespace msm2host
