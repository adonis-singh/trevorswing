// Plays the retargeted MSM2 clips (trevorswing@* dictionaries, installed by anim/pack.py) on the player from the
// traversal state, per docs/anim.md section 5: the swing clip looped at rate 0 with its phase set to Swing_Time
// every frame; release / jump / kick / zip / launch / land clips as one-shots started on state changes, blended in
// over 0.15 s (kicks) or 0.25 s, running on time. The traversal moves the ped; the clips have no mover tracks.
#pragma once
#include <string>

#include "traversal.h"

namespace msm2host {

class AnimDriver {
public:
    // Requests the dictionaries; true once all are resident.
    bool load();
    void update(int ped, const AnimState& a, float dt);
    // Grounded handback: land_tocrouch, then GTA locomotion takes over when it ends.
    void land(int ped);
    // Any other handback: stop the traversal clip.
    void stop(int ped);
    std::string status(int ped) const;
    const char* dict() const { return dict_; }
    const char* clip() const { return clip_; }

private:
    void play(int ped, const char* dict, const char* clip, float blend, int flags);

    const char* dict_ = nullptr;
    const char* clip_ = nullptr;
    Move move_ = Move::Fall;
    float oneShotLeft_ = 0;  // seconds until the current kick ends; a state change ends it
    int plays_ = 0;
};

}  // namespace msm2host
