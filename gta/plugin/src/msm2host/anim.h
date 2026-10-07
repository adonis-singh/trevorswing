// Plays the retargeted MSM2 clips (trevorswing@* dictionaries, installed by anim/pack.py) on the player. While the
// traversal is in a state whose ported code drives the hero graph, the graph decides: its layer-0 instances (the
// swing's classes; the class every Jump / Fall entry requests in HeroStateJump_OnEnter, ...) play as their classes'
// baked grid clips (trevorswing@class<n>, anim/bake_classes.py) weighted by the graph's variables. When the instances'
// clips with weight are at most three (GTA's scripted task has three priorities), each priority holds one of them at
// its share of the graph's layer blend (the entry weights of 0x28d5050) and its own instance's phase, every frame:
// crossfades and cuts are the graph's. More clips (a crossfade between two grid blends): the newest instance's grid
// clips crossfade in over its blend time as a new task over the playing one (GTA's task blend), held at its phase. Zip / launch pull / land clips are one-shots started on state changes, blended in over 0.25 s,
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
    // Starts dict/clip at phase (0..1), replacing the playing one. Blend times in seconds, 0 = cut. flags: kAnim* bits.
    virtual void play(const char* dict, const char* clip, float blendIn, float blendOut, int flags, float phase) = 0;
    // Starts a blend of three clips (clips[i] in dicts[i]; weights sum to 1) at their phases (0..1), replacing the
    // playing clip or blend.
    virtual void playBlend(const std::string (&dicts)[3], const std::string (&clips)[3], const float (&weights)[3],
                           const float (&phases)[3], float blendIn, float blendOut, int flags) = 0;
    virtual void setWeights(const float (&weights)[3]) = 0;  // the playing blend's weights
    virtual void setTimes(const float (&phases)[3]) = 0;     // the playing blend's phases, 0..1
    virtual void setRate(float rate) = 0;
    virtual void stop(float blendOut) = 0;
    // Requests the dictionary; true once it is resident.
    virtual bool load(const char* dict) = 0;
};

class AnimDriver {
public:
    explicit AnimDriver(ClipSink& sink) : sink_(sink) {}
    // Requests the dictionaries (the one-shots' and swing's baked class dictionaries); true once all are resident.
    bool load(const GraphSwingAnim& swing);
    // In the states on the graph, plays swing.layer(); other states keep GTA-side one-shots and never read the graph
    // clips. dt: GTA's frame time (its task blends run on it).
    void update(const AnimState& a, const GraphSwingAnim& swing, float dt);
    // A hand-back from a settled Idle / Run (Output::settled): the heaviest clip of the graph blend from its phase as a single
    // clip, cut in over the cleared tasks and running on at its instance's rate (MSM2's outgoing instance keeps its
    // clock through a crossfade); release() on the next frame blends it out over GTA's locomotion in the
    // seconds the graph blends the class the ground state requested last (the Run / Idle class, 0x28cff60's rule) in.
    void handBack(const GraphSwingAnim& swing);
    void release();
    // Any other handback: stop the traversal clip.
    void stop();
    std::string status() const;
    const char* dict() const { return dict_; }
    const char* clip() const { return clip_; }
    float releaseSecs() const { return releaseSecs_; }  // the last handBack()'s blend-out
    // The graph blend playing (clips and weights of the last update), or nullptr when a one-shot or nothing plays.
    // Weights sum to 1; a clip at weight 0 repeats clip 0.
    const std::string* blendClips() const { return clip_ && clip_ == blendClips_[0].c_str() ? blendClips_ : nullptr; }
    const std::string* blendDicts() const { return blendClips() ? blendDicts_ : nullptr; }
    const float* blendWeights() const { return blendWeights_; }
    float taskBlend() const { return taskBlend_; }  // the blend time the last task started with

private:
    void play(const char* dict, const char* clip, float blend, int flags, float phase = 0.0f);
    void playBlend(const std::string (&dicts)[3], const std::string (&clips)[3], const float (&weights)[3],
                   const float (&phases)[3], float blend);
    // swing.current() as a task over the playing one (GTA's task blend), more than three clips weighted.
    void stack(const GraphSwingAnim& swing);

    ClipSink& sink_;
    const char* dict_ = nullptr;
    const char* clip_ = nullptr;
    std::string blendDicts_[3], blendClips_[3];  // the graph blend playing; dict_ / clip_ point at the first
    float blendWeights_[3] = {}, blendPhases_[3] = {};
    float blendRates_[3] = {};  // each priority's instance clock rate (ClipPlay::rate)
    float releaseSecs_ = 0.0f;  // handBack(): release()'s blend-out
    uint32_t handle_ = 0;  // graph instance playing (swing)
    uint32_t variant_ = 0;  // its clips' variant (ClipPlay::variant)
    bool layered_ = false;  // the playing task holds the layer's clips at their shares (else stack())
    // Seconds left of the entry blend (the first task after MSM2 mode starts blends in over GTA's pose): a task started
    // inside it blends over what is left of it, so a new task in the entry does not cut GTA's pose away.
    float entryLeft_ = 0.0f;
    bool entryHeld_ = false;  // MSM2 mode's first graph frame was left to GTA's pose (update)
    float taskBlend_ = 0.0f;
    int plays_ = 0;
};

}  // namespace msm2host
