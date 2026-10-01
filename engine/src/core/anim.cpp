#include "tse/anim.h"

#include <algorithm>
#include <cmath>

namespace tse {

ClipSet::ClipSet(const std::string& path) : file_(path) {
    clips_ = file_.get<fmt::Clip>("clips");
    anims_ = file_.get<fmt::ClipAnim>("anims");
    tracks_ = file_.get<fmt::ClipTrack>("tracks");
    values_ = file_.get<std::array<float, 4>>("values");
}

uint32_t ClipSet::find(std::string_view dict, std::string_view clip) const {
    for (uint32_t i = 0; i < clips_.size(); i++)
        if (dict == file_.str(clips_[i].dict) && clip == file_.str(clips_[i].name)) return i;
    fatal(file_.path() + ": no clip " + std::string(dict) + "/" + std::string(clip));
}

void ClipSet::sample(uint32_t clip, float t, const PedModel& ped, std::vector<BoneLocal>& pose) const {
    const fmt::Clip& c = clips_[clip];
    for (uint32_t ai = c.animStart; ai < c.animStart + c.animCount; ai++) {
        const fmt::ClipAnim& a = anims_[ai];
        float len = a.end - a.start;
        float u = t >= c.duration ? len : std::fmod(t * a.rate, len);
        float pos = (a.start + u) / a.duration * static_cast<float>(a.frames - 1);
        int f0 = std::clamp(static_cast<int>(pos), 0, static_cast<int>(a.frames) - 2);
        float w = std::clamp(pos - static_cast<float>(f0), 0.0f, 1.0f), wi = 1.0f - w;
        for (uint32_t ti = a.trackStart; ti < a.trackStart + a.trackCount; ti++) {
            const fmt::ClipTrack& tr = tracks_[ti];
            if (tr.track > 1) continue;
            int b = ped.boneByTag(tr.boneTag);
            if (b < 0) continue;
            const auto& v0 = values_[tr.valueStart + f0];
            const auto& v1 = values_[tr.valueStart + f0 + 1];
            BoneLocal& bl = pose[b];
            if (tr.track == 0) {
                bl.trans = {wi * v0[0] + w * v1[0], wi * v0[1] + w * v1[1], wi * v0[2] + w * v1[2]};
            } else {
                float q[4], l = 0;
                for (int k = 0; k < 4; k++) q[k] = wi * v0[k] + w * v1[k], l += q[k] * q[k];
                l = std::sqrt(l);
                for (int k = 0; k < 4; k++) bl.rot[k] = q[k] / l;
            }
        }
    }
}

void blendPose(std::vector<BoneLocal>& a, const std::vector<BoneLocal>& b, float w) {
    if (w <= 0) return;
    if (w >= 1) {
        a = b;
        return;
    }
    float wi = 1 - w;
    for (size_t i = 0; i < a.size(); i++) {
        BoneLocal& x = a[i];
        const BoneLocal& y = b[i];
        x.trans = {wi * x.trans.x + w * y.trans.x, wi * x.trans.y + w * y.trans.y, wi * x.trans.z + w * y.trans.z};
        x.scale = {wi * x.scale.x + w * y.scale.x, wi * x.scale.y + w * y.scale.y, wi * x.scale.z + w * y.scale.z};
        float d = x.rot[0] * y.rot[0] + x.rot[1] * y.rot[1] + x.rot[2] * y.rot[2] + x.rot[3] * y.rot[3];
        float s = d < 0 ? -w : w, l = 0;
        for (int k = 0; k < 4; k++) x.rot[k] = wi * x.rot[k] + s * y.rot[k], l += x.rot[k] * x.rot[k];
        l = std::sqrt(l);
        for (int k = 0; k < 4; k++) x.rot[k] /= l;
    }
}

void ClipPlayer::play(uint32_t clip, float blendIn, float blendOut, bool loop, bool holdLast) {
    for (Layer& l : layers_)
        if (!l.out) l.out = true, l.speed = -1.0f / blendIn;
    layers_.push_back({clip, 0, 1, 0, 1.0f / blendIn, 1.0f / blendOut, loop, holdLast, false});
}

void ClipPlayer::stop(float blendSeconds) {
    for (Layer& l : layers_)
        if (!l.out) l.out = true, l.speed = -1.0f / blendSeconds;
}

void ClipPlayer::setTime(float t) { layers_.back().time = t; }
void ClipPlayer::setRate(float rate) { layers_.back().rate = rate; }

void ClipPlayer::update(float dt) {
    for (Layer& l : layers_) {
        float d = clips_.duration(l.clip);
        l.time += l.rate * dt;
        if (l.loop) l.time = std::fmod(l.time, d);
        else if (l.time >= d) {
            l.time = d;
            if (!l.hold && !l.out) l.out = true, l.speed = -l.outSpeed;
        }
        l.weight = std::clamp(l.weight + l.speed * dt, 0.0f, 1.0f);
    }
    std::erase_if(layers_, [](const Layer& l) { return l.out && l.weight == 0; });
}

void ClipPlayer::pose(const PedModel& ped, std::vector<BoneLocal>& base) const {
    std::vector<BoneLocal> tmp;
    for (const Layer& l : layers_) {
        tmp = base;
        clips_.sample(l.clip, l.time, ped, tmp);
        blendPose(base, tmp, l.weight);
    }
}

}  // namespace tse
