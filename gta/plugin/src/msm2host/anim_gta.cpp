#include "anim_gta.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <stdexcept>

#include "natives.h"

namespace msm2host {

namespace {
constexpr float kCutSpeed = 1000.0f;  // blend speed for a zero blend time
float speed(float blend) { return blend < 1e-4f ? kCutSpeed : 1.0f / blend; }

// A new anim task starts at the ped's next task update; without this, GTA's own pose shows for that frame.
void startNow(int ped) { PED::FORCE_PED_AI_AND_ANIMATION_UPDATE(ped, false, false); }

constexpr int kSingle = 1;  // ANIM_DATA type: APT_SINGLE_ANIM (0 = empty)

// Script ANIM_DATA: 22 eight-byte script slots. type; per clip {dict, clip, phase, rate, weight} x3; filter,
// blend in s, blend out s, time to play (-1 = clip length), flags, ik flags.
struct AnimData {
    uint64_t slot[22] = {};
    void i(int k, int v) { slot[k] = uint32_t(v); }
    void f(int k, float v) { std::memcpy(&slot[k], &v, 4); }
    void s(int k, const char* p) { slot[k] = reinterpret_cast<uintptr_t>(p); }
};

// Grid clip c plays on priority c (low, mid, high), each layered over the ones below by its weight, so barycentric
// weights w become low 1, mid w1 / (w0 + w1), high w2. One clip per priority because SET_ANIM_PHASE / RATE take no
// clip index: in an APT_3_WAY_BLEND only clip 0 follows them (sbs-20261002-021649, clips 1 and 2 held at phase 0).
void priorityWeights(const float (&w)[3], float (&out)[3]) {
    const float below = w[0] + w[1];
    out[0] = 1.0f;
    out[1] = below > 0.0f ? w[1] / below : 0.0f;
    out[2] = w[2];
}
}  // namespace

// TASK_PLAY_ANIM's eighth argument is the start phase: SET_ENTITY_ANIM_CURRENT_TIME on the frame the task is given
// does not reach it before its first pose (pose-falllanding-20261005-173415: the held roll restarted upside down).
void GtaClipSink::play(const char* dict, const char* clip, float blendIn, float blendOut, int flags, float phase) {
    TASK::TASK_PLAY_ANIM(ped, dict, clip, speed(blendIn), -speed(blendOut), -1, flags, phase, false, false, false);
    startNow(ped);
    dict_ = dict;
    clip_ = clip;
    blend_ = false;
}

// After startNow a task's blend-in shows two frames in: weight 2 dt / blend on its first frame, then + dt / blend per frame
// (blendprobe-20261002-203735: 0.1 s gives 0.344, 0.506, 0.667, 0.848, 1). The instance AnimDriver starts has had one
// frame of its blend (weight dt / T), so T + dt ends the task's blend on the instance's last blend frame.
void GtaClipSink::playBlend(const std::string (&dicts)[3], const std::string (&clips)[3], const float (&weights)[3],
                            const float (&phases)[3], float blendIn, float blendOut, int flags) {
    const float blend = blendIn > 0.0f ? blendIn + MISC::GET_FRAME_TIME() : 0.0f;
    float pw[3];
    priorityWeights(weights, pw);
    AnimData data[3];
    for (int c = 0; c < 3; c++) {
        blendDicts_[c] = dicts[c];
        blendClips_[c] = clips[c];
        AnimData& d = data[c];
        d.i(0, kSingle);
        d.s(1, blendDicts_[c].c_str());
        d.s(2, blendClips_[c].c_str());
        d.f(3, phases[c]);
        d.f(4, 0.0f);
        d.f(5, pw[c]);
        d.i(16, int(filters_[c]));
        d.f(17, blend);
        d.f(18, blendOut);
        d.i(19, -1);
        d.i(20, flags);
    }
    std::fill(std::begin(filters_), std::end(filters_), 0u);
    TASK::TASK_SCRIPTED_ANIMATION(ped, reinterpret_cast<int*>(data[0].slot), reinterpret_cast<int*>(data[1].slot),
                                  reinterpret_cast<int*>(data[2].slot), blend, blendOut);
    startNow(ped);
    dict_ = blendDicts_[0].c_str();
    clip_ = blendClips_[0].c_str();
    blend_ = true;
}

void GtaClipSink::setFilters(const uint32_t (&filters)[3]) { std::copy(std::begin(filters), std::end(filters), filters_); }

void GtaClipSink::setWeights(const float (&weights)[3]) {
    float pw[3];
    priorityWeights(weights, pw);
    for (int c = 0; c < 3; c++) TASK::SET_ANIM_WEIGHT(ped, pw[c], c, 0, true);
}

// An AI ped's scripted animation is its primary task and the player's his secondary one (setTimes): the weights go to both slots, as the phases do. With the secondary slot
// alone a bot's arm overlay stayed at the weight 0 it started with (sessions y33d / y33f of docs/log/claude-yankport.md: the arms' bones identical with and without it).
void GtaClipSink::setLayers(const float (&layers)[3]) {
    for (int c = 0; c < 3; c++) {
        TASK::SET_ANIM_WEIGHT(ped, layers[c], c, 0, true);
        TASK::SET_ANIM_WEIGHT(ped, layers[c], c, 0, false);
    }
}

// The scripted animation is the player's secondary task and an AI ped's primary one (TASK_SCRIPTED_ANIMATION on a taken
// ped): the phase goes to both slots. With the secondary slot alone a bot's clip stayed at its start phase for the
// whole reaction (session fin-ped-20261011-172518: sent 0.22 .. 0.80, GTA's clip time 0.22 throughout).
void GtaClipSink::setTimes(const float (&phases)[3]) {
    for (int c = 0; c < 3; c++) {
        TASK::SET_ANIM_PHASE(ped, phases[c], c, true);
        TASK::SET_ANIM_PHASE(ped, phases[c], c, false);
    }
}

void GtaClipSink::setRate(float rate) {
    if (!blend_) {
        ENTITY::SET_ENTITY_ANIM_SPEED(ped, dict_, clip_, rate);
        return;
    }
    for (int c = 0; c < 3; c++) TASK::SET_ANIM_RATE(ped, rate, c, true);
}

void GtaClipSink::stop(float blendOut) {
    if (blend_)
        for (int c = 0; c < 3; c++) TASK::STOP_ANIM_PLAYBACK(ped, c, true);
    else TASK::STOP_ANIM_TASK(ped, dict_, clip_, -speed(blendOut));
    dict_ = clip_ = nullptr;
    blend_ = false;
}

bool GtaClipSink::load(const char* dict) {
    if (STREAMING::HAS_ANIM_DICT_LOADED(dict)) return true;
    STREAMING::REQUEST_ANIM_DICT(dict);
    return false;
}

float GtaClipSink::playTime() const {
    return playing() ? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_) : -1.0f;
}

bool GtaClipSink::playing() const { return clip_ && ENTITY::IS_ENTITY_PLAYING_ANIM(ped, dict_, clip_, 3); }

std::string GtaClipSink::status() const {
    char buf[96];
    snprintf(buf, sizeof buf, "anim_blend=%d anim_playing=%d anim_time=%.3f", blend_,
             clip_ ? ENTITY::IS_ENTITY_PLAYING_ANIM(ped, dict_, clip_, 3) : 0,
             clip_ ? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_) : 0.0f);
    return buf;
}

}  // namespace msm2host
