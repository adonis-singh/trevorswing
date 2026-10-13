// ClipSink on the GTA player: single clips through TASK_PLAY_ANIM / SET_ENTITY_ANIM_*, three-clip blends through
// TASK_SCRIPTED_ANIMATION's three priorities / SET_ANIM_*.
#pragma once
#include <string>

#include "anim.h"

namespace msm2host {

class GtaClipSink final : public ClipSink {
public:
    int ped = 0;  // set by the host every tick

    void play(const char* dict, const char* clip, float blendIn, float blendOut, int flags, float phase) override;
    void playBlend(const std::string (&dicts)[3], const std::string (&clips)[3], const float (&weights)[3],
                   const float (&phases)[3], float blendIn, float blendOut, int flags) override;
    void setFilters(const uint32_t (&filters)[3]) override;
    void setWeights(const float (&weights)[3]) override;
    void setLayers(const float (&layers)[3]) override;
    void setTimes(const float (&phases)[3]) override;
    void setRate(float rate) override;
    void stop(float blendOut) override;
    bool load(const char* dict) override;
    float playTime() const override;
    std::string status() const;
    bool lost() const override { return clip_ && !playing(); }
    bool playing() const;  // the clip play() started is playing (IS_ENTITY_PLAYING_ANIM)

private:
    const char* dict_ = nullptr;
    const char* clip_ = nullptr;
    uint32_t filters_[3] = {};  // setFilters(): the next playBlend()'s bone filters
    bool blend_ = false;  // a TASK_SCRIPTED_ANIMATION blend plays (secondary task, one clip per priority)
    std::string blendDicts_[3], blendClips_[3];  // storage the task's ANIM_DATA points at
};

}  // namespace msm2host
