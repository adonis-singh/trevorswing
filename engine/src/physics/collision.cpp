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

// Closest-point queries run in double.
struct D {
    double x, y, z;
};
D dv(V a) { return {a.x, a.y, a.z}; }
D operator+(D a, D b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
D operator-(D a, D b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
D operator*(D a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(D a, D b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
D cross(D a, D b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V fv(D a) { return {float(a.x), float(a.y), float(a.z)}; }
Vec3 fv3(V a) { return {a.x, a.y, a.z}; }

// Spheres and capsules are their centre point / axis grown by r; the other primitives have no radius.
double coreRadius(const CollisionWorld::Prim& p) {
    return p.type == CollisionWorld::Sphere || p.type == CollisionWorld::Capsule ? p.r : 0.0;
}

// The point of a primitive's core furthest along n.
D support(const CollisionWorld::Prim& p, D n) {
    const D a = dv(v(p.a)), b = dv(v(p.b)), c = dv(v(p.c)), d = dv(v(p.d));
    switch (p.type) {
        case CollisionWorld::Tri: {
            const double da = dot(a, n), db = dot(b, n), dc = dot(c, n);
            return da >= db && da >= dc ? a : db >= dc ? b : c;
        }
        case CollisionWorld::Sphere: return a;
        case CollisionWorld::Capsule: return dot(b - a, n) > 0 ? b : a;
        case CollisionWorld::Cylinder: {
            const D ax = b - a;
            const D end = dot(ax, n) > 0 ? b : a;
            // n - ax (n.ax) / ax.ax keeps an error along ax as large as the rest when n is nearly along ax.
            const D perp = cross(cross(ax, n), ax);
            const double pl = std::sqrt(dot(perp, perp));
            return pl > 0 ? end + perp * (p.r / pl) : end;
        }
        case CollisionWorld::Box:
            return a + (dot(b, n) > 0 ? b : D{}) + (dot(c, n) > 0 ? c : D{}) + (dot(d, n) > 0 ? d : D{});
    }
    fatal("collision: prim type " + std::to_string(p.type));
}

// A vertex of the Minkowski difference segment - core: w = s - k.
struct Mink {
    D w, s, k;
};

// The point of the simplex closest to the origin (Ericson, Real-Time Collision Detection 5.1.5 / 9.5.2): the simplex
// is reduced to the vertices that carry it, `lam` their weights.
D closestSegment(Mink* m, int& n, double* lam) {
    const D ab = m[1].w - m[0].w;
    const double t = -dot(m[0].w, ab) / dot(ab, ab);
    if (!(t > 0)) return n = 1, lam[0] = 1, m[0].w;
    if (t >= 1) return m[0] = m[1], n = 1, lam[0] = 1, m[0].w;
    return lam[0] = 1 - t, lam[1] = t, m[0].w + ab * t;
}

D closestTriangle(Mink* m, int& n, double* lam) {
    const D a = m[0].w, b = m[1].w, c = m[2].w, ab = b - a, ac = c - a;
    const double d1 = -dot(ab, a), d2 = -dot(ac, a);
    if (d1 <= 0 && d2 <= 0) return n = 1, lam[0] = 1, a;
    const double d3 = -dot(ab, b), d4 = -dot(ac, b);
    if (d3 >= 0 && d4 <= d3) return m[0] = m[1], n = 1, lam[0] = 1, b;
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        const double t = d1 / (d1 - d3);
        return n = 2, lam[0] = 1 - t, lam[1] = t, a + ab * t;
    }
    const double d5 = -dot(ab, c), d6 = -dot(ac, c);
    if (d6 >= 0 && d5 <= d6) return m[0] = m[2], n = 1, lam[0] = 1, c;
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        const double t = d2 / (d2 - d6);
        return m[1] = m[2], n = 2, lam[0] = 1 - t, lam[1] = t, a + ac * t;
    }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
        const double t = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return m[0] = m[1], m[1] = m[2], n = 2, lam[0] = 1 - t, lam[1] = t, b + (c - b) * t;
    }
    const double den = 1 / (va + vb + vc), sv = vb * den, sw = vc * den;
    return lam[0] = 1 - sv - sw, lam[1] = sv, lam[2] = sw, a + ab * sv + ac * sw;
}

// Tetrahedron: the closest of the faces the origin lies outside of; n stays 4 when it is inside.
D closestTetrahedron(Mink* m, int& n, double* lam) {
    static constexpr int kFace[4][4] = {{0, 1, 2, 3}, {0, 2, 3, 1}, {0, 3, 1, 2}, {1, 3, 2, 0}};
    double best = INFINITY;
    D v{};
    Mink bestM[3];
    int bestN = 0;
    double bestLam[3];
    for (const auto& f : kFace) {
        const D a = m[f[0]].w, nrm = cross(m[f[1]].w - a, m[f[2]].w - a);
        const double side = dot(m[f[3]].w - a, nrm);
        if (side != 0 && dot(a * -1.0, nrm) * side > 0) continue;
        Mink t[3] = {m[f[0]], m[f[1]], m[f[2]]};
        int tn = 3;
        double tl[3];
        const D q = closestTriangle(t, tn, tl);
        if (dot(q, q) < best) best = dot(q, q), v = q, bestN = tn, std::copy(t, t + 3, bestM), std::copy(tl, tl + 3, bestLam);
    }
    if (bestN == 0) {
        // Inside: the origin's barycentric weights.
        const D a = m[0].w, b = m[1].w, c = m[2].w, d = m[3].w;
        const double vol = dot(b - a, cross(c - a, d - a));
        lam[1] = dot(a * -1.0, cross(c - a, d - a)) / vol;
        lam[2] = dot(b - a, cross(a * -1.0, d - a)) / vol;
        lam[3] = dot(b - a, cross(c - a, a * -1.0)) / vol;
        lam[0] = 1 - lam[1] - lam[2] - lam[3];
        return {};
    }
    n = bestN;
    std::copy(bestM, bestM + 3, m);
    std::copy(bestLam, bestLam + 3, lam);
    return v;
}

// Closest points of the convex hull of q[0..nq) (a segment: nq 2) and a primitive's core: GJK on their Minkowski
// difference. Returns the distance, 0 when they intersect (onSeg and onCore then a common point).
double closestCore(const D* q, int nq, const CollisionWorld::Prim& p, D& onSeg, D& onCore) {
    Mink m[4];
    double lam[4] = {1};
    int n = 1;
    {
        const D k = support(p, q[0] - dv(v(p.a)));
        m[0] = {q[0] - k, q[0], k};
    }
    D vv = m[0].w;
    for (int it = 0; it < 64; it++) {
        const double vl = dot(vv, vv);
        if (vl < 1e-24) break;
        // The query's point furthest along -v: a later point replaces the kept one when further.
        D s = q[0];
        for (int i = 1; i < nq; i++)
            if (dot(q[i] - s, vv) < 0) s = q[i];
        const D k = support(p, vv);
        const D w = s - k;
        // |v| - distance <= (v.v - v.w) / |v|: stop within 1e-8 of the distance.
        if (vl - dot(vv, w) <= 1e-8 * vl) break;
        Mink keep[4];
        double keepLam[4];
        const int keepN = n;
        std::copy(m, m + 4, keep);
        std::copy(lam, lam + 4, keepLam);
        m[n++] = {w, s, k};
        const D nv = n == 2 ? closestSegment(m, n, lam) : n == 3 ? closestTriangle(m, n, lam) : closestTetrahedron(m, n, lam);
        // Near the end the new vertex is nearly coplanar with the simplex; a step that gains nothing or a flat
        // tetrahedron (whose inside test rounding decides) keeps the last simplex.
        bool flat = false;
        if (n == 4) {
            const D e1 = m[1].w - m[0].w, e2 = m[2].w - m[0].w, e3 = m[3].w - m[0].w;
            const double scale = std::max({dot(e1, e1), dot(e2, e2), dot(e3, e3)});
            flat = std::fabs(dot(e1, cross(e2, e3))) <= 1e-9 * scale * std::sqrt(scale);
        }
        if (flat || (n < 4 && !(dot(nv, nv) < vl))) {
            n = keepN;
            std::copy(keep, keep + 4, m);
            std::copy(keepLam, keepLam + 4, lam);
            break;
        }
        vv = nv;
        if (n == 4) {
            vv = {};
            break;
        }
    }
    onSeg = onCore = {};
    for (int i = 0; i < n; i++) onSeg = onSeg + m[i].s * lam[i], onCore = onCore + m[i].k * lam[i];
    return std::sqrt(dot(vv, vv));
}

// The direction out of a primitive at a point on its core (closestCore returned 0): the triangle's normal facing
// `toward`, else away from the primitive's centre.
D insideNormal(const CollisionWorld::Prim& p, D at, D toward) {
    const D a = dv(v(p.a)), b = dv(v(p.b)), c = dv(v(p.c)), d = dv(v(p.d));
    D n;
    switch (p.type) {
        case CollisionWorld::Tri: n = cross(b - a, c - a), n = dot(n, toward) < 0 ? n * -1.0 : n; break;
        case CollisionWorld::Sphere: n = at - a; break;
        case CollisionWorld::Capsule:
        case CollisionWorld::Cylinder: n = at - (a + b) * 0.5; break;
        case CollisionWorld::Box: n = at - (a + (b + c + d) * 0.5); break;
    }
    return n * (1 / std::sqrt(dot(n, n)));
}

constexpr double kTouch = 1e-5;  // the cast stops this close to the primitive
// A start this deep inside a primitive still touches it: float positions round by up to 1.2e-4 m inside 4 km.
constexpr double kOverlap = 1e-3;

// The most query points a cast takes: hknpCylinderShape's 2 x 64 vertices (msm2/cylinder.h).
constexpr int kMaxQueryPoints = 128;

// The query hull q[0..nq) grown by r with points inside a primitive's core (closestCore returned 0, onCore a common
// point): of the directions that can separate them (a box's six face normals; a cylinder's axis both ways and the
// radial one through onCore; a sphere's or capsule's radial one through the hull's centroid), the one that needs the
// least shift. depth that shift, normal it, pos the deepest query point moved onto the primitive's surface.
void penetration(const CollisionWorld::Prim& p, const D* q, int nq, double r, D onCore, double& depth, D& normal,
                 D& pos) {
    const D a = dv(v(p.a)), b = dv(v(p.b));
    D mid{};
    for (int j = 0; j < nq; j++) mid = mid + q[j] * (1.0 / nq);
    D dirs[6];
    int nd = 0;
    auto add = [&](D d) {
        const double l = std::sqrt(dot(d, d));
        if (l > 0) dirs[nd++] = d * (1 / l);
    };
    switch (p.type) {
        case CollisionWorld::Box:
            for (const D e : {b, dv(v(p.c)), dv(v(p.d))}) add(e), add(e * -1.0);
            break;
        case CollisionWorld::Cylinder: {
            const D ax = b - a;
            add(ax), add(ax * -1.0);
            add(cross(cross(ax, onCore - a), ax));
            break;
        }
        case CollisionWorld::Sphere: add(mid - a); break;
        case CollisionWorld::Capsule: {
            const D ax = b - a;
            const double t = std::clamp(dot(mid - a, ax) / dot(ax, ax), 0.0, 1.0);
            add(mid - (a + ax * t));
            break;
        }
        case CollisionWorld::Tri: fatal("collision: a triangle's penetration");
    }
    if (nd == 0) fatal("collision: a cast starting with its centre on a sphere's or capsule's core");
    const double kr = coreRadius(p);
    depth = INFINITY;
    for (int i = 0; i < nd; i++) {
        const D n = dirs[i];
        const double top = dot(support(p, n), n) + kr;
        int lo = 0;
        for (int j = 1; j < nq; j++)
            if (dot(n, q[j]) < dot(n, q[lo])) lo = j;
        const double o = dot(n, q[lo]), shift = top + r - o;
        if (shift < depth) depth = shift, normal = n, pos = q[lo] - n * (o - top);
    }
}

// First t in [0, tMax] at which the convex hull of q[0..nq) grown by r (a capsule: the segment q[0]-q[1]) moved by
// t * move touches the primitive, by conservative advancement along the separating direction (van den Bergen's GJK
// ray cast; exact for convex shapes under translation). A capsule touching at t = 0 and moving away does not hit.
// One that starts more than kOverlap inside:
// - a box, sphere, capsule or cylinder (MSM2's hknpBoxShape / convex shapes): hits whatever the move, at t = minus the
//   depth (the fraction 0x2bf1a80 reads is hknp's signed distance, metres, not a share of the move), normal out of the
//   primitive, pos on its surface. claude-fixes' MSM2 takes against boxes added to tile_m24 (docs/log/claude-fixes.md):
//   a capsule 0.223 m inside a box gets fraction -0.223 on every cast, any move direction; the body's slide then
//   pushes it out by the skin (vf11) or holds it.
// - a triangle: no hit. MSM2's mesh walls do not report a standing capsule whose axis lies in the crawled face
//   (testset zip_wall 9384, WallCrawlToJump; perch-issue 10-02).
bool castPrim(const CollisionWorld::Prim& p, const D* q, int nq, double r, D move, double tMax, double& t, D& pos,
              D& normal) {
    const double kr = coreRadius(p), rr = r + kr;
    t = 0;
    for (int it = 0; it < 64; it++) {
        D a, k;
        D at[kMaxQueryPoints];
        for (int i = 0; i < nq; i++) at[i] = q[i] + move * t;
        const double dist = closestCore(at, nq, p, a, k);
        if (it == 0 && dist - rr < -kOverlap) {
            if (p.type == CollisionWorld::Tri) return false;
            if (dist > 0) {
                normal = (a - k) * (1 / dist);
                pos = k + normal * kr;
                t = dist - rr;
            } else {
                double depth;
                penetration(p, q, nq, r, k, depth, normal, pos);
                t = -depth;
            }
            return t <= tMax;
        }
        if (dist == 0) return false;
        const D n = (a - k) * (1 / dist);
        const double gap = dist - rr, closing = -dot(move, n);
        if (closing <= 0) return false;
        if (gap <= kTouch) return pos = k + n * kr, normal = n, true;
        t += gap / closing;
        if (t > tMax) return false;
    }
    return false;
}

bool boxOverlap(const float* mn, const float* mx, const float* qmn, const float* qmx) {
    return mn[0] <= qmx[0] && qmn[0] <= mx[0] && mn[1] <= qmx[1] && qmn[1] <= mx[1] && mn[2] <= qmx[2] && qmn[2] <= mx[2];
}

// The AABB of n points grown by r.
void pointsBox(const V* pts, int n, float r, float* mn, float* mx) {
    mn[0] = mn[1] = mn[2] = INFINITY;
    mx[0] = mx[1] = mx[2] = -INFINITY;
    for (int i = 0; i < n; i++) {
        const float q[3] = {pts[i].x, pts[i].y, pts[i].z};
        for (int k = 0; k < 3; k++) mn[k] = std::min(mn[k], q[k] - r), mx[k] = std::max(mx[k], q[k] + r);
    }
}

}  // namespace

// The `limit` nearest hits found so far (fraction type T): below the limit each is kept; then one no farther than the
// farthest kept (the first of equal fractions) replaces it, ties to the later as the single-hit queries always did.
// It is MSM2's query hit collector's rule (IgCollisionQueryHitCollector 0x2bd5f50, msm2host/coll_answer.h) over
// GTA's primitives, one hit per primitive; with limit 1 the nearest hit.
template <class T>
struct CollisionWorld::Nearest {
    uint16_t limit;
    std::vector<CollisionHit>& out;
    std::vector<T> t{};
    size_t farthest() const {
        size_t f = 0;
        for (size_t i = 1; i < t.size(); i++)
            if (t[i] > t[f]) f = i;
        return f;
    }
    // A hit counts when its fraction is at most this.
    T bound(T end) const { return out.size() < limit ? end : t[farthest()]; }
    void add(T tt, const CollisionHit& h) {
        if (out.size() < limit) {
            out.push_back(h);
            t.push_back(tt);
            return;
        }
        const size_t f = farthest();
        out[f] = h;
        t[f] = tt;
    }
};

namespace {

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

CollisionWorld::CollisionWorld(const Cache& c, const WorldView& w, const std::unordered_set<std::string>& groups,
                               std::array<float, 4> xy)
    : c_(c) {
    auto bounds = c.collision.get<fmt::Bound>("bounds");
    // The bound's box (bound space) placed by m meets xy.
    auto inXy = [&](const fmt::Bound& bd, const Mat34& m) {
        float mn[2] = {INFINITY, INFINITY}, mx[2] = {-INFINITY, -INFINITY};
        for (int k = 0; k < 8; k++) {
            V q = xpoint(m.m.data(), {k & 1 ? bd.bbMax[0] : bd.bbMin[0], k & 2 ? bd.bbMax[1] : bd.bbMin[1],
                                      k & 4 ? bd.bbMax[2] : bd.bbMin[2]});
            mn[0] = std::min(mn[0], q.x), mx[0] = std::max(mx[0], q.x);
            mn[1] = std::min(mn[1], q.y), mx[1] = std::max(mx[1], q.y);
        }
        return mx[0] >= xy[0] && mn[0] <= xy[2] && mx[1] >= xy[1] && mn[1] <= xy[3];
    };
    trees_.resize(bounds.size());
    typing_.assign(bounds.size(), ~0u);
    auto add = [&](uint32_t b, int32_t entity, const Mat34& m, const fmt::Archetype* a) {
        buildBound(b, a);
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
        if (!inXy(bd, Mat34::identity())) continue;
        add(b, -1, Mat34::identity(), nullptr);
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
        const Mat34 m = entityMatrix(e, false);
        if (!inXy(bounds[a.collision], m)) continue;
        add(a.collision, static_cast<int32_t>(i), m, &a);
    }
    std::vector<float> boxes(inst_.size() * 6);
    for (size_t i = 0; i < inst_.size(); i++)
        for (int k = 0; k < 3; k++) boxes[i * 6 + k] = inst_[i].mn[k], boxes[i * 6 + 3 + k] = inst_[i].mx[k];
    topOrder_.resize(inst_.size());
    std::iota(topOrder_.begin(), topOrder_.end(), 0u);
    if (!inst_.empty()) buildNodes(top_, topOrder_, boxes, 0, static_cast<uint32_t>(inst_.size()));
}

void CollisionWorld::buildBound(uint32_t bi, const fmt::Archetype* a) {
    using namespace typeflag;
    auto bounds = c_.collision.get<fmt::Bound>("bounds");
    const fmt::Bound& bd = bounds[bi];
    bool dynamic = a && (a->flags & kArchDynamic), all = a && (a->flags & kArchDynamicChildrenAll);
    bool foliage = a && (a->specialAttribute == 11 || a->specialAttribute == 13);
    uint32_t key = a ? 8u | dynamic | all << 1 | foliage << 2 : 16u;
    if (typing_[bi] != ~0u) {
        if (typing_[bi] != key) fatal("collision: bound shared by archetypes typed differently");
        return;
    }
    typing_[bi] = key;
    uint32_t at = 0, ai = 0;
    if (dynamic) at = DynamicPropType, ai = all ? DynamicPropIncludeAll : DynamicPropInclude;
    else if (a && a->kind == fmt::ArchBase && !(bd.flags & fmt::BoundComposite)) at = MapPropType, ai = MapPropInclude;
    if (foliage) at = FoliagePropType, ai = FoliagePropInclude;
    // fn_132e3e0 gives a non-dynamic time archetype (model type 3) no flags: its bound meets no probe
    // (prop_beach_lg_stretch on Vespucci beach, the only one in the whole map).
    if (a && !at && !(bd.flags & fmt::BoundChildFlags) && a->kind != fmt::ArchTime)
        fatal("collision: archetype bound without flags from fn_132e3e0 or its file: " + std::string(c_.collision.str(bd.name)));
    auto parts = c_.collision.get<fmt::BoundPart>("parts");
    auto polys = c_.collision.get<fmt::BoundPoly>("polys");
    auto verts = c_.collision.get<Vec3>("verts");
    uint32_t p0 = static_cast<uint32_t>(prims_.size());
    for (uint32_t pi = bd.partStart; pi < bd.partStart + bd.partCount; pi++) {
        const fmt::BoundPart& part = parts[pi];
        const float* x = part.xform;
        uint32_t tf, inc;
        if (!a) {
            bool typed = part.typeFlags || part.includeFlags;
            if (!typed && !(bd.flags & fmt::BoundMa)) fatal("collision: untyped static bound outside ma@");
            tf = typed ? part.typeFlags : UntypedMa, inc = typed ? part.includeFlags : UntypedMaInclude;
        } else if (!(bd.flags & fmt::BoundChildFlags) || (dynamic && all)) {
            tf = at, inc = ai;
        } else if (!dynamic) {
            tf = part.typeFlags, inc = part.includeFlags;
        } else if (part.typeFlags == 0x40000000) {
            tf = part.typeFlags, inc = ai;
        } else {
            tf = part.typeFlags | at, inc = (part.typeFlags & ~Object) == MapCover ? ai & ~0x210000u : ai;
        }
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

void CollisionWorld::segmentBound(uint32_t ii, Vec3 wa, Vec3 wb, const Probe& probe, Nearest<float>& near) const {
    const Instance& in = inst_[ii];
    V o = xpoint(in.toLocal.m.data(), v(wa)), e = xpoint(in.toLocal.m.data(), v(wb));
    V dir = e - o, inv = {1.0f / dir.x, 1.0f / dir.y, 1.0f / dir.z};
    uint32_t stack[64];
    int sp = 0;
    stack[sp++] = trees_[in.bound].node;
    while (sp) {
        const Node& n = nodes_[stack[--sp]];
        if (!slab(n.mn, n.mx, o, inv, near.bound(1.0f))) continue;
        if (n.count == 0) {
            stack[sp++] = n.start;
            stack[sp++] = n.start + 1;
            continue;
        }
        for (uint32_t i = n.start; i < n.start + n.count; i++) {
            const Prim& p = prims_[i];
            if (!(p.typeFlags & probe.typeMask) || !(p.includeFlags & probe.probeType) || (p.ignore & probe.options)) continue;
            if (probe.accept && !(*probe.accept)(p.material, in.entity, p.typeFlags)) continue;
            float t;
            V nn;
            if (!hitPrim(p, o, dir, near.bound(1.0f), t, nn)) continue;
            V wn = norm(xdir(in.toWorld.m.data(), nn));
            V wp = v(wa) + (v(wb) - v(wa)) * t;
            near.add(t, {t, {wp.x, wp.y, wp.z}, {wn.x, wn.y, wn.z}, ii, p.part, p.poly, p.material, in.entity, p.typeFlags});
        }
    }
}

void CollisionWorld::segment(Vec3 a, Vec3 b, const Probe& probe, uint16_t maxHits, std::vector<CollisionHit>& out) const {
    out.clear();
    if (top_.empty()) return;
    Nearest<float> near{maxHits, out};
    V o = v(a), dir = v(b) - o, inv = {1.0f / dir.x, 1.0f / dir.y, 1.0f / dir.z};
    uint32_t stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp) {
        const Node& n = top_[stack[--sp]];
        if (!slab(n.mn, n.mx, o, inv, near.bound(1.0f))) continue;
        if (n.count == 0) {
            stack[sp++] = n.start;
            stack[sp++] = n.start + 1;
            continue;
        }
        for (uint32_t i = n.start; i < n.start + n.count; i++) segmentBound(topOrder_[i], a, b, probe, near);
    }
}

bool CollisionWorld::segment(Vec3 a, Vec3 b, const Probe& probe, CollisionHit& hit) const {
    std::vector<CollisionHit> out;
    segment(a, b, probe, 1, out);
    if (out.empty()) return false;
    hit = out[0];
    return true;
}

template <class F>
void CollisionWorld::instancesNear(const float* qmn, const float* qmx, F&& visit) const {
    if (top_.empty()) return;
    uint32_t stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp) {
        const Node& n = top_[stack[--sp]];
        if (!boxOverlap(n.mn, n.mx, qmn, qmx)) continue;
        if (n.count == 0) {
            stack[sp++] = n.start;
            stack[sp++] = n.start + 1;
            continue;
        }
        for (uint32_t i = n.start; i < n.start + n.count; i++)
            if (boxOverlap(inst_[topOrder_[i]].mn, inst_[topOrder_[i]].mx, qmn, qmx)) visit(topOrder_[i]);
    }
}

template <class F>
void CollisionWorld::nearPrims(const Instance& in, const float* lmn, const float* lmx, const Probe& probe, F&& visit) const {
    uint32_t stack[64];
    int sp = 0;
    stack[sp++] = trees_[in.bound].node;
    while (sp) {
        const Node& n = nodes_[stack[--sp]];
        if (!boxOverlap(n.mn, n.mx, lmn, lmx)) continue;
        if (n.count == 0) {
            stack[sp++] = n.start;
            stack[sp++] = n.start + 1;
            continue;
        }
        for (uint32_t i = n.start; i < n.start + n.count; i++) {
            const Prim& p = prims_[i];
            if (!(p.typeFlags & probe.typeMask) || !(p.includeFlags & probe.probeType) || (p.ignore & probe.options)) continue;
            if (probe.accept && !(*probe.accept)(p.material, in.entity, p.typeFlags)) continue;
            visit(p);
        }
    }
}

void CollisionWorld::capsule(Vec3 a, Vec3 b, float r, Vec3 move, const Probe& probe, uint16_t maxHits,
                            std::vector<CollisionHit>& out) const {
    out.clear();
    Nearest<double> near{maxHits, out};
    const V wpts[4] = {v(a), v(b), v(a) + v(move), v(b) + v(move)};
    float qmn[3], qmx[3];
    pointsBox(wpts, 4, r, qmn, qmx);
    instancesNear(qmn, qmx, [&](uint32_t ii) {
        const Instance& in = inst_[ii];
        const float* L = in.toLocal.m.data();
        const V la = xpoint(L, v(a)), lb = xpoint(L, v(b)), lm = xdir(L, v(move));
        const V lpts[4] = {la, lb, la + lm, lb + lm};
        float lmn[3], lmx[3];
        pointsBox(lpts, 4, r, lmn, lmx);
        nearPrims(in, lmn, lmx, probe, [&](const Prim& p) {
            double t;
            D pos, n;
            const D seg[2] = {dv(la), dv(lb)};
            if (!castPrim(p, seg, 2, r, dv(lm), near.bound(1.0), t, pos, n)) return;
            const float* W = in.toWorld.m.data();
            near.add(t, {float(t), fv3(xpoint(W, fv(pos))), fv3(xdir(W, fv(n))), ii, p.part, p.poly, p.material, in.entity,
                         p.typeFlags});
        });
    });
}

bool CollisionWorld::capsule(Vec3 a, Vec3 b, float r, Vec3 move, const Probe& probe, CollisionHit& hit) const {
    std::vector<CollisionHit> out;
    capsule(a, b, r, move, probe, 1, out);
    if (out.empty()) return false;
    hit = out[0];
    return true;
}

void CollisionWorld::convex(const Vec3* pts, int n, float r, Vec3 move, const Probe& probe, uint16_t maxHits,
                            std::vector<CollisionHit>& out) const {
    if (n < 1 || n > kMaxQueryPoints) fatal("collision: convex cast of " + std::to_string(n) + " points");
    out.clear();
    Nearest<double> near{maxHits, out};
    V wpts[2 * kMaxQueryPoints];
    for (int i = 0; i < n; i++) wpts[i] = v(pts[i]), wpts[n + i] = v(pts[i]) + v(move);
    float qmn[3], qmx[3];
    pointsBox(wpts, 2 * n, r, qmn, qmx);
    instancesNear(qmn, qmx, [&](uint32_t ii) {
        const Instance& in = inst_[ii];
        const float* L = in.toLocal.m.data();
        const V lm = xdir(L, v(move));
        V lpts[2 * kMaxQueryPoints];
        D lq[kMaxQueryPoints];
        for (int i = 0; i < n; i++) {
            lpts[i] = xpoint(L, v(pts[i])), lpts[n + i] = lpts[i] + lm;
            lq[i] = dv(lpts[i]);
        }
        float lmn[3], lmx[3];
        pointsBox(lpts, 2 * n, r, lmn, lmx);
        nearPrims(in, lmn, lmx, probe, [&](const Prim& p) {
            double t;
            D pos, nrm;
            if (!castPrim(p, lq, n, r, dv(lm), near.bound(1.0), t, pos, nrm)) return;
            const float* W = in.toWorld.m.data();
            near.add(t, {float(t), fv3(xpoint(W, fv(pos))), fv3(xdir(W, fv(nrm))), ii, p.part, p.poly, p.material, in.entity,
                         p.typeFlags});
        });
    });
}

bool CollisionWorld::castConvexPrim(const Prim& p, const Vec3* pts, int n, float r, Vec3 move, float& t, Vec3& pos,
                                    Vec3& normal) {
    if (n < 1 || n > kMaxQueryPoints) fatal("collision: convex cast of " + std::to_string(n) + " points");
    D q[kMaxQueryPoints];
    for (int i = 0; i < n; i++) q[i] = dv(v(pts[i]));
    double tt;
    D dp, dn;
    if (!castPrim(p, q, n, r, dv(v(move)), 1.0, tt, dp, dn)) return false;
    t = float(tt), pos = fv3(fv(dp)), normal = fv3(fv(dn));
    return true;
}

void CollisionWorld::overlap(Vec3 c, float r, const Probe& probe, std::vector<CollisionHit>& out) const {
    out.clear();
    float qmn[3], qmx[3];
    const V wc = v(c);
    pointsBox(&wc, 1, r, qmn, qmx);
    instancesNear(qmn, qmx, [&](uint32_t ii) {
        const Instance& in = inst_[ii];
        const V lc = xpoint(in.toLocal.m.data(), wc);
        float lmn[3], lmx[3];
        pointsBox(&lc, 1, r, lmn, lmx);
        nearPrims(in, lmn, lmx, probe, [&](const Prim& p) {
            D s, k;
            const D pc = dv(lc);
            const D pt[2] = {pc, pc};
            const double dist = closestCore(pt, 2, p, s, k), kr = coreRadius(p);
            if (!(dist - kr < r)) return;
            const D n = dist > 0 ? (pc - k) * (1 / dist) : insideNormal(p, k, pc - dv(v(p.a)));
            const float* W = in.toWorld.m.data();
            out.push_back({float(dist - kr), fv3(xpoint(W, fv(k + n * kr))), fv3(xdir(W, fv(n))), ii, p.part, p.poly,
                           p.material, in.entity, p.typeFlags});
        });
    });
}

const char* CollisionWorld::materialName(uint32_t m) const {
    auto names = c_.collision.get<uint32_t>("materialnames");
    return m < names.size() ? c_.collision.str(names[m]) : "?";
}

const char* CollisionWorld::boundName(uint32_t b) const {
    return c_.collision.str(c_.collision.get<fmt::Bound>("bounds")[b].name);
}

}  // namespace tse
