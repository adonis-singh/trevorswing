#include "anim.h"

#include <cstdio>

#include "natives.h"

namespace msm2host {

namespace {

constexpr const char* kDicts[] = {"trevorswing@swing", "trevorswing@release", "trevorswing@kick",
                                  "trevorswing@zip",   "trevorswing@launch",  "trevorswing@land"};
// AF_LOOPING, AF_HOLD_LAST_FRAME, AF_SECONDARY: on the secondary task slot (full body), so GTA's own in-air fall
// task, which replaces primary tasks once the ped falls, does not end the clip.
constexpr int kLoop = 1, kHoldLast = 2, kSecondary = 32;
constexpr float kBlend = 0.25f, kBlendKick = 0.15f;  // Web_Swing_RH_A transition blend times
constexpr float kKickLength = 18.0f / 30.0f;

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
    for (const char* d : kDicts) {
        if (STREAMING::HAS_ANIM_DICT_LOADED(d)) continue;
        STREAMING::REQUEST_ANIM_DICT(d);
        all = false;
    }
    return all;
}

void AnimDriver::play(int ped, const char* dict, const char* clip, float blend, int flags) {
    TASK::TASK_PLAY_ANIM(ped, dict, clip, 1.0f / blend, -1.0f / kBlend, -1, flags | kSecondary, 0.0f, false, false,
                         false);
    dict_ = dict;
    clip_ = clip;
    ++plays_;
}

void AnimDriver::update(int ped, const AnimState& a, float dt) {
    bool entered = a.move != move_;
    move_ = a.move;
    oneShotLeft_ = entered ? 0 : oneShotLeft_ - dt;
    if (a.move == Move::Swing) {
        if (a.kick) {
            play(ped, "trevorswing@kick", a.rightHand ? "web_swing_kick_rh" : "web_swing_kick_lh", kBlendKick, 0);
            oneShotLeft_ = kKickLength;
            return;
        }
        if (oneShotLeft_ > 0) return;
        const char* clip = a.rightHand ? "web_swing_rh_a" : "web_swing_lh_a";
        if (clip_ != clip) play(ped, "trevorswing@swing", clip, kBlend, kLoop);
        ENTITY::SET_ENTITY_ANIM_SPEED(ped, dict_, clip_, 0.0f);
        ENTITY::SET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_, a.swingTime);
        return;
    }
    if (entered) {
        if (const Clip* c = entryClip(a.move)) {
            play(ped, c->dict, c->clip, kBlend, kHoldLast);
            return;
        }
    }
    static const char* toland = "air_toland";
    if (a.landSoon && clip_ != toland) play(ped, "trevorswing@land", toland, kBlend, kHoldLast);
}

void AnimDriver::land(int ped) {
    play(ped, "trevorswing@land", "land_tocrouch", kBlend, 0);
    move_ = Move::Fall;
}

void AnimDriver::stop(int ped) {
    if (clip_) TASK::STOP_ANIM_TASK(ped, dict_, clip_, -1.0f / kBlend);
    dict_ = clip_ = nullptr;
    move_ = Move::Fall;
}

std::string AnimDriver::status(int ped) const {
    char buf[160];
    snprintf(buf, sizeof buf, "anim=%s:%s anim_playing=%d anim_time=%.3f anim_plays=%d", dict_ ? dict_ : "-",
             clip_ ? clip_ : "-", clip_ ? ENTITY::IS_ENTITY_PLAYING_ANIM(ped, dict_, clip_, 3) : 0,
             clip_ ? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_) : 0.0f, plays_);
    return buf;
}

}  // namespace msm2host
