#include "crossgame.h"

#include <algorithm>

#include "natives.h"

namespace msm2host {

namespace {
constexpr int kApplyTypeImpulse = 1;  // APPLY_FORCE_TYPE: FORCE 0, IMPULSE 1, EXTERNAL_FORCE 2, EXTERNAL_IMPULSE 3
constexpr float kMinDv = 1.0f;         // m/s lost to a collision in one frame before it counts
constexpr int kPendingFrames = 6;      // GTA reports the touch a few frames after the velocity drop
constexpr int kEpisodeGap = 10;        // frames without touching that end a contact episode
}  // namespace

void CrossGame::tick(int ped, GVec cmdPrev, GVec obs, const std::vector<int>& vehicles) {
    if (episode_) {
        if (ENTITY::IS_ENTITY_TOUCHING_ENTITY(ped, episode_)) episodeGap_ = 0;
        else if (++episodeGap_ > kEpisodeGap) episode_ = 0;
    }
    GVec lost{cmdPrev.x - obs.x, cmdPrev.y - obs.y, cmdPrev.z - obs.z};
    bool losing = length(toMsm2(lost)) >= kMinDv;
    if (losing) {
        pending_ = {pending_.x + lost.x * kHeroMass, pending_.y + lost.y * kHeroMass, pending_.z + lost.z * kHeroMass};
        pendingAge_ = 0;
    } else if (++pendingAge_ > kPendingFrames) {
        pending_ = {};
        target_ = 0;
    }
    if (pending_.x == 0 && pending_.y == 0 && pending_.z == 0) return;
    if (!target_) {
        for (int v : vehicles) {
            if (!ENTITY::IS_ENTITY_TOUCHING_ENTITY(ped, v)) continue;
            if (v == episode_) {  // one impulse per impact: resting or sliding against it afterwards adds none
                pending_ = {};
                return;
            }
            target_ = v;
            break;
        }
    }
    // GTA stops the ped over about two frames and may report the touch after the first (J clustered at 680 and
    // 1080 kg m/s for the same flight, sessions cal1/cal2): the impulse waits for the whole loss.
    if (!target_ || losing) return;
    int v = target_;
    Vector3 pp = ENTITY::GET_ENTITY_COORDS(ped, true);
    Vector3 off = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, pp.x, pp.y, pp.z);
    off.x *= lever;
    off.y *= lever;
    off.z *= lever;
    // component 0, world-space impulse, entity-local offset, not scaled by mass, no audio, time-warp scaled
    ENTITY::APPLY_FORCE_TO_ENTITY(v, kApplyTypeImpulse, pending_.x * gain, pending_.y * gain, pending_.z * gain,
                                  off.x, off.y, off.z, 0, false, true, false, false, true);
    if (back > 0) {
        counter_ = {-pending_.x * gain * back, -pending_.y * gain * back, -pending_.z * gain * back};
        counterOffset_ = {off.x, off.y, off.z};
        counterVehicle_ = v;
        counterIn_ = delay;
    }
    ++impulses;
    episode_ = v;
    episodeGap_ = 0;
    lastVehicle = v;
    lastImpulse = pending_;
    pending_ = {};
    target_ = 0;
}

void CrossGame::frame() {
    if (counterIn_ < 0 || counterIn_-- > 0) return;
    ENTITY::APPLY_FORCE_TO_ENTITY(counterVehicle_, kApplyTypeImpulse, counter_.x, counter_.y, counter_.z,
                                  counterOffset_.x, counterOffset_.y, counterOffset_.z, 0, false, true, false, false,
                                  true);
}

}  // namespace msm2host
