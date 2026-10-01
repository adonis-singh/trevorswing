// Animation clips (clips.tsc) on the player ped, and a clip player that layers clips the way the GTA host drives
// TASK_PLAY_ANIM: each play blends in over its blend time while every older layer blends out at the same speed.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "tse/cache.h"
#include "tse/ped.h"

namespace tse {

class ClipSet {
public:
    explicit ClipSet(const std::string& path);
    uint32_t find(std::string_view dict, std::string_view clip) const;  // fatal if absent
    float duration(uint32_t clip) const { return clips_[clip].duration; }
    const char* name(uint32_t clip) const { return file_.str(clips_[clip].name); }
    // Bone translation/rotation tracks of the clip at clip time t (seconds) written over pose; bones the clip does
    // not animate keep their value. Frames are interpolated linearly (rotations: normalised lerp, CodeWalker FastLerp).
    void sample(uint32_t clip, float t, const PedModel& ped, std::vector<BoneLocal>& pose) const;

private:
    CacheFile file_;
    std::span<const fmt::Clip> clips_;
    std::span<const fmt::ClipAnim> anims_;
    std::span<const fmt::ClipTrack> tracks_;
    std::span<const std::array<float, 4>> values_;
};

// a = a + (b - a) * w per bone (translations lerp, rotations normalised lerp along the shorter arc).
void blendPose(std::vector<BoneLocal>& a, const std::vector<BoneLocal>& b, float w);

class ClipPlayer {
public:
    explicit ClipPlayer(const ClipSet& clips) : clips_(clips) {}
    // A clip that is neither looped nor held blends out over blendOut when it ends.
    void play(uint32_t clip, float blendIn, float blendOut, bool loop, bool holdLast);
    void stop(float blendSeconds);  // blends every layer out
    void setTime(float t);          // newest layer: clip time in seconds
    void setRate(float rate);       // newest layer
    void update(float dt);
    // Poses the layers over base (the pose under them: rest or locomotion), oldest first.
    void pose(const PedModel& ped, std::vector<BoneLocal>& base) const;
    // The newest layer plays this clip and is not blending out.
    bool current(uint32_t clip) const { return !layers_.empty() && layers_.back().clip == clip && !layers_.back().out; }

private:
    struct Layer {
        uint32_t clip;
        float time, rate, weight, speed, outSpeed;  // speed: weight change per second
        bool loop, hold, out;
    };
    const ClipSet& clips_;
    std::vector<Layer> layers_;
};

}  // namespace tse
