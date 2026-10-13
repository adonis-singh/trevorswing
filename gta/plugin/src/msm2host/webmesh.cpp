#include "webmesh.h"

#include <algorithm>
#include <set>
#include <cmath>
#include <cstring>
#include <span>
#include <utility>

#include "drawbudget.h"
#include "msm2/webmesh_tube.h"

namespace msm2host {

namespace wl = msm2::webline;

namespace {

struct Vert {
    GVec p, n;
};

// The 16-byte MSM2 vertex (webmesh_tube.h): i16 x, y, z at +0; the normal's 10-bit hemisphere code at +8 (x bits 0-9,
// y 10-19, z sign bit 31), decoded as web.vert does; xf: the knot's transform (rows, translation in row 3).
Vert decode(const uint8_t* v, Vec3 center, float scale, const Mat4* xf) {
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

// Triangles of an indexed mesh, each wound to face the way its vertex normals point.
uint32_t mesh(const uint8_t* verts, const uint16_t* idx, size_t n, Vec3 center, float scale, const Mat4* xf, float dissolve,
              std::vector<WebTri>& out) {
    for (size_t i = 0; i + 2 < n; i += 3) {
        Vert a = decode(verts + 16 * size_t(idx[i]), center, scale, xf);
        Vert b = decode(verts + 16 * size_t(idx[i + 1]), center, scale, xf);
        Vert c = decode(verts + 16 * size_t(idx[i + 2]), center, scale, xf);
        const GVec fn = cross(sub(b.p, a.p), sub(c.p, a.p));
        if (dot(fn, {a.n.x + b.n.x + c.n.x, a.n.y + b.n.y + c.n.y, a.n.z + b.n.z + c.n.z}) < 0) std::swap(b, c);
        out.push_back({a.p, b.p, c.p, dissolve});
    }
    return uint32_t(n / 3);
}

// The cone model skinned on the instance's joints: skin matrix = inverse bind x joint (model space) x model frame
// (msm2SkinMatrices); each vertex blends its joints' matrices by the mesh's skin batches (one u32 per 32 vertices:
// offset, wide flag bit 20, influences - 1 at bits 21-24, base joint high bits; then per vertex {joint, weight/256},
// the joint a running sum of deltas), as MSM2's skinning compute program #770 reads them.
// meshes: the model's meshes to build (null: all of them).
uint32_t skinned(const msm2::assets::Model& model, const std::vector<size_t>* meshes, const Mat4& frame, std::span<const Mat4> joints, float dissolve,
                 std::vector<WebTri>& out) {
    std::vector<Mat4> skin(model.joints.size());
    for (size_t i = 0; i < skin.size(); i++) {
        Mat4 inverse;
        std::memcpy(&inverse, model.joints[i].inverseBind.data(), sizeof inverse);
        skin[i] = msm2::Mul(msm2::Mul(inverse, joints[i]), frame);
    }
    uint32_t n = 0;
    std::vector<Vert> v;
    for (size_t index = 0; index < model.meshes.size(); ++index) {
        if (meshes && std::find(meshes->begin(), meshes->end(), index) == meshes->end()) continue;
        const msm2::assets::ModelMesh& me = model.meshes[index];
        const uint32_t count = uint32_t(me.verts.size() / 16);
        v.resize(count);
        const auto* bytes = reinterpret_cast<const uint8_t*>(me.skin.data());
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t cw = me.skin.at(i / 32), k = ((cw >> 21) & 15) + 1, lane = i % 32;
            const uint8_t* data = bytes + 4 * ((cw & 0xfffff) + me.skinClusters);
            const bool wide = cw & (1u << 20);
            uint32_t j = (cw >> 17) & 0xf00;
            Mat4 M{};
            for (uint32_t w = 0; w < k; w++) {
                const uint32_t at = k == 1 ? lane * (wide ? 2 : 1) : (lane * k + w) * (wide ? 3 : 2);
                const float wt = k == 1 ? 1.0f : float(data[at + (wide ? 2 : 1)]) / 256.0f;
                j = wide ? uint32_t(data[at]) | uint32_t(data[at + 1]) << 8 : k == 1 ? (data[at] | j) : j + data[at];
                const Mat4& s = skin.at(j);
                for (int r = 0; r < 4; r++)
                    M.r[r] = {M.r[r].x + s.r[r].x * wt, M.r[r].y + s.r[r].y * wt, M.r[r].z + s.r[r].z * wt, 0};
            }
            v[i] = decode(me.verts.data() + 16 * size_t(i), {0, 0, 0}, me.positionScale, &M);
        }
        for (size_t i = 0; i + 2 < me.idx.size(); i += 3) {
            Vert a = v[me.idx[i]], b = v[me.idx[i + 1]], cc = v[me.idx[i + 2]];
            const GVec fn = cross(sub(b.p, a.p), sub(cc.p, a.p));
            if (dot(fn, {a.n.x + b.n.x + cc.n.x, a.n.y + b.n.y + cc.n.y, a.n.z + b.n.z + cc.n.z}) < 0) std::swap(b, cc);
            out.push_back({a.p, b.p, cc.p, dissolve});
        }
        n += uint32_t(me.idx.size() / 3);
    }
    return n;
}

// The posed cone's bounds (0x2cf6450 publishes them from the pose): a sphere at the frame's origin over the model's
// bounds sphere and every joint, against the view's planes (0x2c6e280), as MSM2's renderer culls the instance.
bool coneInView(const msm2::assets::Model& model, const WebRopes::Cone& c, const WebView& view) {
    const Vec3 o{c.frame.r[3].x, c.frame.r[3].y, c.frame.r[3].z};
    const auto& b = model.boundsSphere;
    float radius = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]) + b[3];
    for (const Mat4& j : c.joints) {
        const Mat4 w = msm2::Mul(j, c.frame);
        const Vec3 d{w.r[3].x - o.x, w.r[3].y - o.y, w.r[3].z - o.z};
        radius = std::fmax(radius, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) + b[3]);
    }
    return msm2::SplineSphereInFrustum(view.planes, o, radius);
}

std::array<float, 4> plane(Vec3 n, Vec3 at) { return {n.x, n.y, n.z, -(n.x * at.x + n.y * at.y + n.z * at.z)}; }

}  // namespace

WebView MakeWebView(const Mat4& camera, float fovDeg, float aspect) {
    auto row = [&](int i) { return Vec3{camera.r[i].x, camera.r[i].y, camera.r[i].z}; };
    auto unit = [](Vec3 v) {
        const float k = 1.0f / std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        return Vec3{v.x * k, v.y * k, v.z * k};
    };
    const Vec3 e = row(3), f = unit(row(2)), u = unit(row(1)), x = unit(row(0));
    const float hv = 0.5f * fovDeg * kDeg, hh = std::atan(std::tan(hv) * aspect);
    auto mix = [](Vec3 a, float s, Vec3 b, float t) { return Vec3{a.x * s + b.x * t, a.y * s + b.y * t, a.z * s + b.z * t}; };
    // Near / far as GTA's scripted camera (0.15 m, 10 km); sides through the eye.
    return {e,
            {plane(f, mix(e, 1, f, 0.15f)), plane(mix(f, -1, {0, 0, 0}, 0), mix(e, 1, f, 10000.0f)),
             plane(mix(f, std::sin(hh), x, std::cos(hh)), e), plane(mix(f, std::sin(hh), x, -std::cos(hh)), e),
             plane(mix(f, std::sin(hv), u, std::cos(hv)), e), plane(mix(f, std::sin(hv), u, -std::cos(hv)), e)}};
}

void CapTextured(const std::vector<WebTri>& tris, const std::vector<uint32_t>& drawn, bool textureLoaded, uint32_t room, std::vector<uint32_t>& out) {
    out.clear();
    uint32_t seen = 0;
    for (uint32_t i : drawn) seen += tris[i].textured;
    const uint32_t every = textureLoaded ? ThinEvery(seen, room) : 0;
    uint32_t nth = 0;
    for (uint32_t i : drawn) {
        if (tris[i].textured && (every == 0 || nth++ % every != 0)) continue;
        out.push_back(i);
    }
}

void SelectWebTris(const std::vector<WebTri>& tris, std::vector<WebPart> parts, GVec eye, uint32_t budget,
                   std::vector<WebLineBuilt>& lines, std::vector<uint32_t>& out) {
    out.clear();
    for (WebLineBuilt& l : lines) l.drawnTris = 0;
    std::stable_sort(parts.begin(), parts.end(), [](const WebPart& a, const WebPart& b) { return a.dist2 < b.dist2; });
    const auto facing = [&](const WebPart& p, std::vector<uint32_t>& to) {
        for (uint32_t i = p.first; i < p.first + p.count; i++) {
            const WebTri& t = tris[i];
            if (dot(cross(sub(t.b, t.a), sub(t.c, t.a)), sub(eye, t.a)) > 0) to.push_back(i);
        }
    };
    // The ropes' and strands' parts, whole, nearest first.
    struct Sheet {
        const WebPart* part;
        std::vector<uint32_t> face;
    };
    std::vector<Sheet> sheets;
    bool full = false;
    for (const WebPart& p : parts) {
        if (lines.at(p.line).kind == kSheetKind) {
            sheets.push_back({&p, {}});
            facing(p, sheets.back().face);
            continue;
        }
        if (full) continue;
        const size_t at = out.size();
        facing(p, out);
        if (out.size() > budget) {
            out.resize(at);
            full = true;
            continue;
        }
        lines.at(p.line).drawnTris += uint32_t(out.size() - at);
    }
    // The sheets share what is left: the smallest first, whole while it fits an equal share; then every one left is thinned to its share.
    std::vector<uint32_t> every(sheets.size(), 1);
    std::vector<size_t> bySize(sheets.size());
    for (size_t i = 0; i < bySize.size(); ++i) bySize[i] = i;
    std::stable_sort(bySize.begin(), bySize.end(), [&](size_t a, size_t b) { return sheets[a].face.size() < sheets[b].face.size(); });
    size_t left = budget - out.size();
    for (size_t k = 0; k < bySize.size(); ++k) {
        const size_t share = left / (bySize.size() - k), need = sheets[bySize[k]].face.size();
        if (need <= share) {
            left -= need;
            continue;
        }
        for (size_t rest = k; rest < bySize.size(); ++rest) {
            const size_t n = sheets[bySize[rest]].face.size();
            every[bySize[rest]] = share ? uint32_t((n + share - 1) / share) : 0;
        }
        break;
    }
    for (size_t i = 0; i < sheets.size(); ++i) {
        if (every[i] == 0) continue;
        const size_t at = out.size();
        for (size_t j = 0; j < sheets[i].face.size(); j += every[i]) out.push_back(sheets[i].face[j]);
        lines.at(sheets[i].part->line).drawnTris += uint32_t(out.size() - at);
    }
}

WebLineBuilt WebMesh::build(const wl::Rope& r, uint32_t seed, const WebView& view, const WebRopes::Cone* cone,
                            uint32_t index, std::vector<WebTri>& tris, std::vector<WebPart>& parts) const {
    const auto& cfg = *reinterpret_cast<const wl::RopeConfig*>(r.cfg);
    const float dissolve = (r.flags & 2) ? msm2::Sat(r.released / cfg.release_time) : 0.0f;
    const uint32_t n = uint32_t(r.count) < 128u ? uint32_t(r.count) : 128u;
    WebLineBuilt line{r.index, r.kind, r.slot, r.flags, n, toGta(r.pts[0]), toGta(r.pts[n - 1]), r.width, dissolve, 0, 0, 0, 0, 0};
    auto dist2 = [&](float x, float y, float z) {
        return (x - view.eye.x) * (x - view.eye.x) + (y - view.eye.y) * (y - view.eye.y) + (z - view.eye.z) * (z - view.eye.z);
    };
    const bool linear = r.fixed_count != 0;
    const msm2::SplineTube t = msm2::BuildRopeTube(r.pts, n, r.width, r.f870, linear);
    if (t.rings == 0) return line;
    parts.push_back({index, uint32_t(tris.size()), 0, -1.0f});
    line.tubeTris = parts.back().count = mesh(t.verts.data(), t.idx.data(), t.idx.size(), t.center, t.scale, nullptr, dissolve, tris);
    if (cone && r.splat_state >= 3 && coneInView(look_.cone, *cone, view)) {
        const Vec3 o{cone->frame.r[3].x, cone->frame.r[3].y, cone->frame.r[3].z};
        parts.push_back({index, uint32_t(tris.size()), 0, dist2(o.x, o.y, o.z)});
        line.coneTris = parts.back().count = skinned(look_.cone, nullptr, cone->frame, cone->joints, dissolve, tris);
    }
    if (r.f8a0 == 0) return line;
    if (r.f8a0 != look_.knotModels.size()) throw std::logic_error("web mesh: rope knot count is not the loaded list's");

    msm2::RopeKnots k;
    static_assert(sizeof k.flags + 9 * sizeof(float) == offsetof(msm2::RopeKnots, models));
    k.flags = uint32_t(r.f878);
    std::memcpy(&k.minInterval, r.copied, sizeof r.copied);
    const msm2::RopeKnots list = look_.knots();
    k.models = list.models;
    k.weights = list.weights;
    k.scales = list.scales;
    std::vector<std::array<float, 4>> spheres;
    for (const msm2::assets::Model& m : look_.knotModels) spheres.push_back(m.boundsSphere);
    const msm2::RopeKnotView kv{spheres, view.planes};
    for (const msm2::RopeKnot& knot : msm2::BuildRopeKnots(r.pts, n, linear, k, seed, view.eye, &kv)) {
        ++line.knots;
        const msm2::Vec4& o = knot.transform.r[3];
        parts.push_back({index, uint32_t(tris.size()), 0, dist2(o.x, o.y, o.z)});
        for (const msm2::assets::ModelMesh& m : look_.knotModels[knot.model].meshes)
            parts.back().count += mesh(m.verts.data(), m.idx.data(), m.idx.size(), {0, 0, 0}, m.positionScale,
                                       &knot.transform, dissolve, tris);
        line.knotTris += parts.back().count;
    }
    return line;
}

WebLineBuilt WebMesh::buildStrand(const CineWebStrand& s, uint32_t index, const WebView& view, std::vector<WebTri>& tris, std::vector<WebPart>& parts) const {
    WebLineBuilt line{uint16_t(index), -1, 0, 1, uint32_t(s.points.size()), toGta(s.points.front()), toGta(s.points.back()), s.radius, 0.0f, 0, 0, 0, 0, 0};
    const Vec3 a = s.points.front();
    const float dx = a.x - view.eye.x, dy = a.y - view.eye.y, dz = a.z - view.eye.z;
    parts.push_back({index, uint32_t(tris.size()), 0, dx * dx + dy * dy + dz * dz});
    line.tubeTris = parts.back().count = skinned(*s.model, s.meshes, s.frame, s.joints, 0.0f, tris);
    return line;
}

const WebMesh::Coarse& WebMesh::coarse(const msm2::assets::ModelMesh& me) const {
    const auto found = coarse_.find(&me);
    if (found != coarse_.end()) return found->second;
    Coarse out;
    const uint32_t count = uint32_t(me.verts.size() / 16);
    std::vector<GVec> bind(count);
    std::vector<std::array<float, 2>> uvs(count);
    std::map<std::array<int, 5>, uint32_t> cluster;
    std::vector<uint32_t> of(count);
    std::vector<GVec> sum;
    std::vector<uint32_t> members;
    for (uint32_t i = 0; i < count; ++i) {
        bind[i] = decode(me.verts.data() + 16 * size_t(i), {0, 0, 0}, me.positionScale, nullptr).p;
        int16_t uv[2];
        std::memcpy(uv, me.verts.data() + 16 * size_t(i) + 12, 4);
        uvs[i] = {float(uv[0]) / 16384.0f, float(uv[1]) / 16384.0f};
        const std::array<int, 5> key{int(std::floor(bind[i].x / kShellCell)), int(std::floor(bind[i].y / kShellCell)), int(std::floor(bind[i].z / kShellCell)),
                                     int(std::floor(uvs[i][0] / kShellUvCell)), int(std::floor(uvs[i][1] / kShellUvCell))};
        const auto [it, fresh] = cluster.try_emplace(key, uint32_t(sum.size()));
        if (fresh) sum.push_back({}), members.push_back(0);
        of[i] = it->second;
        GVec& c = sum[it->second];
        c = {c.x + bind[i].x, c.y + bind[i].y, c.z + bind[i].z};
        ++members[it->second];
    }
    // The representative of a cluster: the member nearest its centroid.
    out.rep.assign(sum.size(), 0);
    std::vector<float> best(sum.size(), 1e30f);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t k = of[i];
        const float n = float(members[k]);
        const GVec d = sub(bind[i], {sum[k].x / n, sum[k].y / n, sum[k].z / n});
        if (const float d2 = dot(d, d); d2 < best[k]) best[k] = d2, out.rep[k] = i;
    }
    std::set<std::array<uint32_t, 3>> seen;
    for (size_t i = 0; i + 2 < me.idx.size(); i += 3) {
        std::array<uint32_t, 3> t{of[me.idx[i]], of[me.idx[i + 1]], of[me.idx[i + 2]]};
        if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) continue;
        std::array<uint32_t, 3> sorted = t;
        std::sort(sorted.begin(), sorted.end());
        if (seen.insert(sorted).second) out.tris.push_back(t);
    }
    return coarse_.emplace(&me, std::move(out)).first->second;
}

WebLineBuilt WebMesh::buildBlanket(const WebBlanketSheet& s, uint32_t index, const WebView& view, std::vector<WebTri>& tris, std::vector<WebPart>& parts) const {
    const msm2::assets::Model& model = *s.model;
    struct Point {
        GVec p, n;
        float u, v;
    };
    const Mat4& first = s.joints.at(1 % s.joints.size());
    const Mat4& last = s.joints.back();
    WebLineBuilt line{uint16_t(index), kSheetKind, 0, 1, uint32_t(s.joints.size()), toGta({first.r[3].x, first.r[3].y, first.r[3].z}), toGta({last.r[3].x, last.r[3].y, last.r[3].z}), 0.0f, s.dissolve, 0, 0, 0, 0, 0};
    const float dx = first.r[3].x - view.eye.x, dy = first.r[3].y - view.eye.y, dz = first.r[3].z - view.eye.z;
    parts.push_back({index, uint32_t(tris.size()), 0, dx * dx + dy * dy + dz * dz});
    std::vector<Mat4> skin(model.joints.size());
    for (size_t i = 0; i < skin.size(); i++) {
        Mat4 inverse;
        std::memcpy(&inverse, model.joints[i].inverseBind.data(), sizeof inverse);
        skin[i] = msm2::Mul(inverse, s.joints[i]);
    }
    const GVec eye = toGta(view.eye);
    std::vector<Point> v;
    uint32_t sequence = 0;
    const GVec centre = toGta(s.centre);
    for (const msm2::assets::ModelMesh& me : model.meshes) {
        const uint32_t count = uint32_t(me.verts.size() / 16);
        v.resize(count);
        const auto* bytes = reinterpret_cast<const uint8_t*>(me.skin.data());
        for (uint32_t i = 0; i < count; i++) {
            // The skin batches as skinned() reads them.
            const uint32_t cw = me.skin.at(i / 32), k = ((cw >> 21) & 15) + 1, lane = i % 32;
            const uint8_t* data = bytes + 4 * ((cw & 0xfffff) + me.skinClusters);
            const bool wide = cw & (1u << 20);
            uint32_t j = (cw >> 17) & 0xf00;
            Mat4 M{};
            for (uint32_t w = 0; w < k; w++) {
                const uint32_t at = k == 1 ? lane * (wide ? 2 : 1) : (lane * k + w) * (wide ? 3 : 2);
                const float wt = k == 1 ? 1.0f : float(data[at + (wide ? 2 : 1)]) / 256.0f;
                j = wide ? uint32_t(data[at]) | uint32_t(data[at + 1]) << 8 : k == 1 ? (data[at] | j) : j + data[at];
                const Mat4& sk = skin.at(j);
                for (int r = 0; r < 4; r++) M.r[r] = {M.r[r].x + sk.r[r].x * wt, M.r[r].y + sk.r[r].y * wt, M.r[r].z + sk.r[r].z * wt, 0};
            }
            const Vert d = decode(me.verts.data() + 16 * size_t(i), {0, 0, 0}, me.positionScale, &M);
            int16_t uv[2];
            std::memcpy(uv, me.verts.data() + 16 * size_t(i) + 12, 4);
            v[i] = {d.p, d.n, float(uv[0]) / 16384.0f, float(uv[1]) / 16384.0f};  // the vertex's i16 u, v: 16384 is 1
        }
        if (s.textured) {
            // The shell: whole triangles with the shape texture's uv, lit.
            const GVec sun = [&] {
                const float l = std::sqrt(kShellSun[0] * kShellSun[0] + kShellSun[1] * kShellSun[1] + kShellSun[2] * kShellSun[2]);
                return GVec{kShellSun[0] / l, kShellSun[1] / l, kShellSun[2] / l};
            }();
            const Coarse& cm = coarse(me);
            for (const std::array<uint32_t, 3>& ct : cm.tris) {
                Point a = v[cm.rep[ct[0]]], b = v[cm.rep[ct[1]]], c = v[cm.rep[ct[2]]];
                GVec n = cross(sub(b.p, a.p), sub(c.p, a.p));
                const float nl = std::sqrt(dot(n, n));
                if (nl < 1e-12f) continue;
                // Seen from both sides: wound to face the eye, the normal turned the same way.
                if (dot(n, sub(eye, a.p)) < 0) std::swap(b, c), n = {-n.x, -n.y, -n.z};
                if (s.radius > 0.0f) {
                    const GVec m{(a.p.x + b.p.x + c.p.x) / 3.0f, (a.p.y + b.p.y + c.p.y) / 3.0f, (a.p.z + b.p.z + c.p.z) / 3.0f};
                    const float d = std::sqrt(dot(sub(m, centre), sub(m, centre))), ragged = 0.75f + 0.5f * (float((++sequence * 2654435761u) >> 8) / 16777216.0f);
                    if (d > s.radius * ragged) continue;
                }
                const float reach = 0.5f * std::max({std::fabs(b.u - a.u), std::fabs(b.v - a.v), std::fabs(c.u - a.u), std::fabs(c.v - a.v), std::fabs(c.u - b.u), std::fabs(c.v - b.v)});
                if (s.mask->at((a.u + b.u + c.u) / 3.0f, (a.v + b.v + c.v) / 3.0f, reach) < kShellCover) continue;
                const float lit = std::clamp(dot(n, sun) / nl * 0.5f + 0.5f, 0.0f, 1.0f);
                WebTri t{a.p, b.p, c.p, s.dissolve, true, {{a.u, a.v}, {b.u, b.v}, {c.u, c.v}}, {}};
                for (int k = 0; k < 3; ++k) t.rgb[k] = uint8_t(float(kShellShade[k]) + float(int(kShellLight[k]) - int(kShellShade[k])) * lit + 0.5f);
                tris.push_back(t);
            }
            continue;
        }
        const int cut = s.cut > 0 ? s.cut : kBlanketCut;
        const float step = 1.0f / float(cut);
        for (size_t i = 0; i + 2 < me.idx.size(); i += 3) {
            // A net is seen from both sides: every piece is wound to face the eye (the sheet's two layers then both draw).
            Point a = v[me.idx[i]], b = v[me.idx[i + 1]], c = v[me.idx[i + 2]];
            if (dot(cross(sub(b.p, a.p), sub(c.p, a.p)), sub(eye, a.p)) < 0) std::swap(b, c);
            // The piece's reach in the texture: half a piece of this triangle's longest uv side.
            const float reach = 0.5f * step * std::max({std::fabs(b.u - a.u), std::fabs(b.v - a.v), std::fabs(c.u - a.u), std::fabs(c.v - a.v)});
            const auto at = [&](int m, int n) {
                const float bm = float(m) * step, cn = float(n) * step, am = 1.0f - bm - cn;
                return Point{{a.p.x * am + b.p.x * bm + c.p.x * cn, a.p.y * am + b.p.y * bm + c.p.y * cn, a.p.z * am + b.p.z * bm + c.p.z * cn},
                             {},
                             a.u * am + b.u * bm + c.u * cn,
                             a.v * am + b.v * bm + c.v * cn};
            };
            const auto piece = [&](const Point& p, const Point& q, const Point& r) {
                // A web that is still building up draws the pieces within its radius of the first hit; the edge is ragged by a hash of the piece's number.
                if (s.radius > 0.0f) {
                    const GVec m{(p.p.x + q.p.x + r.p.x) / 3.0f, (p.p.y + q.p.y + r.p.y) / 3.0f, (p.p.z + q.p.z + r.p.z) / 3.0f};
                    const float d = std::sqrt(dot(sub(m, centre), sub(m, centre))), ragged = 0.75f + 0.5f * (float((++sequence * 2654435761u) >> 8) / 16777216.0f);
                    if (d > s.radius * ragged) return;
                }
                const float cover = s.mask->at((p.u + q.u + r.u) / 3.0f, (p.v + q.v + r.v) / 3.0f, reach);
                if (cover < kBlanketCover) return;
                tris.push_back({p.p, q.p, r.p, 1.0f - std::min(1.0f, cover * kBlanketGain) * (1.0f - s.dissolve)});
            };
            for (int m = 0; m < cut; ++m) {
                for (int n = 0; m + n < cut; ++n) {
                    piece(at(m, n), at(m + 1, n), at(m, n + 1));
                    if (m + n + 1 < cut) piece(at(m + 1, n), at(m + 1, n + 1), at(m, n + 1));
                }
            }
        }
    }
    line.tubeTris = parts.back().count = uint32_t(tris.size()) - parts.back().first;
    return line;
}

}  // namespace msm2host
