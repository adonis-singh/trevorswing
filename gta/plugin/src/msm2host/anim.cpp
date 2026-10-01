#include "anim.h"

#include <cstdio>
#include <stdexcept>

namespace msm2host {

namespace {

constexpr const char* kClassDict = "trevorswing@class";
constexpr const char* kDicts[] = {kClassDict, "trevorswing@release", "trevorswing@zip", "trevorswing@launch",
                                  "trevorswing@land"};
constexpr float kBlend = 0.25f;  // one-shots

struct Clip {
    const char* dict;
    const char* clip;
};

// One-shot started when the traversal enters `m` (none for Jump/Fall/Swing).
const Clip* entryClip(Move m) {
    static const Clip release{"trevorswing@release", "web_swing_release_mid"};
    static const Clip jump{"trevorswing@release", "web_swing_jump_mid"};
    static const Clip zip{"trevorswing@zip", "web_zip_fwd"};
    static const Clip pull{"trevorswing@launch", "webzip_tohandplant_fwd_short"};
    static const Clip launch{"trevorswing@launch", "handspring_fwd"};
    switch (m) {
        case Move::SwingRelease: return &release;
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

void AnimDriver::update(const AnimState& a, const std::vector<ClipPlay>& layer0) {
    bool entered = a.move != move_;
    move_ = a.move;
    if (a.move == Move::Swing) {
        if (layer0.empty()) throw std::runtime_error("swing with no graph instance on layer 0");
        const ClipPlay& top = layer0.back();
        if (top.handle != handle_) {
            clipName_ = top.clip;
            play(kClassDict, clipName_.c_str(), top.blendIn, kAnimHoldLast);
            handle_ = top.handle;
        }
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
