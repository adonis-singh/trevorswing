#include "crossgame.h"

#include <algorithm>

#include "natives.h"

namespace msm2host {

namespace {
constexpr int kApplyTypeImpulse = 1;  // APPLY_FORCE_TYPE: FORCE 0, IMPULSE 1, EXTERNAL_FORCE 2, EXTERNAL_IMPULSE 3
constexpr float kMinDv = 1.0f;         // m/s lost to the collision before it counts as an impact
}  // namespace

void CrossGame::tick(int ped, GVec cmdPrev, GVec obs, const std::vector<int>& vehicles) {
    std::vector<int> now;
    for (int v : vehicles)
        if (ENTITY::IS_ENTITY_TOUCHING_ENTITY(ped, v)) now.push_back(v);
    GVec lost{cmdPrev.x - obs.x, cmdPrev.y - obs.y, cmdPrev.z - obs.z};
    for (int v : now) {
        if (std::find(touching_.begin(), touching_.end(), v) != touching_.end()) continue;
        if (length(toMsm2(lost)) < kMinDv) continue;
        GVec j{lost.x * kHeroMass, lost.y * kHeroMass, lost.z * kHeroMass};
        Vector3 pp = ENTITY::GET_ENTITY_COORDS(ped, true);
        Vector3 off = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, pp.x, pp.y, pp.z);
        // component 0, world-space impulse, entity-local offset, not scaled by mass, no audio, time-warp scaled
        ENTITY::APPLY_FORCE_TO_ENTITY(v, kApplyTypeImpulse, j.x, j.y, j.z, off.x, off.y, off.z, 0, false, true, false,
                                      false, true);
        ++impulses;
        lastVehicle = v;
        lastImpulse = j;
    }
    touching_ = std::move(now);
}

}  // namespace msm2host
