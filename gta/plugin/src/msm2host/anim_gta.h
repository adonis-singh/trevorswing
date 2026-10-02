// ClipSink on the GTA player: single clips through TASK_PLAY_ANIM / SET_ENTITY_ANIM_*, three-clip blends through
// TASK_SCRIPTED_ANIMATION's three priorities / SET_ANIM_*.
#pragma once
#include <string>

#include "anim.h"

namespace msm2host {

class GtaClipSink final : public ClipSink {
public:
    int ped = 0;  // set by the host every tick

    void play(const char* dict, const char* clip, float blendIn, float blendOut, int flags) override;
    void playBlend(const char* dict, const std::string (&clips)[3], const float (&weights)[3], float phase,
                   float blendIn, float blendOut, int flags) override;
    void setWeights(const float (&weights)[3]) override;
    void setTime(float phase) override;
    void setRate(float rate) override;
    void stop(float blendOut) override;
    bool load(const char* dict) override;
    std::string status() const;

private:
    struct Pending {
        int frame = -1;  // GET_FRAME_COUNT of the playBlend call; -1: none
        std::string dict, clips[3];
        float weights[3] = {}, phase = 0, blendIn = 0, blendOut = 0;
        int flags = 0;
    };
    bool live();  // starts the pending blend once its frame has passed; false while it waits
    void start();

    Pending pending_;
    const char* dict_ = nullptr;
    const char* clip_ = nullptr;
    bool blend_ = false;  // a TASK_SCRIPTED_ANIMATION blend plays (secondary task, one clip per priority)
    std::string blendDict_, blendClips_[3];  // storage the task's ANIM_DATA points at
};

}  // namespace msm2host
