#include <algorithm>
#include <cctype>
#include <cmath>
#include <numeric>

#include "tse/physics.h"

namespace tse {

namespace {

constexpr uint32_t kLodHd = 0, kLodOrphanHd = 5, kEntNoEmbeddedCollision = 4, kPriOptionalLow = 3;
// phMaterial flags (CodeWalker EBoundMaterialFlags).
constexpr uint32_t kPolySeeThrough = 4, kPolyShootThrough = 8;

struct V {
    float x, y, z;
};
V v(const float* p) { return {p[0], p[1], p[2]}; }
V v(Vec3 p) { return {p.x, p.y, p.z}; }
V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float len(V a) { return std::sqrt(dot(a, a)); }
V norm(V a) { return a * (1.0f / len(a)); }
void put(float* d, V a) { d[0] = a.x, d[1] = a.y, d[2] = a.z; }

// Rotation and translation of a row-major 3x4.
V xpoint(const float* m, V p) {
    return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7],
            m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]};
}
V xdir(const float* m, V p) {
    return {m[0] * p.x + m[1] * p.y + m[2] * p.z, m[4] * p.x + m[5] * p.y + m[6] * p.z, m[8] * p.x + m[9] * p.y + m[10] * p.z};
}

// Inverse of a rigid 3x4 (orthonormal rotation).
Mat34 rigidInverse(const Mat34& a) {
    const float* m = a.m.data();
    Mat34 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) r.m[i * 4 + j] = m[j * 4 + i];
    for (int i = 0; i < 3; i++) r.m[i * 4 + 3] = -(r.m[i * 4] * m[3] + r.m[i * 4 + 1] * m[7] + r.m[i * 4 + 2] * m[11]);
    return r;
}

void primBox(const CollisionWorld::Prim& p, float* mn, float* mx) {
    auto grow = [&](V q, float r) {
        mn[0] = std::min(mn[0], q.x - r), mn[1] = std::min(mn[1], q.y - r), mn[2] = std::min(mn[2], q.z - r);
        mx[0] = std::max(mx[0], q.x + r), mx[1] = std::max(mx[1], q.y + r), mx[2] = std::max(mx[2], q.z + r);
    };
    mn[0] = mn[1] = mn[2] = INFINITY;
    mx[0] = mx[1] = mx[2] = -INFINITY;
    V a = v(p.a), b = v(p.b), c = v(p.c), d = v(p.d);
    switch (p.type) {
        case CollisionWorld::Tri: grow(a, 0), grow(b, 0), grow(c, 0); break;
        case CollisionWorld::Sphere: grow(a, p.r); break;
        case CollisionWorld::Capsule:
        case CollisionWorld::Cylinder: grow(a, p.r), grow(b, p.r); break;
        case CollisionWorld::Box:
            for (int k = 0; k < 8; k++) grow(a + (k & 1 ? b : V{}) + (k & 2 ? c : V{}) + (k & 4 ? d : V{}), 0);
            break;
    }
}

// Segment o + t*dir, t in [0, tMax], against an AABB.
bool slab(const float* mn, const float* mx, V o, V inv, float tMax) {
    float t0 = 0, t1 = tMax;
    const float oo[3] = {o.x, o.y, o.z}, ii[3] = {inv.x, inv.y, inv.z};
    for (int k = 0; k < 3; k++) {
        float a = (mn[k] - oo[k]) * ii[k], b = (mx[k] - oo[k]) * ii[k];
        if (a > b) std::swap(a, b);
        t0 = a > t0 ? a : t0;  // NaN (0 * inf on a slab boundary) keeps the old bound
        t1 = b < t1 ? b : t1;
        if (t0 > t1) return false;
    }
    return true;
}

// First entry of the line o + t*dir into the infinite cylinder around axis (p, unit u) of radius r, t in [0, tMax].
bool infiniteCylinder(V o, V dir, V p, V u, float r, float tMax, float& t) {
    V w = o - p;
    V dp = dir - u * dot(dir, u), wp = w - u * dot(w, u);
    float A = dot(dp, dp), B = dot(dp, wp), C = dot(wp, wp) - r * r;
    if (A <= 0 || C <= 0) return false;  // parallel to the axis, or starting inside
    float disc = B * B - A * C;
    if (disc < 0) return false;
    float tt = (-B - std::sqrt(disc)) / A;
    if (tt < 0 || tt > tMax) return false;
    t = tt;
    return true;
}

bool sphere(V o, V dir, V c, float r, float tMax, float& t) {
    V w = o - c;
    float A = dot(dir, dir), B = dot(dir, w), C = dot(w, w) - r * r;
    if (C <= 0) return false;
    float disc = B * B - A * C;
    if (disc < 0) return false;
    float tt = (-B - std::sqrt(disc)) / A;
    if (tt < 0 || tt > tMax) return false;
    t = tt;
    return true;
}

// Nearest hit with a primitive in (0, tMax]: t and the unnormalised outward normal.
bool hitPrim(const CollisionWorld::Prim& p, V o, V dir, float tMax, float& t, V& n) {
    V a = v(p.a), b = v(p.b), c = v(p.c), d = v(p.d);
    switch (p.type) {
        case CollisionWorld::Tri: {
            // One-sided: a segment reaching the back face does not hit.
            V e1 = b - a, e2 = c - a, q = cross(dir, e2);
            float det = dot(e1, q);
            if (det <= 0) return false;
            float inv = 1.0f / det;
            V s = o - a;
            float u = dot(s, q) * inv;
            if (u < 0 || u > 1) return false;
            V rr = cross(s, e1);
            float w = dot(dir, rr) * inv;
            if (w < 0 || u + w > 1) return false;
            float tt = dot(e2, rr) * inv;
            if (tt < 0 || tt > tMax) return false;
            t = tt;
            n = cross(e1, e2);
            return true;
        }
        case CollisionWorld::Sphere:
            if (!sphere(o, dir, a, p.r, tMax, t)) return false;
            n = o + dir * t - a;
            return true;
        case CollisionWorld::Capsule: {
            V ax = b - a;
            float L = len(ax);
            bool any = false;
            float tt;
            if (L > 0) {
                V u = ax * (1.0f / L);
                if (infiniteCylinder(o, dir, a, u, p.r, tMax, tt)) {
                    float s = dot(o + dir * tt - a, u);
                    if (s >= 0 && s <= L) t = tMax = tt, any = true;
                }
            }
            if (sphere(o, dir, a, p.r, tMax, tt)) t = tMax = tt, any = true;
            if (sphere(o, dir, b, p.r, tMax, tt)) t = tMax = tt, any = true;
            if (!any) return false;
            V hp = o + dir * t;
            float s = L > 0 ? std::clamp(dot(hp - a, ax) / (L * L), 0.0f, 1.0f) : 0.0f;
            n = hp - (a + ax * s);
            return true;
        }
        case CollisionWorld::Cylinder: {
            V ax = b - a;
            float L = len(ax);
            V u = ax * (1.0f / L);
            bool any = false;
            float tt;
            if (infiniteCylinder(o, dir, a, u, p.r, tMax, tt)) {
                float s = dot(o + dir * tt - a, u);
                if (s >= 0 && s <= L) t = tMax = tt, n = (o + dir * tt - a) - u * s, any = true;
            }
            float du = dot(dir, u);
            if (du != 0) {
                for (int cap = 0; cap < 2; cap++) {
                    V pc = cap ? b : a;
                    tt = dot(pc - o, u) / du;
                    if (tt < 0 || tt > tMax) continue;
                    V w = o + dir * tt - pc;
                    if (dot(w, w) > p.r * p.r) continue;
                    t = tMax = tt, n = cap ? u : u * -1.0f, any = true;
                }
            }
            return any;
        }
        case CollisionWorld::Box: {
            float t0 = 0, t1 = tMax;
            int axis = -1;
            float sign = 0;
            // Parallelepiped spanned by the edges (decoded box edges are not exactly orthogonal): slabs along the face
            // normals, coordinates in the edge basis.
            const V e[3] = {b, c, d};
            V f[3] = {cross(c, d), cross(d, b), cross(b, c)};
            for (V& fk : f)
                if (dot(fk, b) + dot(fk, c) + dot(fk, d) < 0) fk = fk * -1.0f;
            for (int k = 0; k < 3; k++) {
                float ee = dot(e[k], f[k]);
                float s0 = dot(o - a, f[k]) / ee, ds = dot(dir, f[k]) / ee;
                if (ds == 0) {
                    if (s0 < 0 || s0 > 1) return false;
                    continue;
                }
                float ta = (0 - s0) / ds, tb = (1 - s0) / ds;
                float sg = -1;
                if (ta > tb) std::swap(ta, tb), sg = 1;
                if (ta > t0) t0 = ta, axis = k, sign = sg;
                if (tb < t1) t1 = tb;
                if (t0 > t1) return false;
            }
            if (axis < 0) return false;  // starts inside
            t = t0;
            n = f[axis] * sign;
            return true;
        }
    }
    return false;
}

std::string lower(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

}  // namespace

Probe losProbe(int f, int options) {
    using namespace typeflag;
    uint32_t m = 0;
    if (f == -1) {
        m = ~0u;
    } else {
        if (f & 1) m |= Unknown | MapWeapon | MapDynamic | MapAnimal | MapCover | MapVehicle | MapDeepSurface;
        if (f & 16) m |= Object;
        if (f & 64) m |= Glass;
        if (f & 128) m |= MapRiver;
        if (f & 256) m |= Foliage;
    }
    return {m, TestScript, static_cast<uint32_t>(options)};
}

CollisionWorld::CollisionWorld(const Cache& c, const WorldView& w, const std::unordered_set<std::string>& groups) : c_(c) {
    auto bounds = c.collision.get<fmt::Bound>("bounds");
    trees_.resize(bounds.size());
    untyped_.assign(bounds.size(), ~0u);
    auto add = [&](uint32_t b, int32_t entity, const Mat34& m, uint32_t untypedType) {
        buildBound(b, untypedType);
        uint32_t root = trees_[b].node;
        if (root == fmt::kNone) return;
        Instance in{b, entity, m, rigidInverse(m), {INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
        const Node& n = nodes_[root];
        for (int k = 0; k < 8; k++) {
            V q = xpoint(m.m.data(), {k & 1 ? n.mx[0] : n.mn[0], k & 2 ? n.mx[1] : n.mn[1], k & 4 ? n.mx[2] : n.mn[2]});
            const float qq[3] = {q.x, q.y, q.z};
            for (int i = 0; i < 3; i++) in.mn[i] = std::min(in.mn[i], qq[i]), in.mx[i] = std::max(in.mx[i], qq[i]);
        }
        inst_.push_back(in);
    };
    for (uint32_t b = 0; b < bounds.size(); b++) {
        const fmt::Bound& bd = bounds[b];
        if (bd.kind != fmt::BoundStatic) continue;
        if ((bd.flags & fmt::BoundMapGroup) && !groups.count(lower(c.collision.str(bd.group)))) continue;
        add(b, -1, Mat34::identity(), typeflag::UntypedMa);
    }
    for (uint32_t i = 0; i < w.entities.size(); i++) {
        const fmt::Entity& e = w.entities[i];
        const fmt::Archetype& a = w.archetypes[e.archetype];
        // Only HD and orphan-HD entities carry collision; CEntityDef flag 4 disables the embedded bound.
        if (!(e.flags2 & fmt::EntInRegion) || !w.loaded(e) || a.collision == fmt::kNone) continue;
        if ((e.lodLevel != kLodHd && e.lodLevel != kLodOrphanHd) || (e.flags & kEntNoEmbeddedCollision)) continue;
        // Dynamic props of priority PRI_OPTIONAL_LOW get no object in GTA at the reference settings (rays3: 10 of 11
        // absent; static ones of that priority 22 of 22 present).
        if ((a.flags & typeflag::kArchDynamic) && e.priority == kPriOptionalLow) continue;
        add(a.collision, static_cast<int32_t>(i), entityMatrix(e, false), typeflag::untypedProp(a.flags));
    }
    std::vector<float> boxes(inst_.size() * 6);
    for (size_t i = 0; i < inst_.size(); i++)
        for (int k = 0; k < 3; k++) boxes[i * 6 + k] = inst_[i].mn[k], boxes[i * 6 + 3 + k] = inst_[i].mx[k];
    topOrder_.resize(inst_.size());
    std::iota(topOrder_.begin(), topOrder_.end(), 0u);
    if (!inst_.empty()) buildNodes(top_, topOrder_, boxes, 0, static_cast<uint32_t>(inst_.size()));
}

void CollisionWorld::buildBound(uint32_t bi, uint32_t untypedType) {
    if (untyped_[bi] != ~0u) {
        if (untyped_[bi] != untypedType) fatal("collision: bound shared by archetypes of different untyped types");
        return;
    }
    untyped_[bi] = untypedType;
    auto bounds = c_.collision.get<fmt::Bound>("bounds");
    auto parts = c_.collision.get<fmt::BoundPart>("parts");
    auto polys = c_.collision.get<fmt::BoundPoly>("polys");
    auto verts = c_.collision.get<Vec3>("verts");
    const fmt::Bound& bd = bounds[bi];
    uint32_t p0 = static_cast<uint32_t>(prims_.size());
    for (uint32_t pi = bd.partStart; pi < bd.partStart + bd.partCount; pi++) {
        const fmt::BoundPart& part = parts[pi];
        const float* x = part.xform;
        bool typed = part.typeFlags || part.includeFlags;
        if (!typed && bd.kind == fmt::BoundStatic && !(bd.flags & fmt::BoundMa)) fatal("collision: untyped static bound outside ma@");
        uint32_t tf = typed ? part.typeFlags : untypedType, inc = typed ? part.includeFlags : typeflag::UntypedInclude;
        auto emit = [&](uint32_t type, V a, V b, V cc, V d, float r, uint32_t poly, uint32_t mat) {
            Prim p{};
            put(p.a, a), put(p.b, b), put(p.c, cc), put(p.d, d);
            p.r = r, p.type = type, p.typeFlags = tf, p.includeFlags = inc, p.part = pi, p.poly = poly, p.material = mat;
            uint32_t mf = poly != fmt::kNone ? polys[poly].matFlags : part.matFlags;
            p.ignore = (mf & kPolySeeThrough ? probeopt::IgnoreSeeThru : 0) | (mf & kPolyShootThrough ? probeopt::IgnoreGlass : 0);
            prims_.push_back(p);
        };
        const float* q = part.p;
        switch (part.type) {
            case fmt::PartGeometry:
                for (uint32_t k = part.polyStart; k < part.polyStart + part.polyCount; k++) {
                    const fmt::BoundPoly& g = polys[k];
                    auto vert = [&](int i) { return xpoint(x, v(verts[part.vertStart + g.v[i]])); };
                    switch (g.type) {
                        case fmt::PolyTri: emit(Tri, vert(0), vert(1), vert(2), {}, 0, k, g.material); break;
                        case fmt::PolySphere: emit(Sphere, vert(0), {}, {}, {}, g.radius, k, g.material); break;
                        case fmt::PolyCapsule: emit(Capsule, vert(0), vert(1), {}, {}, g.radius, k, g.material); break;
                        case fmt::PolyCylinder: emit(Cylinder, vert(0), vert(1), {}, {}, g.radius, k, g.material); break;
                        case fmt::PolyBox: {
                            // Four corners: 0 and 1 opposite on one face, 2 and 3 opposite on the other; corner 2
                            // is adjacent to corner 0 moved across (CodeWalker's reading of phPolygon boxes).
                            V p1 = vert(0), p2 = vert(1), p3 = vert(2), p4 = vert(3);
                            V a1 = ((p3 + p4) - (p1 + p2)) * 0.5f;
                            emit(Box, p1, a1, p3 - (p1 + a1), p4 - (p1 + a1), 0, k, g.material);
                            break;
                        }
                        default: fatal("collision: poly type " + std::to_string(g.type));
                    }
                }
                break;
            case fmt::PartBox: {
                V mn = v(q), mx = v(q + 3);
                emit(Box, xpoint(x, mn), xdir(x, {mx.x - mn.x, 0, 0}), xdir(x, {0, mx.y - mn.y, 0}), xdir(x, {0, 0, mx.z - mn.z}), 0,
                     fmt::kNone, part.material);
                break;
            }
            case fmt::PartSphere: emit(Sphere, xpoint(x, v(q)), {}, {}, {}, q[3], fmt::kNone, part.material); break;
            case fmt::PartCapsule:
            case fmt::PartCylinder: {
                V cen = v(q), h = {0, q[3], 0};
                emit(part.type == fmt::PartCapsule ? Capsule : Cylinder, xpoint(x, cen - h), xpoint(x, cen + h), {}, {}, q[4], fmt::kNone,
                     part.material);
                break;
            }
            case fmt::PartDisc: {
                V cen = v(q), h = {q[3], 0, 0};
                emit(Cylinder, xpoint(x, cen - h), xpoint(x, cen + h), {}, {}, q[4], fmt::kNone, part.material);
                break;
            }
            default: fatal("collision: part type " + std::to_string(part.type));
        }
    }
    uint32_t n = static_cast<uint32_t>(prims_.size()) - p0;
    if (n == 0) return;
    std::vector<float> boxes(n * 6);
    for (uint32_t i = 0; i < n; i++) primBox(prims_[p0 + i], &boxes[i * 6], &boxes[i * 6 + 3]);
    std::vector<uint32_t> order(n);
    std::iota(order.begin(), order.end(), 0u);
    trees_[bi].node = buildNodes(nodes_, order, boxes, 0, n);
    std::vector<Prim> sorted(n);
    for (uint32_t i = 0; i < n; i++) sorted[i] = prims_[p0 + order[i]];
    std::copy(sorted.begin(), sorted.end(), prims_.begin() + p0);
    for (uint32_t k = trees_[bi].node; k < nodes_.size(); k++)
        if (nodes_[k].count) nodes_[k].start += p0;
}

// Median split on the longest axis of the centroid bounds; leaves of up to 4 items. Returns the root index. Leaf starts
// are positions in `order` (relative to the tree's item range).
uint32_t CollisionWorld::buildNodes(std::vector<Node>& nodes, std::vector<uint32_t>& order, const std::vector<float>& boxes,
                                    uint32_t start, uint32_t count) {
    uint32_t root = static_cast<uint32_t>(nodes.size());
    nodes.push_back({});
    struct Job {
        uint32_t node, start, count;
    };
    std::vector<Job> jobs{{root, start, count}};
    while (!jobs.empty()) {
        Job j = jobs.back();
        jobs.pop_back();
        Node nd{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}, j.start, j.count};
        float cmn[3] = {INFINITY, INFINITY, INFINITY}, cmx[3] = {-INFINITY, -INFINITY, -INFINITY};
        for (uint32_t i = j.start; i < j.start + j.count; i++) {
            const float* b = &boxes[order[i] * 6];
            for (int k = 0; k < 3; k++) {
                nd.mn[k] = std::min(nd.mn[k], b[k]), nd.mx[k] = std::max(nd.mx[k], b[3 + k]);
                float cc = 0.5f * (b[k] + b[3 + k]);
                cmn[k] = std::min(cmn[k], cc), cmx[k] = std::max(cmx[k], cc);
            }
        }
        if (j.count > 4) {
            int ax = 0;
            for (int k = 1; k < 3; k++)
                if (cmx[k] - cmn[k] > cmx[ax] - cmn[ax]) ax = k;
            uint32_t half = j.count / 2;
            std::nth_element(order.begin() + j.start, order.begin() + j.start + half, order.begin() + j.start + j.count,
                             [&](uint32_t a, uint32_t b) { return boxes[a * 6 + ax] + boxes[a * 6 + 3 + ax] < boxes[b * 6 + ax] + boxes[b * 6 + 3 + ax]; });
            uint32_t l = static_cast<uint32_t>(nodes.size());
            nodes.push_back({});
            nodes.push_back({});
            nd.start = l, nd.count = 0;
            jobs.push_back({l, j.start, half});
            jobs.push_back({l + 1, j.start + half, j.count - half});
        }
        nodes[j.node] = nd;
    }
    return root;
}

bool CollisionWorld::segmentBound(const Instance& in, Vec3 wa, Vec3 wb, const Probe& probe, float& tBest, CollisionHit& hit) const {
    V o = xpoint(in.toLocal.m.data(), v(wa)), e = xpoint(in.toLocal.m.data(), v(wb));
    V dir = e - o, inv = {1.0f / dir.x, 1.0f / dir.y, 1.0f / dir.z};
    bool any = false;
    uint32_t stack[64];
    int sp = 0;
    stack[sp++] = trees_[in.bound].node;
    while (sp) {
        const Node& n = nodes_[stack[--sp]];
        if (!slab(n.mn, n.mx, o, inv, tBest)) continue;
        if (n.count == 0) {
            stack[sp++] = n.start;
            stack[sp++] = n.start + 1;
            continue;
        }
        for (uint32_t i = n.start; i < n.start + n.count; i++) {
            const Prim& p = prims_[i];
            if (!(p.typeFlags & probe.typeMask) || !(p.includeFlags & probe.probeType) || (p.ignore & probe.options)) continue;
            float t;
            V nn;
            if (!hitPrim(p, o, dir, tBest, t, nn)) continue;
            tBest = t;
            any = true;
            V wn = norm(xdir(in.toWorld.m.data(), nn));
            V wp = v(wa) + (v(wb) - v(wa)) * t;
            hit = {t, {wp.x, wp.y, wp.z}, {wn.x, wn.y, wn.z}, 0, p.part, p.poly, p.material, in.entity};
        }
    }
    return any;
}

bool CollisionWorld::segment(Vec3 a, Vec3 b, const Probe& probe, CollisionHit& hit) const {
    if (top_.empty()) return false;
    V o = v(a), dir = v(b) - o, inv = {1.0f / dir.x, 1.0f / dir.y, 1.0f / dir.z};
    float tBest = 1.0f;
    bool any = false;
    uint32_t stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp) {
        const Node& n = top_[stack[--sp]];
        if (!slab(n.mn, n.mx, o, inv, tBest)) continue;
        if (n.count == 0) {
            stack[sp++] = n.start;
            stack[sp++] = n.start + 1;
            continue;
        }
        for (uint32_t i = n.start; i < n.start + n.count; i++) {
            uint32_t ii = topOrder_[i];
            if (segmentBound(inst_[ii], a, b, probe, tBest, hit)) {
                hit.instance = ii;
                any = true;
            }
        }
    }
    return any;
}

const char* CollisionWorld::materialName(uint32_t m) const {
    auto names = c_.collision.get<uint32_t>("materialnames");
    return m < names.size() ? c_.collision.str(names[m]) : "?";
}

const char* CollisionWorld::boundName(uint32_t b) const {
    return c_.collision.str(c_.collision.get<fmt::Bound>("bounds")[b].name);
}

}  // namespace tse
