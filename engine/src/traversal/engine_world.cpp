#include "engine_world.h"

#include <stdexcept>

#include "coords.h"

namespace tse {

namespace {

// The host's map queries: include flags map | vehicles | objects, options 0. GTA's peds collide with polygons whose
// material is SEE_THROUGH or SHOOT_THROUGH (windows: bt1_02_0.ybn's GLASS_BULLETPROOF storefront at -380.9, -159.2,
// 43.4 stops a ped); a shape test's options 1 and 2 skip them, and with them the swing of sbs-perch-c5-20261005-101822
// (web_wings_perch, row 223) passed through that window into the building.
const Probe kProbe = losProbe(1 | 2 | 16, 0);

Vec3 gta(msm2host::Vec3 m) {
    msm2host::GVec g = msm2host::toGta(m);
    return {g.x, g.y, g.z};
}
msm2host::Vec3 msm2(Vec3 g) { return msm2host::toMsm2({g.x, g.y, g.z}); }

// GtaWorld reports the entity for object hits (GTA instantiates props as objects) and 0 for map buildings.
msm2host::RayHit hostHit(const CollisionHit& h, float dist) {
    msm2host::RayHit r{};
    r.pos = msm2(h.pos);
    r.normal = msm2(h.normal);
    r.dist = dist;
    r.entity = h.entity >= 0 ? h.entity + 1 : 0;
    return r;
}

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

bool EngineWorld::ray(msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit) { return hostRay(collision_, a, b, hit); }

bool hostRay(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit) {
    CollisionHit h;
    if (!w.segment(gta(a), gta(b), kProbe, h)) return false;
    hit = hostHit(h, h.t * msm2host::length(b - a));
    return true;
}

bool hostCapsuleCast(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move,
                     msm2host::RayHit& hit) {
    CollisionHit h;
    if (!w.capsule(gta(a), gta(b), radius, gta(move), kProbe, h)) return false;
    hit = hostHit(h, h.t * msm2host::length(move));
    return true;
}

void hostOverlap(const CollisionWorld& w, msm2host::Vec3 c, float radius, std::vector<CollisionHit>& scratch,
                 std::vector<msm2host::RayHit>& out) {
    w.overlap(gta(c), radius, kProbe, scratch);
    out.clear();
    for (const CollisionHit& h : scratch) out.push_back(hostHit(h, h.t));
}

void hostRays(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, uint16_t maxHits,
              std::vector<CollisionHit>& scratch, std::vector<msm2host::RayHit>& out) {
    w.segment(gta(a), gta(b), kProbe, maxHits, scratch);
    out.clear();
    for (const CollisionHit& h : scratch) out.push_back(hostHit(h, h.t * msm2host::length(b - a)));
}

void hostCapsuleCasts(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move,
                      uint16_t maxHits, std::vector<CollisionHit>& scratch, std::vector<msm2host::RayHit>& out) {
    w.capsule(gta(a), gta(b), radius, gta(move), kProbe, maxHits, scratch);
    out.clear();
    for (const CollisionHit& h : scratch) out.push_back(hostHit(h, h.t * msm2host::length(move)));
}

void hostConvexCasts(const CollisionWorld& w, const std::vector<msm2host::Vec3>& pts, float radius, msm2host::Vec3 move,
                     uint16_t maxHits, std::vector<CollisionHit>& scratch, std::vector<msm2host::RayHit>& out) {
    std::vector<Vec3> g;
    for (const msm2host::Vec3& p : pts) g.push_back(gta(p));
    w.convex(g.data(), int(g.size()), radius, gta(move), kProbe, maxHits, scratch);
    out.clear();
    for (const CollisionHit& h : scratch) out.push_back(hostHit(h, h.t * msm2host::length(move)));
}

msm2host::Mat4 EngineWorld::entityTransform(int entity) {
    throw std::runtime_error("entity " + std::to_string(entity) + ": the engine has no moving entities yet");
}

}  // namespace tse
