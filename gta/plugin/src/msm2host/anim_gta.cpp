#include "anim_gta.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "natives.h"

namespace msm2host {

namespace {
constexpr float kCutSpeed = 1000.0f;  // blend speed for a zero blend time
float speed(float blend) { return blend < 1e-4f ? kCutSpeed : 1.0f / blend; }

// A new anim task starts at the ped's next task update; without this, GTA's own pose shows for that frame.
void startNow(int ped) { PED::FORCE_PED_AI_AND_ANIMATION_UPDATE(ped, false, false); }

constexpr int kLow = 0;        // ANIM_DATA priority slot the blends use
constexpr int kThreeWay = 2;   // ANIM_DATA type: APT_3_WAY_BLEND (0 = empty)

// Script ANIM_DATA: 22 eight-byte script slots. type; per clip {dict, clip, phase, rate, weight} x3; filter,
// blend in s, blend out s, time to play (-1 = clip length), flags, ik flags.
struct AnimData {
    uint64_t slot[22] = {};
    void i(int k, int v) { slot[k] = uint32_t(v); }
    void f(int k, float v) { std::memcpy(&slot[k], &v, 4); }
    void s(int k, const char* p) { slot[k] = reinterpret_cast<uintptr_t>(p); }
};
}  // namespace

void GtaClipSink::play(const char* dict, const char* clip, float blendIn, float blendOut, int flags) {
    TASK::TASK_PLAY_ANIM(ped, dict, clip, speed(blendIn), -speed(blendOut), -1, flags, 0.0f, false, false, false);
    startNow(ped);
    dict_ = dict;
    clip_ = clip;
    blend_ = false;
}

void GtaClipSink::playBlend(const char* dict, const std::string (&clips)[3], const float (&weights)[3], float blendIn,
                            float blendOut, int flags) {
    blendDict_ = dict;
    AnimData low, none;
    low.i(0, kThreeWay);
    for (int c = 0; c < 3; c++) {
        blendClips_[c] = clips[c];
        low.s(1 + 5 * c, blendDict_.c_str());
        low.s(2 + 5 * c, blendClips_[c].c_str());
        low.f(3 + 5 * c, 0.0f);
        low.f(4 + 5 * c, 0.0f);
        low.f(5 + 5 * c, weights[c]);
    }
    low.f(17, blendIn);
    low.f(18, blendOut);
    low.i(19, -1);
    low.i(20, flags);
    TASK::TASK_SCRIPTED_ANIMATION(ped, reinterpret_cast<int*>(low.slot), reinterpret_cast<int*>(none.slot),
                                  reinterpret_cast<int*>(none.slot), blendIn, blendOut);
    startNow(ped);
    dict_ = blendDict_.c_str();
    clip_ = blendClips_[0].c_str();
    blend_ = true;
}

void GtaClipSink::setWeights(const float (&weights)[3]) {
    for (int c = 0; c < 3; c++) TASK::SET_ANIM_WEIGHT(ped, weights[c], kLow, c, true);
}

void GtaClipSink::setTime(float phase) {
    if (blend_) TASK::SET_ANIM_PHASE(ped, phase, kLow, true);
    else ENTITY::SET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_, phase);
}

void GtaClipSink::setRate(float rate) {
    if (blend_) TASK::SET_ANIM_RATE(ped, rate, kLow, true);
    else ENTITY::SET_ENTITY_ANIM_SPEED(ped, dict_, clip_, rate);
}

void GtaClipSink::stop(float blendOut) {
    if (blend_) TASK::STOP_ANIM_PLAYBACK(ped, kLow, true);
    else TASK::STOP_ANIM_TASK(ped, dict_, clip_, -speed(blendOut));
    dict_ = clip_ = nullptr;
    blend_ = false;
}

bool GtaClipSink::load(const char* dict) {
    if (STREAMING::HAS_ANIM_DICT_LOADED(dict)) return true;
    STREAMING::REQUEST_ANIM_DICT(dict);
    return false;
}

std::string GtaClipSink::status() const {
    char buf[96];
    snprintf(buf, sizeof buf, "anim_blend=%d anim_playing=%d anim_time=%.3f", blend_,
             clip_ ? ENTITY::IS_ENTITY_PLAYING_ANIM(ped, dict_, clip_, 3) : 0,
             clip_ ? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_) : 0.0f);
    return buf;
}

}  // namespace msm2host
