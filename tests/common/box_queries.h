// Axis-aligned boxes as the host tests' stand-in worlds (msm2host::World fakes): per-box queries and the hit limit.
// A query answers one hit per box; with a limit the nearest are kept as CollisionWorld keeps its primitives' hits
// (the first found, then each no farther than the farthest kept, in its place: engine/src/physics/collision.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "traversal.h"
#include "tse/physics.h"

namespace boxq {

using msm2host::RayHit;
using msm2host::Vec3;

struct Box {
    Vec3 lo, hi;
};

// The sphere (c, r) against box x: closest point, normal toward c, distance; from inside, the nearest face.
inline bool touch(const Box& x, const Vec3& c, float r, RayHit& h) {
    const Vec3 q = {std::fmin(std::fmax(c.x, x.lo.x), x.hi.x), std::fmin(std::fmax(c.y, x.lo.y), x.hi.y),
                    std::fmin(std::fmax(c.z, x.lo.z), x.hi.z)};
    const Vec3 d = {c.x - q.x, c.y - q.y, c.z - q.z};
    const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (!(l < r)) return false;
    h = {};
    if (l > 0.0f) {
        h.pos = q, h.normal = {d.x / l, d.y / l, d.z / l}, h.dist = l;
        return true;
    }
    const float lo[3] = {c.x - x.lo.x, c.y - x.lo.y, c.z - x.lo.z}, hi[3] = {x.hi.x - c.x, x.hi.y - c.y, x.hi.z - c.z};
    int k = 0;
    float best = lo[0], sign = -1.0f;
    for (int i = 0; i < 3; i++) {
        if (lo[i] < best) best = lo[i], k = i, sign = -1.0f;
        if (hi[i] < best) best = hi[i], k = i, sign = 1.0f;
    }
    float n[3] = {}, p[3] = {c.x, c.y, c.z};
    n[k] = sign;
    p[k] += sign * best;
    h.pos = {p[0], p[1], p[2]}, h.normal = {n[0], n[1], n[2]}, h.dist = 0.0f;
    return true;
}

// The segment a-b (a sphere of radius r along it) against the boxes grown by r: the nearest entry.
inline bool cast(const Box* first, const Box* last, const Vec3& a, const Vec3& b, float r, RayHit& hit) {
    const float d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, o[3] = {a.x, a.y, a.z};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    bool found = false;
    float best = 2.0f;
    for (const Box* bx = first; bx != last; ++bx) {
        const Box& x = *bx;
        const float lo[3] = {x.lo.x - r, x.lo.y - r, x.lo.z - r}, hi[3] = {x.hi.x + r, x.hi.y + r, x.hi.z + r};
        float t0 = 0.0f, t1 = 1.0f;
        int axis = -1;
        float sign = 0.0f;
        bool miss = false;
        for (int k = 0; k < 3 && !miss; k++) {
            if (std::fabs(d[k]) < 1e-9f) {
                miss = o[k] < lo[k] || o[k] > hi[k];
                continue;
            }
            float ta = (lo[k] - o[k]) / d[k], tb = (hi[k] - o[k]) / d[k];
            float s = -1.0f;
            if (ta > tb) std::swap(ta, tb), s = 1.0f;
            if (ta > t0) t0 = ta, axis = k, sign = s;
            t1 = std::fmin(t1, tb);
            miss = t0 > t1;
        }
        if (miss || axis < 0 || t0 >= best) continue;
        found = true;
        best = t0;
        float nv[3] = {};
        nv[axis] = sign;
        const Vec3 n = {nv[0], nv[1], nv[2]};
        const Vec3 c = {o[0] + d[0] * t0, o[1] + d[1] * t0, o[2] + d[2] * t0};
        hit.normal = n;
        hit.pos = {c.x - n.x * r, c.y - n.y * r, c.z - n.z * r};
        hit.dist = t0 * len;
        hit.entity = 0;
        hit.vehicle = false;
    }
    return found;
}

// The capsule (axis a-b, radius r) moved by `move` against box x, as 5 spheres along its axis (CollisionWorld::capsule's
// rule: a box the capsule starts overlapping does not hit), each swept by cast.
inline bool capsule(const Box& x, const Vec3& a, const Vec3& b, float r, const Vec3& move, RayHit& hit) {
    bool any = false;
    for (int i = 0; i <= 4; i++) {
        const float t = i * 0.25f;
        const Vec3 p = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
        RayHit h{};
        if (touch(x, p, r, h)) return false;
        if (cast(&x, &x + 1, p, {p.x + move.x, p.y + move.y, p.z + move.z}, r, h) && (!any || h.dist < hit.dist))
            hit = h, any = true;
    }
    return any;
}

// The convex hull of `pts` grown by r (the crawl body's cylinder, msm2/cylinder.h) moved by `move` against box x, as
// CollisionWorld::convex casts it (its castConvexPrim on the box as a primitive).
inline bool convex(const Box& x, const std::vector<Vec3>& pts, float r, const Vec3& move, RayHit& h) {
    std::vector<tse::Vec3> q;
    for (const Vec3& p : pts) q.push_back({p.x, p.y, p.z});
    tse::CollisionWorld::Prim p{};
    p.type = tse::CollisionWorld::Box;
    p.a[0] = x.lo.x, p.a[1] = x.lo.y, p.a[2] = x.lo.z;
    p.b[0] = x.hi.x - x.lo.x, p.c[1] = x.hi.y - x.lo.y, p.d[2] = x.hi.z - x.lo.z;
    float t;
    tse::Vec3 pos, nrm;
    if (!tse::CollisionWorld::castConvexPrim(p, q.data(), int(q.size()), r, {move.x, move.y, move.z}, t, pos, nrm))
        return false;
    h = {};
    h.pos = {pos.x, pos.y, pos.z}, h.normal = {nrm.x, nrm.y, nrm.z};
    h.dist = t * std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
    return true;
}

// One hit per box (`hit(box, RayHit&)`) whose surface `mask` meets (World::meets; every box has the map's flags),
// the `maxHits` nearest kept.
template <class F>
void nearest(const std::vector<Box>& boxes, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out, F&& hit) {
    out.clear();
    for (const Box& x : boxes) {
        RayHit h{};
        if (!hit(x, h) || !msm2host::World::meets(h, mask)) continue;
        if (out.size() < maxHits) {
            out.push_back(h);
            continue;
        }
        auto far = out.begin();
        for (auto it = out.begin(); it != out.end(); ++it)
            if (it->dist > far->dist) far = it;
        if (h.dist <= far->dist) *far = h;
    }
}

}  // namespace boxq
