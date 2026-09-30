#include "crossgame.h"

#include <algorithm>

#include "natives.h"

namespace msm2host {

namespace {
constexpr int kApplyTypeImpulse = 1;  // APPLY_FORCE_TYPE: FORCE 0, IMPULSE 1, EXTERNAL_FORCE 2, EXTERNAL_IMPULSE 3
constexpr float kMinDv = 1.0f;         // m/s lost to a collision in one frame before it counts
constexpr int kPendingFrames = 6;      // GTA reports the touch a few frames after the velocity drop
}  // namespace

void CrossGame::tick(int ped, GVec cmdPrev, GVec obs, const std::vector<int>& vehicles) {
    GVec lost{cmdPrev.x - obs.x, cmdPrev.y - obs.y, cmdPrev.z - obs.z};
    if (length(toMsm2(lost)) >= kMinDv) {
        pending_ = {pending_.x + lost.x * kHeroMass, pending_.y + lost.y * kHeroMass, pending_.z + lost.z * kHeroMass};
        pendingAge_ = 0;
    } else if (++pendingAge_ > kPendingFrames) {
        pending_ = {};
    }
    if (pending_.x == 0 && pending_.y == 0 && pending_.z == 0) return;
    for (int v : vehicles) {
        if (!ENTITY::IS_ENTITY_TOUCHING_ENTITY(ped, v)) continue;
        Vector3 pp = ENTITY::GET_ENTITY_COORDS(ped, true);
        Vector3 off = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, pp.x, pp.y, pp.z);
        // component 0, world-space impulse, entity-local offset, not scaled by mass, no audio, time-warp scaled
        ENTITY::APPLY_FORCE_TO_ENTITY(v, kApplyTypeImpulse, pending_.x * kImpulseGain, pending_.y * kImpulseGain,
                                      pending_.z * kImpulseGain, off.x, off.y, off.z, 0, false, true, false, false, true);
        ++impulses;
        lastVehicle = v;
        lastImpulse = pending_;
        pending_ = {};
        return;
    }
}

}  // namespace msm2host
