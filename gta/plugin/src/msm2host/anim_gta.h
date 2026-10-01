// ClipSink on the GTA player: TASK_PLAY_ANIM and SET_ENTITY_ANIM_*.
#pragma once
#include <string>

#include "anim.h"

namespace msm2host {

class GtaClipSink final : public ClipSink {
public:
    int ped = 0;  // set by the host every tick

    void play(const char* dict, const char* clip, float blendIn, float blendOut, int flags) override;
    void setTime(float phase) override;
    void setRate(float rate) override;
    void stop(float blendOut) override;
    bool load(const char* dict) override;
    std::string status() const;

private:
    const char* dict_ = nullptr;
    const char* clip_ = nullptr;
};

}  // namespace msm2host
