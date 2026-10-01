#include "anim_gta.h"

#include <cstdio>

#include "natives.h"

namespace msm2host {

namespace {
constexpr float kCutSpeed = 1000.0f;  // blend speed for a zero blend time
float speed(float blend) { return blend < 1e-4f ? kCutSpeed : 1.0f / blend; }
}  // namespace

void GtaClipSink::play(const char* dict, const char* clip, float blendIn, float blendOut, int flags) {
    TASK::TASK_PLAY_ANIM(ped, dict, clip, speed(blendIn), -speed(blendOut), -1, flags, 0.0f, false, false, false);
    dict_ = dict;
    clip_ = clip;
}

void GtaClipSink::setTime(float phase) { ENTITY::SET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_, phase); }

void GtaClipSink::setRate(float rate) { ENTITY::SET_ENTITY_ANIM_SPEED(ped, dict_, clip_, rate); }

void GtaClipSink::stop(float blendOut) {
    TASK::STOP_ANIM_TASK(ped, dict_, clip_, -speed(blendOut));
    dict_ = clip_ = nullptr;
}

bool GtaClipSink::load(const char* dict) {
    if (STREAMING::HAS_ANIM_DICT_LOADED(dict)) return true;
    STREAMING::REQUEST_ANIM_DICT(dict);
    return false;
}

std::string GtaClipSink::status() const {
    char buf[96];
    snprintf(buf, sizeof buf, "anim_playing=%d anim_time=%.3f",
             clip_ ? ENTITY::IS_ENTITY_PLAYING_ANIM(ped, dict_, clip_, 3) : 0,
             clip_ ? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_) : 0.0f);
    return buf;
}

}  // namespace msm2host
