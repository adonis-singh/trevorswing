#include "crossgame.h"

#include <algorithm>

#include "natives.h"
#include "world.h"

namespace msm2host {

namespace {
constexpr int kApplyTypeImpulse = 1;  // APPLY_FORCE_TYPE: FORCE 0, IMPULSE 1, EXTERNAL_FORCE 2, EXTERNAL_IMPULSE 3
constexpr float kMinDv = 1.0f;         // m/s lost to a collision in one frame before it counts
constexpr float kContactGap = 0.6f;    // m from the ped origin to the vehicle box: the ped capsule touches it
constexpr int kEpisodeGap = 10;        // frames without touching that end a contact episode
}  // namespace

// The impact is the first frame the ped loses kMinDv. J is the ped's momentum along the lost direction before it:
// GTA stops the ped over one to three frames, reports the touch one or two frames late, and the loss summed up to
// the report clustered at 680 and 1080 kg m/s for the same flight (sessions cal1/cal2; cal4 with two frames:
// 505-970). The vehicle is the one the ped touches or is within kContactGap of on that frame.
void CrossGame::tick(int ped, GVec cmdPrev, GVec obs, const std::vector<int>& vehicles) {
    Vector3 pp = ENTITY::GET_ENTITY_COORDS(ped, true);
    float pos[3] = {pp.x, pp.y, pp.z};
    if (episode_) {
        if (ENTITY::IS_ENTITY_TOUCHING_ENTITY(ped, episode_) || vehicleBoxGap(episode_, pos) < kContactGap)
            episodeGap_ = 0;
        else if (++episodeGap_ > kEpisodeGap)
            episode_ = 0;
    }
    GVec lost{cmdPrev.x - obs.x, cmdPrev.y - obs.y, cmdPrev.z - obs.z};
    float lostLen = length(toMsm2(lost));
    if (lostLen < kMinDv) return;
    GVec n{lost.x / lostLen, lost.y / lostLen, lost.z / lostLen};
    float approach = cmdPrev.x * n.x + cmdPrev.y * n.y + cmdPrev.z * n.z;
    if (approach <= 0) return;
    int v = 0;
    for (int veh : vehicles) {
        if (ENTITY::IS_ENTITY_TOUCHING_ENTITY(ped, veh) || vehicleBoxGap(veh, pos) < kContactGap) {
            v = veh;
            break;
        }
    }
    if (!v || v == episode_) return;  // one impulse per impact: resting or sliding against it afterwards adds none
    GVec j{n.x * approach * kHeroMass, n.y * approach * kHeroMass, n.z * approach * kHeroMass};
    Vector3 off = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, pp.x, pp.y, pp.z);
    lastOffset = {off.x, off.y, off.z};
    off.x *= lever;
    off.y *= lever;
    off.z *= lever;
    // A parked vehicle's physics sleeps. An impulse on the frame it would wake moved the Mule 0.41 as fast as one a
    // frame after the ped's own contact woke it (cal7: 0.50 against 1.22 m/s at gain 6, same J and point).
    PHYSICS::ACTIVATE_PHYSICS(v);
    // component 0, world-space impulse, entity-local offset, not scaled by mass, no audio, time-warp scaled
    ENTITY::APPLY_FORCE_TO_ENTITY(v, kApplyTypeImpulse, j.x * gain, j.y * gain, j.z * gain, off.x, off.y, off.z, 0,
                                  false, true, false, false, true);
    if (back > 0) {
        counter_ = {-j.x * gain * back, -j.y * gain * back, -j.z * gain * back};
        counterOffset_ = {off.x, off.y, off.z};
        counterVehicle_ = v;
        counterIn_ = delay;
    }
    ++impulses;
    episode_ = v;
    episodeGap_ = 0;
    lastVehicle = v;
    lastImpulse = j;
}

void CrossGame::frame() {
    if (counterIn_ < 0 || counterIn_-- > 0) return;
    ENTITY::APPLY_FORCE_TO_ENTITY(counterVehicle_, kApplyTypeImpulse, counter_.x, counter_.y, counter_.z,
                                  counterOffset_.x, counterOffset_.y, counterOffset_.z, 0, false, true, false, false,
                                  true);
}

}  // namespace msm2host
