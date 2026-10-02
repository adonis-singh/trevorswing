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

void GtaClipSink::play(const char* dict, const char* clip, float blendIn, float blendOut, int flags) {
    TASK::TASK_PLAY_ANIM(ped, dict, clip, speed(blendIn), -speed(blendOut), -1, flags, 0.0f, false, false, false);
    startNow(ped);
    pending_.frame = -1;
    dict_ = dict;
    clip_ = clip;
    blend_ = false;
}

// After startNow a task's blend-in shows two frames in: weight 2 dt / T on its first frame, then + dt / T per frame
// (blendprobe-20261002-203735: 0.1 s gives 0.344, 0.506, 0.667, 0.848, 1). A new graph instance has weight 0 on its
// request frame and dt / T on the next, so the task starts on the next frame over T + dt and reaches 1 on the
// graph's frame; a cut starts on the next frame too.
void GtaClipSink::playBlend(const char* dict, const std::string (&clips)[3], const float (&weights)[3], float phase,
                            float blendIn, float blendOut, int flags) {
    pending_.frame = MISC::GET_FRAME_COUNT();
    pending_.dict = dict;
    for (int c = 0; c < 3; c++) {
        pending_.clips[c] = clips[c];
        pending_.weights[c] = weights[c];
    }
    pending_.phase = phase;
    pending_.blendIn = blendIn;
    pending_.blendOut = blendOut;
    pending_.flags = flags;
}

bool GtaClipSink::live() {
    if (pending_.frame < 0) return true;
    if (MISC::GET_FRAME_COUNT() == pending_.frame) return false;
    start();
    return true;
}

void GtaClipSink::start() {
    const Pending& p = pending_;
    blendDict_ = p.dict;
    const float blendIn = p.blendIn > 0.0f ? p.blendIn + MISC::GET_FRAME_TIME() : 0.0f;
    float pw[3];
    priorityWeights(p.weights, pw);
    AnimData data[3];
    for (int c = 0; c < 3; c++) {
        blendClips_[c] = p.clips[c];
        AnimData& d = data[c];
        d.i(0, kSingle);
        d.s(1, blendDict_.c_str());
        d.s(2, blendClips_[c].c_str());
        d.f(3, p.phase);
        d.f(4, 0.0f);
        d.f(5, pw[c]);
        d.f(17, blendIn);
        d.f(18, p.blendOut);
        d.i(19, -1);
        d.i(20, p.flags);
    }
    TASK::TASK_SCRIPTED_ANIMATION(ped, reinterpret_cast<int*>(data[0].slot), reinterpret_cast<int*>(data[1].slot),
                                  reinterpret_cast<int*>(data[2].slot), blendIn, p.blendOut);
    startNow(ped);
    pending_.frame = -1;
    dict_ = blendDict_.c_str();
    clip_ = blendClips_[0].c_str();
    blend_ = true;
}

void GtaClipSink::setWeights(const float (&weights)[3]) {
    if (!live()) return;
    float pw[3];
    priorityWeights(weights, pw);
    for (int c = 0; c < 3; c++) TASK::SET_ANIM_WEIGHT(ped, pw[c], c, 0, true);
}

void GtaClipSink::setTime(float phase) {
    if (!live()) return;
    if (!blend_) {
        ENTITY::SET_ENTITY_ANIM_CURRENT_TIME(ped, dict_, clip_, phase);
        return;
    }
    for (int c = 0; c < 3; c++) TASK::SET_ANIM_PHASE(ped, phase, c, true);
}

void GtaClipSink::setRate(float rate) {
    if (!live()) return;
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
    pending_.frame = -1;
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
