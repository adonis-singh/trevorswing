// Plays the retargeted MSM2 clips (trevorswing@* dictionaries, installed by anim/pack.py) on the player. While the
// traversal swings or is in a Jump / Fall state until the landing clip, the ported hero graph decides: its newest
// layer-0 instance (the swing's classes; the class every Jump / Fall entry requests in HeroStateJump_OnEnter) plays as a
// blend of its class's baked grid clips (trevorswing@class, anim/bake_classes.py) weighted by the graph's
// variables, crossfading in over the instance's blend time from the graph's blend rule, held at the instance's
// phase every frame. Zip / launch pull / land clips are one-shots started on state changes, blended in over 0.25 s,
// running on time (the ported states that request them do not drive the graph yet). The traversal moves the ped;
// the clips have no mover tracks. No GTA natives here: the clips go to a ClipSink (GTA: anim_gta.h; engine:
// engine/src/game).
#pragma once
#include <string>
#include <vector>

#include "swing_anim_graph.h"
#include "traversal.h"

namespace msm2host {

// TASK_PLAY_ANIM flag bits.
constexpr int kAnimLoop = 1, kAnimHoldLast = 2, kAnimSecondary = 32;

struct ClipSink {
    virtual ~ClipSink() = default;
    // Starts dict/clip, replacing the playing one. Blend times in seconds, 0 = cut. flags: kAnim* bits.
    virtual void play(const char* dict, const char* clip, float blendIn, float blendOut, int flags) = 0;
    // Starts a blend of three clips of dict (weights sum to 1) at phase (0..1), replacing the playing clip or blend.
    virtual void playBlend(const char* dict, const std::string (&clips)[3], const float (&weights)[3], float phase,
                           float blendIn, float blendOut, int flags) = 0;
    virtual void setWeights(const float (&weights)[3]) = 0;  // the playing blend's weights
    virtual void setTime(float phase) = 0;  // the playing clip's (or blend's) phase, 0..1
    virtual void setRate(float rate) = 0;
    virtual void stop(float blendOut) = 0;
    // Requests the dictionary; true once it is resident.
    virtual bool load(const char* dict) = 0;
};

class AnimDriver {
public:
    explicit AnimDriver(ClipSink& sink) : sink_(sink) {}
    // Requests the dictionaries; true once all are resident.
    bool load();
    // While swinging and in the Jump / Fall states, plays swing.current(); other states keep GTA-side one-shots and
    // never read the graph clips.
    void update(const AnimState& a, const GraphSwingAnim& swing);
    // STAND-IN for the landing of the ground exits that do not enter a hosted landing state (zip, wings, wall run and
    // crawl, perch, mount, vault, swing kick, slingshot; a Jump / Fall landing runs MSM2's JumpLand, JumpLandIdle or
    // RollLand on the graph and hands back from its Idle / Run): land_tocrouch cut in (the hand-back cleared GTA's
    // tasks, so GTA's idle pose is all there is to blend from; the clip starts at the impact), then GTA locomotion
    // takes over when it ends.
    void land();
    // Any other handback: stop the traversal clip.
    void stop();
    std::string status() const;
    const char* dict() const { return dict_; }
    const char* clip() const { return clip_; }
    // The graph blend playing (clips and weights of the last update), or nullptr when a one-shot or nothing plays.
    const std::string* blendClips() const { return clip_ && clip_ == blendClips_[0].c_str() ? blendClips_ : nullptr; }
    const float* blendWeights() const { return blendWeights_; }

private:
    void play(const char* dict, const char* clip, float blend, int flags);
    void playBlend(const ClipPlay& c, float blend);

    ClipSink& sink_;
    const char* dict_ = nullptr;
    const char* clip_ = nullptr;
    std::string blendClips_[3];  // the graph blend playing; clip_ points at the first
    float blendWeights_[3] = {};
    uint32_t handle_ = 0;  // graph instance playing (swing)
    int plays_ = 0;
};

}  // namespace msm2host
