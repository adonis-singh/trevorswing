#include "attach_world.h"

#include <algorithm>

namespace msm2host {

int GtaVolumeDatabase::query(const float center[3], float radius, const msm2::attach::SwingVolume** out,
                             int cap) const {
    world_.spheres({center[0], center[1], center[2]}, radius, found_);
    int n = std::min(static_cast<int>(found_.size()), cap);
    for (int i = 0; i < n; ++i) out[i] = reinterpret_cast<const msm2::attach::SwingVolume*>(found_[i]);
    return n;
}

uint32_t GtaLineTests::issue(const float from[3], const float to[3]) {
    RayHit h;
    uint32_t id = next_++;
    results_[id % kRing] = world_.ray({from[0], from[1], from[2]}, {to[0], to[1], to[2]}, h);
    return id;
}

}  // namespace msm2host
