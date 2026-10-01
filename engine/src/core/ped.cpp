#include "tse/ped.h"

#include <cmath>

namespace tse {

PedModel::PedModel(const Cache& cache, const std::string& pedsPath) : cache_(cache), file_(pedsPath) {
    auto h = file_.get<fmt::PedHeader>("ped");
    if (h.size() != 1) fatal(pedsPath + ": expected one ped");
    hdr_ = h[0];
    bones_ = file_.get<fmt::PedBone>("bones");
    comps_ = file_.get<fmt::PedComponent>("components");
    skin_ = file_.get<fmt::SkinVertex>("skin");
    if (bones_.size() != hdr_.boneCount || comps_.size() != hdr_.componentCount || skin_.size() != hdr_.vertexCount)
        fatal(pedsPath + ": section counts do not match the header");
    if (hdr_.vertexStart + hdr_.vertexCount > cache.drawables.get<fmt::Vertex>("vertices").size())
        fatal(pedsPath + ": ped vertices beyond drawables.tsc (stale cache)");
    byTag_.assign(65536, -1);
    for (size_t i = 0; i < bones_.size(); i++) {
        if (bones_[i].parent >= static_cast<int32_t>(i)) fatal(pedsPath + ": bone parent after child");
        if (bones_[i].tag > 65535) fatal(pedsPath + ": bone tag above 16 bits");
        byTag_[bones_[i].tag] = static_cast<int16_t>(i);
    }
}

std::vector<BoneLocal> PedModel::restPose() const {
    std::vector<BoneLocal> r(bones_.size());
    for (size_t i = 0; i < bones_.size(); i++) {
        const auto& b = bones_[i];
        for (int k = 0; k < 4; k++) r[i].rot[k] = b.rot[k];
        r[i].trans = {b.trans[0], b.trans[1], b.trans[2]};
        r[i].scale = {b.scale[0], b.scale[1], b.scale[2]};
    }
    return r;
}

int PedModel::boneByTag(uint32_t tag) const { return tag < byTag_.size() ? byTag_[tag] : -1; }

std::vector<Mat34> PedModel::boneWorld(const std::vector<BoneLocal>& local, const Mat34& toWorld) const {
    std::vector<Mat34> w(bones_.size());
    for (size_t i = 0; i < bones_.size(); i++) {
        const BoneLocal& l = local[i];
        float x = l.rot[0], y = l.rot[1], z = l.rot[2], q = l.rot[3];
        Mat34 m{{(1 - 2 * (y * y + z * z)) * l.scale.x, 2 * (x * y - z * q) * l.scale.y, 2 * (x * z + y * q) * l.scale.z, l.trans.x,
                 2 * (x * y + z * q) * l.scale.x, (1 - 2 * (x * x + z * z)) * l.scale.y, 2 * (y * z - x * q) * l.scale.z, l.trans.y,
                 2 * (x * z - y * q) * l.scale.x, 2 * (y * z + x * q) * l.scale.y, (1 - 2 * (x * x + y * y)) * l.scale.z, l.trans.z}};
        int p = bones_[i].parent;
        w[i] = (p < 0 ? toWorld : w[p]) * m;
    }
    return w;
}

void PedModel::skin(const std::vector<Mat34>& world, std::vector<SkinnedMesh>& out) const {
    auto drawables = cache_.drawables.get<fmt::Drawable>("drawables");
    auto models = cache_.drawables.get<fmt::Model>("models");
    auto geoms = cache_.drawables.get<fmt::Geom>("geoms");
    auto verts = cache_.drawables.get<fmt::Vertex>("vertices");
    auto idx = cache_.drawables.get<uint16_t>("indices");
    std::vector<Mat34> skinM(bones_.size());
    for (size_t i = 0; i < bones_.size(); i++) skinM[i] = world[i] * Mat34::from(bones_[i].bindInv);
    out.clear();
    for (const auto& c : comps_) {
        if (c.cacheDrawable == fmt::kNone) continue;
        const auto& d = drawables[c.cacheDrawable];
        for (uint32_t mi = d.modelStart[0]; mi < d.modelStart[0] + d.modelCount[0]; mi++) {
            const auto& mo = models[mi];
            for (uint32_t gi = mo.geomStart; gi < mo.geomStart + mo.geomCount; gi++) {
                const auto& g = geoms[gi];
                SkinnedMesh& sm = out.emplace_back();
                sm.material = g.material;
                sm.idx.assign(idx.begin() + g.indexStart, idx.begin() + g.indexStart + g.indexCount);
                sm.verts.resize(g.vertexCount);
                for (uint32_t v = 0; v < g.vertexCount; v++) {
                    const fmt::Vertex& src = verts[g.vertexStart + v];
                    const fmt::SkinVertex& sv = skin_[g.vertexStart + v - hdr_.vertexStart];
                    Mat34 m{};
                    for (int k = 0; k < 4; k++) {
                        float wk = sv.weight[k] / 255.0f;
                        if (wk == 0) continue;
                        const Mat34& b = skinM[sv.bone[k]];
                        for (int e = 0; e < 12; e++) m.m[e] += wk * b.m[e];
                    }
                    fmt::Vertex& o = sm.verts[v];
                    o = src;
                    Vec3 p = m.apply({src.pos[0], src.pos[1], src.pos[2]});
                    o.pos[0] = p.x, o.pos[1] = p.y, o.pos[2] = p.z;
                    auto rot = [&](float x, float y, float z) {
                        Vec3 r{m.m[0] * x + m.m[1] * y + m.m[2] * z, m.m[4] * x + m.m[5] * y + m.m[6] * z, m.m[8] * x + m.m[9] * y + m.m[10] * z};
                        float l = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
                        return l > 0 ? Vec3{r.x / l, r.y / l, r.z / l} : r;
                    };
                    Vec3 n = rot(src.nrm[0] / 32767.0f, src.nrm[1] / 32767.0f, src.nrm[2] / 32767.0f);
                    o.nrm[0] = static_cast<int16_t>(std::lround(n.x * 32767)), o.nrm[1] = static_cast<int16_t>(std::lround(n.y * 32767)),
                    o.nrm[2] = static_cast<int16_t>(std::lround(n.z * 32767));
                    Vec3 t = rot(src.tan[0] / 127.0f, src.tan[1] / 127.0f, src.tan[2] / 127.0f);
                    o.tan[0] = static_cast<int8_t>(std::lround(t.x * 127)), o.tan[1] = static_cast<int8_t>(std::lround(t.y * 127)),
                    o.tan[2] = static_cast<int8_t>(std::lround(t.z * 127));
                }
            }
        }
    }
}

}  // namespace tse
