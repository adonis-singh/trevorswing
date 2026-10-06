#include "wingsdraw.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>

#include "natives.h"

namespace msm2host {

namespace {

GVec add(GVec a, GVec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
GVec sub(GVec a, GVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
GVec mul(GVec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(GVec a, GVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
GVec cross(GVec a, GVec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// webwings.py's frame: x along origin->end (and its length), y toward the reference in the plane, z = x cross y.
struct Frame {
    GVec o, x, y, z;
    float length;
};

Frame frame(GVec o, GVec e, GVec r) {
    Frame f{o, sub(e, o), {}, {}, 0};
    f.length = std::sqrt(dot(f.x, f.x));
    f.x = mul(f.x, 1.0f / f.length);
    const GVec t = sub(r, o);
    f.y = sub(t, mul(f.x, dot(t, f.x)));
    f.y = mul(f.y, 1.0f / std::sqrt(dot(f.y, f.y)));
    f.z = cross(f.x, f.y);
    return f;
}

}  // namespace

WingsDrawer::WingsDrawer(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = std::fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    std::fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short web wings file " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSWW0001", 8) != 0) throw std::runtime_error("bad web wings magic " + path);
    uint32_t n;
    take(&n, 4);
    segments_.resize(n);
    for (Segment& s : segments_) take(&s, 6);
    take(&n, 4);
    verts_.resize(n);
    for (auto& v : verts_) {
        uint8_t count;
        take(&count, 1);
        v.resize(count);
        for (Influence& i : v) {
            take(&i.segment, 1);
            take(&i.weight, 16);
            if (i.segment >= segments_.size()) throw std::runtime_error("web wings influence segment out of range");
        }
    }
    take(&n, 4);
    tris_.resize(3 * size_t(n));
    take(tris_.data(), 2 * tris_.size());
    for (uint16_t t : tris_)
        if (t >= verts_.size()) throw std::runtime_error("web wings triangle vertex out of range");
    take(&n, 4);
    pieces_.resize(n);
    for (Piece& p : pieces_) {
        take(&p.tri, 2);
        take(p.b, 24);
        take(p.rgba, 4);
        if (3 * size_t(p.tri) >= tris_.size()) throw std::runtime_error("web wings piece triangle out of range");
    }
    if (o != b.size()) throw std::runtime_error("trailing bytes in " + path);
    skinned_.resize(verts_.size());
}

uint32_t WingsDrawer::draw(int ped, const GVec& eye) {
    std::map<uint16_t, GVec> bones;
    auto bone = [&](uint16_t tag) {
        auto [it, fresh] = bones.try_emplace(tag);
        if (fresh) {
            const Vector3 v = PED::GET_PED_BONE_COORDS(ped, tag, 0.0f, 0.0f, 0.0f);
            it->second = {v.x, v.y, v.z};
        }
        return it->second;
    };
    std::vector<Frame> frames;
    frames.reserve(segments_.size());
    for (const Segment& s : segments_) frames.push_back(frame(bone(s.origin), bone(s.end), bone(s.ref)));
    for (size_t v = 0; v < verts_.size(); ++v) {
        GVec p{};
        for (const Influence& i : verts_[v]) {
            const Frame& f = frames[i.segment];
            const GVec q = add(add(add(f.o, mul(f.x, i.x * f.length)), mul(f.y, i.y)), mul(f.z, i.z));
            p = add(p, mul(q, i.weight));
        }
        skinned_[v] = p;
    }
    for (const Piece& p : pieces_) {
        const GVec& a = skinned_[tris_[3 * p.tri]];
        const GVec& b = skinned_[tris_[3 * p.tri + 1]];
        const GVec& c = skinned_[tris_[3 * p.tri + 2]];
        GVec k[3];
        for (int i = 0; i < 3; ++i)
            k[i] = add(add(mul(a, 1.0f - p.b[i][0] - p.b[i][1]), mul(b, p.b[i][0])), mul(c, p.b[i][1]));
        // DRAW_POLY draws a triangle counter-clockwise from the eye (webmesh.h WebTri).
        if (dot(cross(sub(k[1], k[0]), sub(k[2], k[0])), sub(eye, k[0])) < 0.0f) std::swap(k[1], k[2]);
        GRAPHICS::DRAW_POLY(k[0].x, k[0].y, k[0].z, k[1].x, k[1].y, k[1].z, k[2].x, k[2].y, k[2].z, p.rgba[0], p.rgba[1],
                            p.rgba[2], p.rgba[3]);
    }
    return uint32_t(pieces_.size());
}

GVec WingsDrawer::centre() const {
    GVec c{};
    for (const GVec& v : skinned_) c = add(c, v);
    return mul(c, 1.0f / float(skinned_.size()));
}

}  // namespace msm2host
