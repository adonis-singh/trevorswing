#include "engine_world.h"

#include <stdexcept>

#include "coords.h"

namespace tse {

namespace {

// GtaWorld's shape test: include map, vehicles and objects; ignore glass, see-through and no-collision surfaces.
const Probe kProbe = losProbe(1 | 2 | 16, 7);

Vec3 gta(msm2host::Vec3 m) {
    msm2host::GVec g = msm2host::toGta(m);
    return {g.x, g.y, g.z};
}
msm2host::Vec3 msm2(Vec3 g) { return msm2host::toMsm2({g.x, g.y, g.z}); }

}  // namespace

EngineWorld::EngineWorld(const CollisionWorld& collision, const std::string& tsvolPath) : collision_(collision) {
    volumes_.load(tsvolPath);
}

void EngineWorld::gather(msm2host::Vec3 center, float radius, std::vector<msm2host::Volume>& out) {
    volumes_.gather(center, radius, found_);
    out.clear();
    for (const tsvol::Record* r : found_) out.push_back({r, 0});
}

void EngineWorld::spheres(msm2host::Vec3 c, float r, std::vector<const tsvol::Record*>& out) { volumes_.spheres(c, r, out); }

bool EngineWorld::rayGta(Vec3 a, Vec3 b, CollisionHit& hit) const { return collision_.segment(a, b, kProbe, hit); }

bool EngineWorld::ray(msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit) {
    CollisionHit h;
    if (!rayGta(gta(a), gta(b), h)) return false;
    hit.pos = msm2(h.pos);
    hit.normal = msm2(h.normal);
    hit.dist = h.t * msm2host::length(b - a);
    hit.entity = 0;
    hit.vehicleBox = false;
    return true;
}

msm2host::Mat4 EngineWorld::entityTransform(int entity) {
    throw std::runtime_error("entity " + std::to_string(entity) + ": the engine has no moving entities yet");
}

}  // namespace tse
