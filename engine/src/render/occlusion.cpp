#include "occlusion.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>

namespace tse {

namespace {

constexpr int kSW = 2 * Occlusion::kW, kSH = 2 * Occlusion::kH;
constexpr float kRasterNear = 0.1f, kTestNear = 0.1f;
constexpr float kClear = 0.0f;
// 0x142945e80: the box's 12 triangles over fn_1efe870's corner order.
constexpr uint8_t kBoxIndices[36] = {2, 3, 1, 0, 2, 1, 4, 5, 3, 2, 4, 3, 6, 7, 5, 4, 6, 5,
                                     0, 1, 7, 6, 0, 7, 3, 5, 7, 1, 3, 7, 4, 2, 0, 6, 4, 0};
// fn_1f06820's 12 triangles of a box, corners indexed x | y << 1 | z << 2 (min / max).
constexpr uint8_t kAabbIndices[36] = {2, 3, 1, 0, 2, 1, 1, 3, 7, 5, 1, 7, 2, 6, 7, 3, 2, 7,
                                      6, 2, 0, 4, 6, 0, 4, 5, 7, 6, 4, 7, 0, 1, 5, 4, 0, 5};
// fn_2c0c20's light icosahedron: unit vertices 0x142ea0280, 20 triangles 0x142884aa0.
constexpr float kIcosahedron[12][3] = {{0, -0.525731f, 0.850651f}, {0.850651f, 0, 0.525731f}, {0.850651f, 0, -0.525731f},
                                       {-0.850651f, 0, -0.525731f}, {-0.850651f, 0, 0.525731f}, {-0.525731f, 0.850651f, 0},
                                       {0.525731f, 0.850651f, 0}, {0.525731f, -0.850651f, 0}, {-0.525731f, -0.850651f, 0},
                                       {0, -0.525731f, -0.850651f}, {0, 0.525731f, -0.850651f}, {0, 0.525731f, 0.850651f}};
constexpr uint8_t kIcosahedronIndices[60] = {1, 2, 6, 1, 7, 2, 3, 4, 5, 4, 3, 8, 6, 5, 11, 5, 6, 10, 9, 10,
                                             2, 10, 9, 3, 7, 8, 9, 8, 7, 0, 11, 0, 1, 0, 11, 4, 6, 2, 10, 1,
                                             6, 11, 3, 5, 10, 5, 4, 11, 2, 7, 9, 7, 1, 0, 3, 9, 8, 4, 8, 0};
// fn_2aa740's spot cap: directions 0x142ea0340 (along -D, T, B), 13 triangles 0x142884ae0 over the apex and the 8.
constexpr float kCapDirs[8][3] = {{0, -0.525731f, 0.850651f}, {0.850651f, 0, 0.525731f}, {0.850651f, 0, -0.525731f},
                                  {0.525731f, 0.850651f, 0}, {0.525731f, -0.850651f, 0}, {0, -0.525731f, -0.850651f},
                                  {0, 0.525731f, -0.850651f}, {0, 0.525731f, 0.850651f}};
constexpr uint8_t kCapIndices[39] = {2, 3, 4, 2, 5, 3, 0, 4, 7, 6, 7, 3, 7, 6, 0, 5, 0, 6, 0, 5,
                                     1, 8, 1, 2, 1, 8, 0, 4, 3, 7, 2, 4, 8, 3, 5, 6, 5, 2, 1};
constexpr uint16_t kFloatVerts = 0x8000;
// fn_1ef9c20's silhouettes 0x142945aa0, indexed by the eye's region against the box (x below 1, above 2, y 4 / 8,
// z 16 / 32): corner count, then the corners in order, corners numbered as its blends make them (x, y, z of min / max:
// 0 ---, 1 +--, 2 ++-, 3 -+-, 4 --+, 5 +-+, 6 +++, 7 -++).
constexpr uint8_t kSilhouettes[43][7] = {
    {0},                {4, 0, 4, 7, 3},    {4, 1, 2, 6, 5},    {0},                {4, 0, 1, 5, 4},    {6, 0, 1, 5, 4, 7, 3},
    {6, 0, 1, 2, 6, 5, 4}, {0},             {4, 2, 3, 7, 6},    {6, 4, 7, 6, 2, 3, 0}, {6, 2, 3, 7, 6, 5, 1}, {0},
    {0},                {0},                {0},                {0},                {4, 0, 3, 2, 1},    {6, 0, 4, 7, 3, 2, 1},
    {6, 0, 3, 2, 6, 5, 1}, {0},             {6, 0, 3, 2, 1, 5, 4}, {6, 2, 1, 5, 4, 7, 3}, {6, 0, 3, 2, 6, 5, 4}, {0},
    {6, 0, 3, 7, 6, 2, 1}, {6, 0, 4, 7, 6, 2, 1}, {6, 0, 3, 7, 6, 5, 1}, {0}, {0},              {0},
    {0},                {0},                {4, 4, 5, 6, 7},    {6, 4, 5, 6, 7, 3, 0}, {6, 1, 2, 6, 7, 4, 5}, {0},
    {6, 0, 1, 5, 6, 7, 4}, {6, 0, 1, 5, 6, 7, 3}, {6, 0, 1, 2, 6, 7, 4}, {0},  {6, 2, 3, 7, 4, 5, 6}, {6, 0, 4, 5, 6, 2, 3},
    {6, 1, 2, 3, 7, 4, 5}};
// fn_1f02460's box faces 0x14271cd60 over the same corners.
constexpr uint8_t kBoxFaces[6][4] = {{0, 1, 2, 3}, {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 0, 3, 7}, {7, 6, 5, 4}, {4, 5, 1, 0}};
// fn_1f037f0's edge sets 0x14271cdc0 per polygon size 3..8: the polygon points e0..e9; set k has the edges
// e[3k] -> e[3k+1] -> e[3k+2] -> e[3k+3].
constexpr uint8_t kEdgeSets[6][10] = {{0, 1, 2, 0, 1, 2, 0, 1, 2, 0}, {0, 1, 2, 3, 0, 1, 2, 3, 1, 0}, {0, 1, 2, 3, 4, 0, 1, 2, 3, 4},
                                      {0, 1, 2, 3, 4, 5, 0, 1, 2, 3}, {0, 1, 2, 3, 4, 5, 6, 0, 3, 4}, {0, 1, 2, 3, 4, 5, 0, 5, 6, 7}};
constexpr float kCellsX = Occlusion::kW / 2, kCellsY = Occlusion::kH / 2;
// fn_1f037f0's screen rect (context +0xc0) and nearest tested depth (+0xf0)
constexpr float kBoxRect[4] = {0, 0, kCellsX, kCellsY}, kBoxDepthMin = 0;
constexpr float kEntityBias = 0;  // fn_946680's depth bias, context +0x2aac

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 norm(Vec3 v) { return mul(v, 1.0f / std::sqrt(dot(v, v))); }

// fn_1efe870: centre x 0.25, heading cos / sin / 16384, half extents x 0.125 - 0.125; W = (cos, -sin) x half width,
// L = (sin, cos) x half length, A = W + L, B = W - L.
std::array<Vec3, 8> boxCorners(const fmt::BoxOccluder& b) {
    Vec3 c{b.centre[0] * 0.25f, b.centre[1] * 0.25f, b.centre[2] * 0.25f};
    float cs = b.cosZ / 16384.0f, sn = b.sinZ / 16384.0f;
    float hl = b.length * 0.125f - 0.125f, hw = b.width * 0.125f - 0.125f, hh = b.height * 0.125f - 0.125f;
    Vec3 w{cs * hw, -sn * hw, 0}, l{sn * hl, cs * hl, 0};
    Vec3 a = add(w, l), bb = sub(w, l), top = add(c, {0, 0, hh}), bot = sub(c, {0, 0, hh});
    return {add(top, bb), sub(top, a), add(top, a), sub(top, bb), add(bot, a), sub(bot, bb), add(bot, bb), sub(bot, a)};
}

}  // namespace

Occlusion::Occlusion(const Cache& c)
    : maps_(c.world.get<fmt::OccluderMap>("occludermaps")),
      boxes_(c.world.get<fmt::BoxOccluder>("boxoccluders")),
      models_(c.world.get<fmt::OccludeModel>("occludemodels")),
      data_(c.world.get<uint8_t>("occludedata")),
      samples_(kSW * kSH),
      pixels_(kW * kH) {
    for (const auto& m : models_)
        if (!(m.numTris & kFloatVerts) || m.numVertsInBytes % 12 || m.dataStart + m.dataSize > data_.size() ||
            m.numVertsInBytes + 3u * (m.numTris & 0x7fff) != m.dataSize)
            fatal("occludemodels: model with packed vertices or a data size that does not match its counts");
}

Occlusion::ScreenVert Occlusion::project(Vec3 p) const {
    Vec3 d = sub(p, view_.eye);
    float z = dot(d, view_.fwd);
    return {(dot(d, view_.right) / z * 0.5f + 0.5f) * kW, (0.5f - dot(d, view_.up) / z * 0.5f) * kH, 1.0f / z};
}

// fn_1f058b0: front faces have positive area in its orientation (negative here, y down; the outward faces of the
// box tables); a sample is inside when all three edge functions are strictly inside; the inverse depth is
// interpolated linearly in screen space. f(x, y, iz) for the samples at ((x + o) / n, (y + o) / n) in [0, w) x [0, h)
// until it returns true.
template <class F>
bool Occlusion::rasterize(ScreenVert a, ScreenVert b, ScreenVert c, int n, float o, int w, int h, F f) {
    float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (!(area < 0)) return false;
    auto lo = [&](float v0, float v1, float v2) { return static_cast<int>(std::floor(std::min({v0, v1, v2}) * n - o)); };
    auto hi = [&](float v0, float v1, float v2) { return static_cast<int>(std::ceil(std::max({v0, v1, v2}) * n - o)); };
    int x0 = std::max(0, lo(a.x, b.x, c.x)), x1 = std::min(w - 1, hi(a.x, b.x, c.x));
    int y0 = std::max(0, lo(a.y, b.y, c.y)), y1 = std::min(h - 1, hi(a.y, b.y, c.y));
    float inv = 1.0f / area;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = (x + o) / n, py = (y + o) / n;
            float e0 = (b.x - px) * (c.y - py) - (c.x - px) * (b.y - py);
            float e1 = (c.x - px) * (a.y - py) - (a.x - px) * (c.y - py);
            float e2 = (a.x - px) * (b.y - py) - (b.x - px) * (a.y - py);
            if (e0 < 0 && e1 < 0 && e2 < 0 && f(x, y, (e0 * a.iz + e1 * b.iz + e2 * c.iz) * inv)) return true;
        }
    return false;
}

void Occlusion::fill(ScreenVert a, ScreenVert b, ScreenVert c) {
    triangles++;
    rasterize(a, b, c, 2, 0.0f, kSW, kSH, [&](int x, int y, float iz) {
        float& s = samples_[y * kSW + x];
        s = std::max(s, iz);
        return false;
    });
}

// The near-plane crossing triangles are clipped to kRasterNear in view space (fn_1f05e60), the others projected as is.
void Occlusion::triangle(Vec3 a, Vec3 b, Vec3 c) {
    std::array<Vec3, 3> in{a, b, c};
    std::array<Vec3, 4> out;
    int n = 0;
    for (int i = 0; i < 3; i++) {
        Vec3 p = in[i], q = in[(i + 1) % 3];
        float dp = dot(sub(p, view_.eye), view_.fwd) - kRasterNear, dq = dot(sub(q, view_.eye), view_.fwd) - kRasterNear;
        if (dp >= 0) out[n++] = p;
        if ((dp >= 0) != (dq >= 0)) out[n++] = add(p, mul(sub(q, p), dp / (dp - dq)));
    }
    for (int i = 2; i < n; i++) fill(project(out[0]), project(out[i - 1]), project(out[i]));
}

void Occlusion::build(const Camera& cam) {
    Vec3 f = norm(sub(cam.target, cam.eye)), r = norm(cross(f, {0, 0, 1})), u = cross(r, f);
    float tv = std::tan(cam.vfovDeg * 0.5f * 3.14159265f / 180.0f), th = tv * static_cast<float>(cam.width) / cam.height;
    view_ = {cam.eye, mul(r, 1.0f / th), mul(u, 1.0f / tv), f};
    std::fill(samples_.begin(), samples_.end(), kClear);
    boxes = models = triangles = 0;
    auto inside = [&](const fmt::OccluderMap& m) {
        return cam.eye.x >= m.streamMin[0] && cam.eye.x <= m.streamMax[0] && cam.eye.y >= m.streamMin[1] && cam.eye.y <= m.streamMax[1] &&
               cam.eye.z >= m.streamMin[2] && cam.eye.z <= m.streamMax[2];
    };
    // true when every point is behind the raster's near plane or past one screen edge, where its triangles cover no
    // sample; tested at half the near distance and 5 % outside the screen, so rounding in triangle()'s clip and
    // project() cannot bring a sample in
    auto offView = [&](auto&& point, uint32_t n) {
        uint32_t all = 31;
        for (uint32_t k = 0; k < n && all; k++) {
            Vec3 d = sub(point(k), cam.eye);
            float z = dot(d, view_.fwd), x = dot(d, view_.right), y = dot(d, view_.up);
            all &= (z < 0.5f * kRasterNear) | (x + 1.05f * z < 0) << 1 | (x - 1.05f * z > 0) << 2 | (y + 1.05f * z < 0) << 3 |
                   (y - 1.05f * z > 0) << 4;
        }
        return all != 0;
    };
    for (const auto& m : maps_) {
        if (!inside(m)) continue;
        for (uint32_t i = 0; i < m.boxCount; i++) {
            auto v = boxCorners(boxes_[m.boxStart + i]);
            if (offView([&](uint32_t k) { return v[k]; }, 8)) continue;
            for (int t = 0; t < 36; t += 3) triangle(v[kBoxIndices[t]], v[kBoxIndices[t + 1]], v[kBoxIndices[t + 2]]);
            boxes++;
        }
        for (uint32_t i = 0; i < m.modelCount; i++) {
            const auto& om = models_[m.modelStart + i];
            if (om.flags & 1) continue;
            const uint8_t* d = data_.data() + om.dataStart;
            const uint8_t* idx = d + om.numVertsInBytes;
            auto vert = [&](uint32_t k) {
                Vec3 v;
                std::memcpy(&v, d + 12 * k, 12);
                return v;
            };
            if (offView(vert, om.numVertsInBytes / 12)) continue;
            for (uint32_t t = 0; t < (om.numTris & 0x7fffu); t++) triangle(vert(idx[3 * t]), vert(idx[3 * t + 1]), vert(idx[3 * t + 2]));
            models++;
        }
    }
    for (int y = 0; y < kH; y++)
        for (int x = 0; x < kW; x++) {
            const float* s = &samples_[2 * y * kSW + 2 * x];
            pixels_[y * kW + x] = std::min({s[0], s[1], s[kSW], s[kSW + 1]});
        }
}

// fn_1f02010 keeps the triangles of the opposite winding to fn_1f058b0's unless its swap argument is set (the box
// test sets it, the light hulls do not).
bool Occlusion::hull(std::span<const Vec3> v, std::span<const uint8_t> tris, bool swap) const {
    std::array<ScreenVert, 12> s;
    for (size_t i = 0; i < v.size(); i++) {
        if (dot(sub(v[i], view_.eye), view_.fwd) <= kTestNear) return true;
        s[i] = project(v[i]);
    }
    // the interpolated inverse depth, at most the triangle's nearest vertex
    for (size_t t = 0; t < tris.size(); t += 3) {
        ScreenVert a = s[tris[t]], b = s[tris[t + (swap ? 1 : 2)]], c = s[tris[t + (swap ? 2 : 1)]];
        float near = std::max({a.iz, b.iz, c.iz});
        if (rasterize(a, b, c, 1, 0.5f, kW, kH, [&](int x, int y, float iz) { return pixels_[y * kW + x] < std::min(near, iz); }))
            return true;
    }
    return false;
}

bool Occlusion::box(Vec3 mn, Vec3 mx) const {
    std::array<Vec3, 8> v;
    for (int i = 0; i < 8; i++) v[i] = {i & 1 ? mx.x : mn.x, i & 2 ? mx.y : mn.y, i & 4 ? mx.z : mn.z};
    return hull(v, kAabbIndices, true);
}

// Clip space of the 64 x 36 cell grid: x / w and y / w in cells (y down), z the depth (behind at z <= 0).
Occlusion::ClipVert Occlusion::clip(Vec3 p) const {
    Vec3 d = sub(p, view_.eye);
    float w = dot(d, view_.fwd);
    return {(dot(d, view_.right) * 0.5f + 0.5f * w) * kCellsX, (0.5f * w - dot(d, view_.up) * 0.5f) * kCellsY, w, w};
}

namespace {

// fn_1f02460's outcodes: x <= 0 1, x >= 64 w 2, y <= 0 4, y >= 36 w 8, z <= 0 16.
uint32_t outcode(const Occlusion::ClipVert& v) {
    return (v.x <= 0) | (v.x >= kCellsX * v.w) << 1 | (v.y <= 0) << 2 | (v.y >= kCellsY * v.w) << 3 | (v.z <= 0) << 4;
}

// fn_1f02460's polygon clip against f >= 0, at most 10 points.
template <class F>
int clipPolygon(const Occlusion::ClipVert* in, int n, Occlusion::ClipVert* out, F f) {
    int m = 0;
    Occlusion::ClipVert p = in[n - 1];
    float fp = f(p);
    for (int i = 0; i < n; i++) {
        Occlusion::ClipVert c = in[i];
        float fc = f(c);
        if (m < 10 && (fp >= 0) != (fc >= 0)) {
            float r = 1.0f / (fc - fp);
            out[m++] = {(p.x * fc - fp * c.x) * r, (p.y * fc - fp * c.y) * r, (p.z * fc - fp * c.z) * r, (p.w * fc - fp * c.w) * r};
        }
        if (fc >= 0 && m < 10) out[m++] = c;
        p = c;
        fp = fc;
    }
    return m;
}

}  // namespace

float Occlusion::cell(int x, int y, int lane) const {
    int i = y * static_cast<int>(kCellsX) + x;
    if (i >= kCellsX * kCellsY) return kClear;
    int px = (i % static_cast<int>(kCellsX)) * 2 + (lane & 1), py = (i / static_cast<int>(kCellsX)) * 2 + (lane >> 1);
    return pixels_[py * kW + px];
}

bool Occlusion::aabb(Vec3 mn, Vec3 mx, float bias) const {
    mx = {std::max(mx.x, mn.x + 0.001f), std::max(mx.y, mn.y + 0.001f), std::max(mx.z, mn.z + 0.001f)};
    Vec3 e = view_.eye;
    uint32_t region = (e.x < mn.x) | (e.x > mx.x) << 1 | (e.y < mn.y) << 2 | (e.y > mx.y) << 3 | (e.z < mn.z) << 4 | (e.z > mx.z) << 5;
    const uint8_t* sil = kSilhouettes[region];
    if (sil[0] == 0) return true;

    // fn_1f02460: the corners, their screen bounds and the nearest one
    std::array<ClipVert, 8> c;
    std::array<uint32_t, 8> code;
    float bmin[2] = {FLT_MAX, FLT_MAX}, bmax[2] = {-FLT_MAX, -FLT_MAX}, depth = FLT_MAX;
    bool nearOff = false;
    auto extend = [&](const ClipVert& v) {
        float iw = 1.0f / std::abs(v.w);
        bmin[0] = std::min(bmin[0], v.x * iw), bmin[1] = std::min(bmin[1], v.y * iw);
        bmax[0] = std::max(bmax[0], v.x * iw), bmax[1] = std::max(bmax[1], v.y * iw);
    };
    for (int i = 0; i < 8; i++) {
        c[i] = clip({((i + 1) >> 1) & 1 ? mx.x : mn.x, (i >> 1) & 1 ? mx.y : mn.y, i >> 2 ? mx.z : mn.z});
        code[i] = outcode(c[i]);
        extend(c[i]);
        if (c[i].z < depth || (c[i].z == depth && nearOff)) nearOff = (code[i] & 0xf) != 0, depth = c[i].z;
    }
    int n = sil[0];
    uint32_t allBehind = 0x10, anyBehind = 0, allOut = 0xf;
    std::array<ClipVert, 10> poly;
    for (int i = 0; i < n; i++) {
        poly[i] = c[sil[1 + i]];
        allBehind &= code[sil[1 + i]], anyBehind |= code[sil[1 + i]] & 0x10, allOut &= code[sil[1 + i]];
    }
    if (allBehind) return true;
    if (allOut) return false;
    if (anyBehind) {
        std::array<ClipVert, 10> in = poly;
        n = clipPolygon(in.data(), n, poly.data(), [](const ClipVert& v) { return v.z - 0.001f; });
        if (n <= 2) return true;
    }
    std::array<float, 20> pts;
    for (int i = 0; i < n; i++) pts[2 * i] = poly[i].x / poly[i].w, pts[2 * i + 1] = poly[i].y / poly[i].w;
    if (nearOff) {
        // the nearest corner is off screen: the front faces clipped to the screen give the bounds and the depth
        bmin[0] = bmin[1] = depth = FLT_MAX, bmax[0] = bmax[1] = -FLT_MAX;
        bool front = false;
        for (const auto& f : kBoxFaces) {
            const ClipVert &a = c[f[0]], &b = c[f[1]], &d = c[f[2]];
            float det = a.x * (b.y * d.w - d.y * b.w) - a.y * (b.x * d.w - d.x * b.w) + a.w * (b.x * d.y - d.x * b.y);
            if (!(det > 0)) continue;
            front = true;
            uint32_t all = 0xf, any = 0;
            for (uint8_t k : f) all &= code[k], any |= code[k];
            if (all & 0xf) continue;
            std::array<ClipVert, 10> q, r;
            for (int k = 0; k < 4; k++) q[k] = c[f[k]];
            int m = 4;
            if (any & 0xf) {
                m = clipPolygon(q.data(), m, r.data(), [](const ClipVert& v) { return v.x; });
                if (m > 2) m = clipPolygon(r.data(), m, q.data(), [](const ClipVert& v) { return kCellsX * v.w - v.x; });
                if (m > 2) m = clipPolygon(q.data(), m, r.data(), [](const ClipVert& v) { return kCellsY * v.w - v.y; });
                if (m > 2) m = clipPolygon(r.data(), m, q.data(), [](const ClipVert& v) { return v.y; });
                if (m <= 2) continue;
            }
            for (int k = 0; k < m; k++) extend(q[k]), depth = std::min(depth, q[k].z);
        }
        if (!front) return true;
    }

    // fn_1f037f0
    float cmin[2] = {std::clamp(bmin[0], 0.0f, kCellsX), std::clamp(bmin[1], 0.0f, kCellsY)};
    float cmax[2] = {std::clamp(bmax[0], 0.0f, kCellsX), std::clamp(bmax[1], 0.0f, kCellsY)};
    if (cmin[0] < kBoxRect[0] || kBoxRect[2] < cmax[0] || cmin[1] < kBoxRect[1] || kBoxRect[3] < cmax[1]) return true;
    if (!(kBoxDepthMin <= depth)) return true;
    float limit = 1.0f / std::max(depth - bias, FLT_MIN);
    float s = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        s += (pts[2 * i] - pts[2 * j]) * (pts[2 * i + 1] + pts[2 * j + 1]);
    }
    float area = s * -0.5f, w = bmax[0] - bmin[0], h = bmax[1] - bmin[1];
    constexpr float kOx[4] = {0, 0.5f, 0, 0.5f}, kOy[4] = {0, 0, 0.5f, 0.5f};
    if (w * h - area >= 3.0f && area >= 4.0f && w >= 1.0f && h >= 1.0f) {
        // fn_1f04430 / fn_1f04b60: a sample counts when every edge of the sets has it strictly inside, its square
        // (+0.25) is in the half-cell bounds and the buffer there is farther than the box
        const uint8_t* es = kEdgeSets[std::min(n, 8) - 3];
        int sets = n < 7 ? 2 : 3;
        float edge[9][3];
        for (int k = 0; k < 3 * sets; k++) {
            int a = es[k], b = es[k + 1];
            float dx = pts[2 * a] - pts[2 * b], dy = pts[2 * a + 1] - pts[2 * b + 1];
            float off = (dx < 0 ? 0.5f * dx : 0.0f) + (dy <= 0 ? 0.5f * dy : 0.0f);
            edge[k][0] = dx, edge[k][1] = dy, edge[k][2] = pts[2 * a] * dy - pts[2 * a + 1] * dx - off;
        }
        int x0 = static_cast<int>(std::clamp(std::floor(bmin[0]), 0.0f, kCellsX)), x1 = static_cast<int>(std::clamp(std::ceil(bmax[0]), 0.0f, kCellsX));
        int y0 = static_cast<int>(std::clamp(std::floor(bmin[1]), 0.0f, kCellsY)), y1 = static_cast<int>(std::clamp(std::ceil(bmax[1]), 0.0f, kCellsY));
        float sx0 = static_cast<int>(2 * bmin[0]) * 0.5f, sx1 = std::ceil(2 * bmax[0]) * 0.5f;
        float sy0 = static_cast<int>(2 * bmin[1]) * 0.5f, sy1 = std::ceil(2 * bmax[1]) * 0.5f;
        float cx = (sx0 + sx1) * 0.5f, cy = (sy0 + sy1) * 0.5f, hw = (sx1 - sx0) * 0.5f, hh = (sy1 - sy0) * 0.5f;
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
                for (int l = 0; l < 4; l++) {
                    float px = x + kOx[l], py = y + kOy[l];
                    if (!(std::abs(px + 0.25f - cx) <= hw) || !(std::abs(py + 0.25f - cy) <= hh) || !(cell(x, y, l) < limit)) continue;
                    bool inside = true;
                    for (int k = 0; k < 3 * sets && inside; k++) inside = -edge[k][1] * px + edge[k][0] * py + edge[k][2] > 0;
                    if (inside) return true;
                }
        return false;
    }
    // the cells of the bounds two by two; the second row of each pair keeps a sample whose x is exactly the centre
    int x0 = static_cast<int>(std::clamp(2.0f * static_cast<int>(bmin[0] * 0.5f), 0.0f, kCellsX));
    int x1 = static_cast<int>(std::clamp(std::ceil(bmax[0]), 0.0f, kCellsX));
    int y0 = static_cast<int>(std::clamp(2.0f * static_cast<int>(bmin[1] * 0.5f), 0.0f, kCellsY));
    int y1 = static_cast<int>(std::clamp(std::ceil(bmax[1]), 0.0f, kCellsY));
    if (!(y0 < y1)) return false;
    float sx0 = static_cast<int>(2 * cmin[0] - 0.25f) * 0.5f, sx1 = std::ceil(2 * cmax[0] + 0.25f) * 0.5f;
    float sy0 = static_cast<int>(2 * cmin[1] - 0.25f) * 0.5f, sy1 = std::ceil(2 * cmax[1] + 0.25f) * 0.5f;
    float cx = (sx0 + sx1) * 0.5f, cy = (sy0 + sy1) * 0.5f, hw = (sx1 - sx0) * 0.5f, hh = (sy1 - sy0) * 0.5f;
    for (int j = 0; j < y1 - y0; j += 2)
        for (int i = 0; i < x1 - x0; i += 2)
            for (int b = 0; b < 2; b++)
                for (int a = 0; a < 2; a++)
                    for (int l = 0; l < 4; l++) {
                        int x = x0 + i + a, y = y0 + j + b;
                        float dx = x + kOx[l] - cx, dy = y + kOy[l] - cy;
                        bool in = b == 0 ? std::abs(dy) <= hh && std::abs(dx) <= hw : std::abs(dx) <= (std::abs(dy) <= hh ? hw : 0.0f);
                        if (in && cell(x, y, l) < limit) return true;
                    }
    return false;
}

bool Occlusion::entity(const Mat34& m, const fmt::Archetype& a) const {
    Vec3 mn{FLT_MAX, FLT_MAX, FLT_MAX}, mx{-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (int i = 0; i < 8; i++) {
        Vec3 p = m.apply({i & 1 ? a.bbMax[0] : a.bbMin[0], i & 2 ? a.bbMax[1] : a.bbMin[1], i & 4 ? a.bbMax[2] : a.bbMin[2]});
        mn = {std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z)};
        mx = {std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z)};
    }
    return aabb(mn, mx, kEntityBias);
}

bool Occlusion::light(uint8_t type, Vec3 pos, Vec3 dir, float radius, float cosOuter, float extent) const {
    constexpr uint8_t kSpot = 2, kCapsule = 4;
    if (type == kCapsule && extent > 0) {
        Vec3 h = mul(dir, extent * 0.5f), a = sub(pos, h), b = add(pos, h);
        return box({std::min(a.x, b.x) - radius, std::min(a.y, b.y) - radius, std::min(a.z, b.z) - radius},
                   {std::max(a.x, b.x) + radius, std::max(a.y, b.y) + radius, std::max(a.z, b.z) + radius});
    }
    if (type == kSpot && cosOuter >= 0.01f) {
        if (dot(dir, dir) < 0.0001f) return false;
        // fn_2aa740 over the basis fn_2c0c20 builds: D = -dir, T = norm(a x D) with a = x if |D.y| > 0.95 else y,
        // B = D x T; the apex, then pos - c4 D + c0 (t0 (-D) + t1 T + t2 B) for the 8 cap directions, c0 = radius x
        // sin outer (CLightSource +0xc0), c4 = radius x cos outer (+0xc4).
        Vec3 d = mul(norm(dir), -1.0f);
        Vec3 t = norm(cross(std::abs(d.y) > 0.95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, d)), bt = cross(d, t);
        float c0 = radius * std::sqrt(std::max(0.0f, 1.0f - cosOuter * cosOuter)), c4 = radius * cosOuter;
        std::array<Vec3, 9> v;
        v[0] = pos;
        Vec3 base = sub(pos, mul(d, c4));
        for (int i = 0; i < 8; i++)
            v[1 + i] = add(base, mul(add(add(mul(d, -kCapDirs[i][0]), mul(t, kCapDirs[i][1])), mul(bt, kCapDirs[i][2])), c0));
        return hull(v, kCapIndices, false);
    }
    std::array<Vec3, 12> v;
    for (int i = 0; i < 12; i++) v[i] = add(pos, mul(Vec3{kIcosahedron[i][0], kIcosahedron[i][1], kIcosahedron[i][2]}, radius));
    return hull(v, kIcosahedronIndices, false);
}

}  // namespace tse
