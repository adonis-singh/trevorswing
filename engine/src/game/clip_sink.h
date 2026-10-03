// msm2host::ClipSink over tse::ClipPlayer: tse_game plays the GTA host's clips (msm2host::AnimDriver) from clips.tsc,
// which holds every trevorswing@* dictionary.
#pragma once
#include <string>

#include "anim.h"
#include "tse/anim.h"

class EngineClipSink final : public msm2host::ClipSink {
    const tse::ClipSet& clips_;
    uint32_t first_ = 0;

public:
    explicit EngineClipSink(const tse::ClipSet& clips) : clips_(clips), player(clips) {}

    void play(const char* dict, const char* clip, float blendIn, float blendOut, int flags) override {
        first_ = clips_.find(dict, clip);
        player.play(first_, blendIn, blendOut, flags & msm2host::kAnimLoop, flags & msm2host::kAnimHoldLast);
    }
    void playBlend(const char* dict, const std::string (&clips)[3], const float (&weights)[3], float phase,
                   float blendIn, float blendOut, int flags) override {
        uint32_t ids[3];
        for (int i = 0; i < 3; i++) ids[i] = clips_.find(dict, clips[i]);
        first_ = ids[0];
        player.playBlend(ids, weights, blendIn, blendOut, flags & msm2host::kAnimLoop, flags & msm2host::kAnimHoldLast);
        setTime(phase);
    }
    void setWeights(const float (&weights)[3]) override { player.setWeights(weights); }
    void setTime(float phase) override { player.setTime(phase * clips_.duration(first_)); }
    void setRate(float rate) override { player.setRate(rate); }
    void stop(float blendOut) override { player.stop(blendOut); }
    bool load(const char*) override { return true; }
    bool playing() const { return player.current(first_); }

    tse::ClipPlayer player;
};
