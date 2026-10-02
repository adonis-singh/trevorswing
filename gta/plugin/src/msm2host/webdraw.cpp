#include "webdraw.h"

#include <cstring>
#include <utility>

#include "msm2/webmesh_tube.h"
#include "natives.h"

namespace msm2host {

namespace {

// SwingRopeConfig.InnerRadius (configs/core/swing); TileDistance is the class default 1 (rope +0x870 in the
// dev/webline-3 recording).
constexpr float kInnerRadius = 0.0075f, kTileDistance = 1.0f;
constexpr int kAlpha = 168;  // 0.66 * 255: the material's cm[4].w

struct Vert {
    GVec p, n;
};

// msm2::SplineTube's vertex: i16 x, y, z at +0; the normal's 10-bit hemisphere code at +8 (x bits 0-9, y 10-19,
// z sign bit 31), decoded as web.vert does.
Vert decode(const msm2::SplineTube& t, uint32_t i) {
    const uint8_t* v = t.verts.data() + 16 * size_t(i);
    int16_t q[3];
    uint32_t w;
    std::memcpy(q, v, 6);
    std::memcpy(&w, v + 8, 4);
    float nx = float(w & 1023u) * 0.000977517105638980865478515625f * 2.8284270763397216796875f - 1.41421353816986083984375f;
    float ny = float((w >> 10) & 1023u) * 0.000977517105638980865478515625f * 2.8284270763397216796875f - 1.41421353816986083984375f;
    float d = nx * nx + ny * ny, k = std::sqrt(1.0f - d * 0.25f), nz = std::fabs(1.0f - d * 0.5f);
    Vec3 p{t.center.x + q[0] * t.scale, t.center.y + q[1] * t.scale, t.center.z + q[2] * t.scale};
    return {toGta(p), toGta({k * nx, k * ny, (w >> 31) ? nz : -nz})};
}

GVec sub(GVec a, GVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(GVec a, GVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
GVec cross(GVec a, GVec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

}  // namespace

void drawWeb(const Vec3* points, uint32_t count, GVec eye) {
    const msm2::SplineTube t = msm2::BuildRopeTube(points, count, kInnerRadius, kTileDistance, false);
    if (t.rings == 0) return;
    for (size_t i = 0; i + 2 < t.idx.size(); i += 3) {
        Vert a = decode(t, t.idx[i]), b = decode(t, t.idx[i + 1]), c = decode(t, t.idx[i + 2]);
        GVec fn = cross(sub(b.p, a.p), sub(c.p, a.p));
        if (dot(fn, {a.n.x + b.n.x + c.n.x, a.n.y + b.n.y + c.n.y, a.n.z + b.n.z + c.n.z}) < 0) {
            std::swap(b, c);
            fn = {-fn.x, -fn.y, -fn.z};
        }
        if (dot(fn, sub(eye, a.p)) <= 0) continue;
        GRAPHICS::DRAW_POLY(a.p.x, a.p.y, a.p.z, b.p.x, b.p.y, b.p.z, c.p.x, c.p.y, c.p.z, 255, 255, 255, kAlpha);
    }
}

}  // namespace msm2host
