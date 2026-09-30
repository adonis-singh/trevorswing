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
// The impulse is split over the impact frame and the next. A whole impulse on either frame reached the Mule at 0.45
// of its full effect in about a third of the runs, and which frame lost it depended on the flight's frame phase
// (visible in J's vertical part: -32..-37 against -20..-23 kg m/s): cal7 and cal8 on the impact frame, cal9 on the
// next (peaks 0.32-0.50 against 0.82-1.22 m/s for the same J and point).
constexpr int kImpulseFrames = 2;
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
    GVec part{j.x * gain / kImpulseFrames, j.y * gain / kImpulseFrames, j.z * gain / kImpulseFrames};
    GVec at{off.x, off.y, off.z};
    apply({v, part, at, 0});
    for (int k = 1; k < kImpulseFrames; ++k) kicks_.push_back({v, part, at, k - 1});
    if (back > 0) kicks_.push_back({v, {-j.x * gain * back, -j.y * gain * back, -j.z * gain * back}, at, delay - 1});
    ++impulses;
    episode_ = v;
    episodeGap_ = 0;
    lastVehicle = v;
    lastImpulse = j;
}

void CrossGame::apply(const Kick& k) {
    // component 0, world-space impulse, entity-local offset, not scaled by mass, no audio, time-warp scaled
    ENTITY::APPLY_FORCE_TO_ENTITY(k.vehicle, kApplyTypeImpulse, k.impulse.x, k.impulse.y, k.impulse.z, k.offset.x,
                                  k.offset.y, k.offset.z, 0, false, true, false, false, true);
}

void CrossGame::frame() {
    for (Kick& k : kicks_)
        if (k.in-- <= 0) apply(k);
    kicks_.erase(std::remove_if(kicks_.begin(), kicks_.end(), [](const Kick& k) { return k.in < 0; }), kicks_.end());
}

}  // namespace msm2host
