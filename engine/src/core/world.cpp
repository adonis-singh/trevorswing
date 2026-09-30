#include "tse/world.h"

#include <cmath>

namespace tse {

Mat34 operator*(const Mat34& a, const Mat34& b) {
    Mat34 r;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            float s = a.m[i * 4 + 0] * b.m[0 * 4 + j] + a.m[i * 4 + 1] * b.m[1 * 4 + j] + a.m[i * 4 + 2] * b.m[2 * 4 + j];
            r.m[i * 4 + j] = s + (j == 3 ? a.m[i * 4 + 3] : 0.0f);
        }
    }
    return r;
}

Mat34 entityMatrix(const fmt::Entity& e, bool withScale) {
    float x = e.rot[0], y = e.rot[1], z = e.rot[2], w = e.rot[3];
    float sx = withScale ? e.scaleXY : 1.0f, sz = withScale ? e.scaleZ : 1.0f;
    Mat34 r;
    r.m = {(1 - 2 * (y * y + z * z)) * sx, (2 * (x * y - z * w)) * sx, (2 * (x * z + y * w)) * sz, e.pos[0],
           (2 * (x * y + z * w)) * sx, (1 - 2 * (x * x + z * z)) * sx, (2 * (y * z - x * w)) * sz, e.pos[1],
           (2 * (x * z - y * w)) * sx, (2 * (y * z + x * w)) * sx, (1 - 2 * (x * x + y * y)) * sz, e.pos[2]};
    return r;
}

WorldView::WorldView(const Cache& c)
    : cache(c),
      ymaps(c.world.get<fmt::Ymap>("ymaps")),
      archetypes(c.world.get<fmt::Archetype>("archetypes")),
      entities(c.world.get<fmt::Entity>("entities")) {}

bool WorldView::defaultState(const fmt::Entity& e) const {
    return (ymaps[e.ymap].flags & (fmt::YmapScripted | fmt::YmapMapGroup)) == 0;
}

std::vector<uint32_t> WorldView::visibleEntities(Vec3 cam) const {
    std::vector<uint32_t> out;
    for (uint32_t i = 0; i < entities.size(); i++) {
        const fmt::Entity& e = entities[i];
        if (!defaultState(e)) continue;
        const fmt::Archetype& a = archetypes[e.archetype];
        if (a.flags & archflag::ShadowOnly) continue;
        float dx = e.pos[0] - cam.x, dy = e.pos[1] - cam.y, dz = e.pos[2] - cam.z;
        float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        float lodDist = e.lodDist > 0 ? e.lodDist : a.lodDist;
        if (d >= lodDist) continue;
        if (e.numChildren > 0 && d < e.childLodDist) continue;
        out.push_back(i);
    }
    return out;
}

int drawableLod(const fmt::Drawable& d, float distance) {
    int last = -1;
    for (int l = 0; l < 4; l++) {
        if (d.modelCount[l] == 0) continue;
        last = l;
        if (distance < d.lodDist[l]) return l;
    }
    return last;
}

uint32_t appendCollisionTriangles(const Cache& c, uint32_t bound, const Mat34& toWorld, std::vector<float>& out, PrimCounts& prims) {
    auto bounds = c.collision.get<fmt::Bound>("bounds");
    auto parts = c.collision.get<fmt::BoundPart>("parts");
    auto polys = c.collision.get<fmt::BoundPoly>("polys");
    auto verts = c.collision.get<Vec3>("verts");
    const fmt::Bound& b = bounds[bound];
    uint32_t n = 0;
    for (uint32_t pi = b.partStart; pi < b.partStart + b.partCount; pi++) {
        const fmt::BoundPart& p = parts[pi];
        switch (p.type) {
            case fmt::PartBox: prims.box++; continue;
            case fmt::PartSphere: prims.sphere++; continue;
            case fmt::PartCapsule: prims.capsule++; continue;
            case fmt::PartCylinder: prims.cylinder++; continue;
            case fmt::PartDisc: prims.disc++; continue;
            default: break;
        }
        Mat34 x = toWorld * Mat34::from(p.xform);
        for (uint32_t k = p.polyStart; k < p.polyStart + p.polyCount; k++) {
            const fmt::BoundPoly& q = polys[k];
            switch (q.type) {
                case fmt::PolyBox: prims.box++; continue;
                case fmt::PolySphere: prims.sphere++; continue;
                case fmt::PolyCapsule: prims.capsule++; continue;
                case fmt::PolyCylinder: prims.cylinder++; continue;
                default: break;
            }
            for (int v = 0; v < 3; v++) {
                Vec3 w = x.apply(verts[p.vertStart + q.v[v]]);
                out.push_back(w.x);
                out.push_back(w.y);
                out.push_back(w.z);
            }
            n++;
        }
    }
    return n;
}

}  // namespace tse
