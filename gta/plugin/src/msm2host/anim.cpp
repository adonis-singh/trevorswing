#include "anim.h"

#include <cstdio>
#include <stdexcept>

namespace msm2host {

namespace {

constexpr const char* kClassDict = "trevorswing@class";
constexpr const char* kDicts[] = {kClassDict, "trevorswing@release", "trevorswing@zip", "trevorswing@launch",
                                  "trevorswing@land"};
constexpr float kBlend = 0.25f;   // one-shots
constexpr float kRegrid = 0.1f;   // crossfade when the graph's variables move into another grid triangle

struct Clip {
    const char* dict;
    const char* clip;
};

// One-shot started when the traversal enters `m` (none for Jump/Fall/Swing; SwingJump only after a zip, a swing's
// release plays the graph).
const Clip* entryClip(Move m) {
    static const Clip jump{"trevorswing@release", "web_swing_jump_mid"};
    static const Clip zip{"trevorswing@zip", "web_zip_fwd"};
    static const Clip pull{"trevorswing@launch", "webzip_tohandplant_fwd_short"};
    static const Clip launch{"trevorswing@launch", "handspring_fwd"};
    switch (m) {
        case Move::SwingJump: return &jump;
        case Move::Zip: return &zip;
        case Move::LaunchPull: return &pull;
        case Move::LaunchAir: return &launch;
        default: return nullptr;
    }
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
    bool entered = a.move != move_;
    move_ = a.move;
    // After a swing the release's class (SwingAnim::jumpEnter) plays on layer 0 through the air until the landing
    // clip: the host runs no other air state that requests a layer-0 class.
    bool released = (a.move == Move::SwingRelease || a.move == Move::SwingJump || a.move == Move::Fall) && handle_ &&
                    !a.landSoon;
    if (a.move == Move::Swing || released) {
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
    static const char* toland = "air_toland";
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
