#include "webdraw.h"

#include <cmath>
#include <cstring>
#include <utility>

#include "msm2/webmesh_tube.h"
#include "natives.h"

namespace msm2host {

namespace {

constexpr int kAlpha = 168;  // 0.66 * 255: the web material's cm[4].w
constexpr int kMaxPolys = 6000;

struct Vert {
    GVec p, n;
};

// The 16-byte MSM2 vertex (webmesh_tube.h): i16 x, y, z at +0; the normal's 10-bit hemisphere code at +8 (x bits 0-9,
// y 10-19, z sign bit 31), decoded as web.vert does.
Vert decode(const uint8_t* v, Vec3 center, float scale, const msm2::Mat4* xf) {
    int16_t q[3];
    uint32_t w;
    std::memcpy(q, v, 6);
    std::memcpy(&w, v + 8, 4);
    const float nx = float(w & 1023u) * 0.000977517105638980865478515625f * 2.8284270763397216796875f - 1.41421353816986083984375f;
    const float ny = float((w >> 10) & 1023u) * 0.000977517105638980865478515625f * 2.8284270763397216796875f - 1.41421353816986083984375f;
    const float d = nx * nx + ny * ny, k = std::sqrt(1.0f - d * 0.25f), nz = std::fabs(1.0f - d * 0.5f);
    Vec3 p{center.x + q[0] * scale, center.y + q[1] * scale, center.z + q[2] * scale};
    Vec3 n{k * nx, k * ny, (w >> 31) ? nz : -nz};
    if (xf) {
        const msm2::Vec4* r = xf->r;
        p = {p.x * r[0].x + p.y * r[1].x + p.z * r[2].x + r[3].x, p.x * r[0].y + p.y * r[1].y + p.z * r[2].y + r[3].y,
             p.x * r[0].z + p.y * r[1].z + p.z * r[2].z + r[3].z};
        n = {n.x * r[0].x + n.y * r[1].x + n.z * r[2].x, n.x * r[0].y + n.y * r[1].y + n.z * r[2].y,
             n.x * r[0].z + n.y * r[1].z + n.z * r[2].z};
    }
    return {toGta(p), toGta(n)};
}

GVec sub(GVec a, GVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(GVec a, GVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
GVec cross(GVec a, GVec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

}  // namespace

WebDrawer::WebDrawer(const std::string& msm2Dir) : look_(msm2::LoadWebLook(msm2::assets::Archives(msm2Dir))) {}

void WebDrawer::mesh(const uint8_t* verts, const uint16_t* idx, size_t n, Vec3 center, float scale,
                     const msm2::Mat4* xf, GVec eye) {
    for (size_t i = 0; i + 2 < n && polys_ < kMaxPolys; i += 3) {
        Vert a = decode(verts + 16 * size_t(idx[i]), center, scale, xf);
        Vert b = decode(verts + 16 * size_t(idx[i + 1]), center, scale, xf);
        Vert c = decode(verts + 16 * size_t(idx[i + 2]), center, scale, xf);
        GVec fn = cross(sub(b.p, a.p), sub(c.p, a.p));
        if (dot(fn, {a.n.x + b.n.x + c.n.x, a.n.y + b.n.y + c.n.y, a.n.z + b.n.z + c.n.z}) < 0) {
            std::swap(b, c);
            fn = {-fn.x, -fn.y, -fn.z};
        }
        if (dot(fn, sub(eye, a.p)) <= 0) continue;
        GRAPHICS::DRAW_POLY(a.p.x, a.p.y, a.p.z, b.p.x, b.p.y, b.p.z, c.p.x, c.p.y, c.p.z, 255, 255, 255, kAlpha);
        ++polys_;
    }
}

void WebDrawer::draw(const Vec3* points, uint32_t count, uint32_t seed, GVec eye) {
    const msm2::SplineTube t = msm2::BuildRopeTube(points, count, look_.innerRadius, look_.tileDistance, false);
    if (t.rings == 0) return;
    mesh(t.verts.data(), t.idx.data(), t.idx.size(), t.center, t.scale, nullptr, eye);
    for (const msm2::RopeKnot& k : msm2::BuildRopeKnots(points, count, false, look_.knots(), seed, toMsm2(eye))) {
        for (const msm2::assets::ModelMesh& m : look_.knotModels[k.model].meshes)
            mesh(m.verts.data(), m.idx.data(), m.idx.size(), {0, 0, 0}, m.positionScale, &k.transform, eye);
    }
}

}  // namespace msm2host
