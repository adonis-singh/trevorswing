#include "tse/world.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>

namespace tse {

static std::string lower(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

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

// fn_fec600 (entity matrix from its CEntityDef): an entity of a non-animated archetype whose rotation has |x|, |y| <=
// 0.05 stands upright, turned about z by acosf(w) * (z < 0 ? 2 : -2), unless CEntityDef flag 1 is set and x or y is
// nonzero. Every other entity takes the rotation of the conjugate (-x, -y, -z, w), in GTA's operation order.
Mat34 entityMatrix(const fmt::Entity& e, bool withScale) {
    float x = e.rot[0], y = e.rot[1], z = e.rot[2], w = e.rot[3];
    float sx = withScale ? e.scaleXY : 1.0f, sz = withScale ? e.scaleZ : 1.0f;
    bool upright = !(e.flags2 & fmt::EntAnimatedArchetype) && std::fabs(x) <= 0.05f && std::fabs(y) <= 0.05f &&
                   (!(e.flags & 1) || (x == 0.0f && y == 0.0f));
    // GTA's rows (axes) a, b, c; the engine's columns
    float a[3], b[3], c[3];
    if (upright) {
        float cs = 1.0f, sn = 0.0f;
        if (w != 1.0f) {
            float h = std::acos(w) * (z < 0.0f ? 2.0f : -2.0f);
            cs = std::cos(h), sn = std::sin(h);
        }
        a[0] = cs, a[1] = sn, a[2] = 0.0f;
        b[0] = -sn, b[1] = cs, b[2] = 0.0f;
        c[0] = 0.0f, c[1] = 0.0f, c[2] = 1.0f;
    } else {
        x = -x, y = -y, z = -z;
        float x2 = x + x, y2 = y + y, z2 = z + z, w2x = w * x2, w2y = w * y2, w2z = w * z2;
        a[0] = (1.0f - y2 * y) - z * z2, a[1] = y2 * x + w2z, a[2] = x * z2 - w2y;
        b[0] = y * x2 - w2z, b[1] = (1.0f - z2 * z) - x * x2, b[2] = z2 * y + w2x;
        c[0] = x2 * z + w2y, c[1] = z * y2 - w2x, c[2] = (1.0f - x2 * x) - y * y2;
    }
    Mat34 r;
    r.m = {a[0] * sx, b[0] * sx, c[0] * sz, e.pos[0], a[1] * sx, b[1] * sx, c[1] * sz, e.pos[1],
           a[2] * sx, b[2] * sx, c[2] * sz, e.pos[2]};
    return r;
}

WorldView::WorldView(const Cache& c, const std::unordered_set<std::string>& activeIplGroups)
    : cache(c),
      ymaps(c.world.get<fmt::Ymap>("ymaps")),
      archetypes(c.world.get<fmt::Archetype>("archetypes")),
      entities(c.world.get<fmt::Entity>("entities")) {
    std::vector<int8_t> state(ymaps.size(), -1);
    auto ymapState = [&](auto& self, uint32_t y) -> bool {
        if (state[y] >= 0) return state[y];
        const fmt::Ymap& m = ymaps[y];
        const bool parentScripted = m.parent != fmt::kNone && (ymaps[m.parent].flags & fmt::YmapScripted);
        const bool active = m.flags & fmt::YmapMapGroup ? activeIplGroups.count(lower(cache.world.str(m.group)))
                            : (m.flags & fmt::YmapScripted) && !parentScripted ? activeIplGroups.count(lower(cache.world.str(m.name)))
                                                                                : true;
        const bool ok = (m.parent == fmt::kNone || self(self, m.parent)) && active;
        state[y] = ok;
        return ok;
    };
    ymapLoaded.resize(ymaps.size());
    for (uint32_t y = 0; y < ymaps.size(); y++) ymapLoaded[y] = ymapState(ymapState, y);
    childStart.assign(entities.size() + 1, 0);
    for (const fmt::Entity& e : entities)
        if (e.parent >= 0 && loaded(e)) childStart[e.parent + 1]++;
    for (size_t i = 0; i < entities.size(); i++) childStart[i + 1] += childStart[i];
    children.resize(childStart.back());
    std::vector<uint32_t> fill(childStart.begin(), childStart.end() - 1);
    for (uint32_t i = 0; i < entities.size(); i++)
        if (entities[i].parent >= 0 && loaded(entities[i])) children[fill[entities[i].parent]++] = i;
    matrices.reserve(entities.size());
    for (const fmt::Entity& e : entities) matrices.push_back(entityMatrix(e, true));
    childLodLevel.resize(children.size());
    for (size_t k = 0; k < children.size(); k++) childLodLevel[k] = static_cast<uint8_t>(entities[children[k]].lodLevel);
    constexpr float kRootCell = 32.0f;
    auto bucketKey = [&](uint32_t i) {
        const fmt::Entity& e = entities[i];
        auto cell = [&](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v / kRootCell)) & 0xffffff); };
        return uint64_t(e.lodLevel) << 48 | cell(e.pos[1]) << 24 | cell(e.pos[0]);
    };
    for (uint32_t i = 0; i < entities.size(); i++) {
        const fmt::Entity& e = entities[i];
        if (e.parent < 0 && loaded(e)) roots.push_back({i, {e.pos[0], e.pos[1], e.pos[2]}, lodDist(i)});
    }
    std::sort(roots.begin(), roots.end(), [&](const Root& a, const Root& b) { return bucketKey(a.entity) < bucketKey(b.entity); });
    for (uint32_t k = 0; k < roots.size(); k++) {
        const Root& r = roots[k];
        if (k == 0 || bucketKey(r.entity) != bucketKey(roots[k - 1].entity))
            rootBuckets.push_back({{r.pos[0], r.pos[1], r.pos[2]}, {r.pos[0], r.pos[1], r.pos[2]}, 0.0f, entities[r.entity].lodLevel, k, 0});
        RootBucket& b = rootBuckets.back();
        for (int a = 0; a < 3; a++) b.min[a] = std::min(b.min[a], r.pos[a]), b.max[a] = std::max(b.max[a], r.pos[a]);
        b.lodDist = std::max(b.lodDist, r.lodDist);
        b.count++;
    }
}

std::unordered_set<std::string> readIplGroups(const std::string& path) {
    std::ifstream in(path);
    if (!in) fatal("cannot read " + path);
    std::unordered_set<std::string> out;
    for (std::string line; std::getline(in, line);)
        if (!line.empty()) out.insert(lower(line));
    return out;
}

constexpr uint32_t kLodOrphanHd = 5;  // rage::eLodType
constexpr float kLodFade = 20.0f;      // fn_312f30's fade band

float WorldView::lodDist(uint32_t i) const {
    const fmt::Entity& e = entities[i];
    if (e.parent >= 0) return entities[e.parent].childLodDist;
    float own = e.lodDist > 0 ? e.lodDist : archetypes[e.archetype].lodDist;
    return e.lodLevel == kLodOrphanHd ? std::floor(1.5f * own) : own;
}

std::vector<VisibleEntity> WorldView::visibleEntities(Vec3 cam, const std::array<float, 7>& lodScale) const {
    auto dist = [&](uint32_t i) {
        const fmt::Entity& e = entities[i];
        float dx = e.pos[0] - cam.x, dy = e.pos[1] - cam.y, dz = e.pos[2] - cam.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    auto range = [&](uint32_t i) { return lodDist(i) * lodScale[entities[i].lodLevel] + kLodFade; };
    // fn_312f30: the alpha byte falls from 255 to 0 over the last kLodFade metres of the range
    auto alpha = [&](float r, float d) { return d < r - kLodFade ? 255 : static_cast<int>((r - d) / kLodFade * 255.0f); };
    struct Node {
        uint32_t entity;
        float distance;  // from the LOD parent, or from itself for a root
    };
    std::vector<VisibleEntity> out;
    std::vector<Node> stack;
    for (const RootBucket& b : rootBuckets) {
        // no root is nearer than the box nor has a longer range than the bucket's
        const float c[3] = {cam.x, cam.y, cam.z};
        float d2 = 0.0f;
        for (int a = 0; a < 3; a++) {
            float d = std::max({b.min[a] - c[a], 0.0f, c[a] - b.max[a]});
            d2 += d * d;
        }
        if (std::sqrt(d2) > b.lodDist * lodScale[b.lodLevel] + kLodFade) continue;
        // dist() and range() over the root's copies
        for (uint32_t k = b.start; k < b.start + b.count; k++) {
            const Root& r = roots[k];
            float dx = r.pos[0] - cam.x, dy = r.pos[1] - cam.y, dz = r.pos[2] - cam.z;
            float d = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (d <= r.lodDist * lodScale[b.lodLevel] + kLodFade) stack.push_back({r.entity, d});
        }
    }
    while (!stack.empty()) {
        auto [i, d] = stack.back();
        stack.pop_back();
        int a = alpha(range(i), d);
        uint32_t n = childStart[i + 1] - childStart[i];
        if (n > 0 && n >= entities[i].numChildren) {
            float self = dist(i);
            bool childrenIn = true, childFading = false;
            for (uint32_t k = childStart[i]; k < childStart[i + 1]; k++) {
                // range(children[k]): a child's lodDist is its parent's childLodDist
                float r = entities[i].childLodDist * lodScale[childLodLevel[k]] + kLodFade;
                if (self <= r) stack.push_back({children[k], self});
                childrenIn &= self <= r - kLodFade;
                childFading |= self <= r && self > r - kLodFade;
            }
            if (childrenIn) continue;
            if (childFading) a = 255;  // the parent stays opaque while a child fades in
        }
        if (a > 0 && !(archetypes[entities[i].archetype].flags & archflag::ShadowOnly))
            out.push_back({i, static_cast<uint8_t>(a)});
    }
    std::sort(out.begin(), out.end(), [](const VisibleEntity& x, const VisibleEntity& y) { return x.entity < y.entity; });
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
