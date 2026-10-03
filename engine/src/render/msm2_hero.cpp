#include "msm2_hero.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <map>
#include <stdexcept>

#include "msm2/programs.h"

namespace tse {
namespace {

// Binary32 -> binary16, nearest-even as 0x3079ae0's vcvtps2ph immediate 0 (all inputs covered by the exe oracle).
uint16_t half(float f) {
    const uint32_t u = std::bit_cast<uint32_t>(f), sign = (u >> 16) & 0x8000, e = (u >> 23) & 255, m = u & 0x7fffff;
    if (e == 255) return uint16_t(sign | 0x7c00 | (m ? (m >> 13) | 0x200 : 0));
    if (e > 142) return uint16_t(sign | 0x7c00);
    if (e < 102) return uint16_t(sign);
    if (e < 113) {
        const uint32_t v = m | 0x800000, shift = 126 - e;
        return uint16_t(sign | ((v + ((1u << (shift - 1)) - 1) + ((v >> shift) & 1)) >> shift));
    }
    const uint32_t v = ((e - 112) << 23) | m;
    return uint16_t(sign | ((v + 0xfff + ((v >> 13) & 1)) >> 13));
}

}  // namespace

std::vector<Msm2Matrix> msm2SkinMatrices(const msm2::assets::Model& model, const msm2::pose::Pose& pose) {
    if (pose.hashes.size() != pose.model.size()) throw std::runtime_error("MSM2 entity pose hash/matrix count differs");
    std::map<uint32_t, size_t> byHash;
    for (size_t i = 0; i < pose.hashes.size(); ++i)
        if (!byHash.emplace(pose.hashes[i], i).second) throw std::runtime_error("MSM2 entity pose duplicate joint hash");
    std::vector<Msm2Matrix> out(model.joints.size());
    for (size_t i = 0; i < model.joints.size(); ++i) {
        const auto& joint = model.joints[i];
        const auto found = byHash.find(joint.hash);
        if (found == byHash.end()) throw std::runtime_error("MSM2 suit pose missing joint " + joint.name);
        msm2::Mat4 inverse, entity;
        std::memcpy(&inverse, joint.inverseBind.data(), sizeof inverse);
        std::memcpy(&entity, &pose.model[found->second], sizeof entity);
        const msm2::Mat4 skin = msm2::Mul(inverse, entity);
        std::memcpy(out[i].data(), &skin, sizeof skin);
    }
    return out;
}

std::array<uint32_t, 16> msm2Subset(const std::array<uint32_t, 32>& m) {
    // 0x2b22105..0x2b22221. The source mesh is the 128-byte 0x78D9CBDE record after buffer placement.
    std::array<uint32_t, 16> out{};
    uint32_t flags = (((m[5] >> 14) & 1) | ((m[31] & 3) << 2)) * 2;
    flags |= (m[5] >> 13) & 1;
    flags = (flags << 3) | ((m[29] & 255) ? 32 : 0) | ((m[17] && (m[5] & 8)) ? 2 : 0);
    out[0] = (m[2] + m[16]) >> 4;
    out[1] = m[18] ? (m[2] + m[18]) >> 2 : UINT32_MAX;
    out[2] = m[17] ? (m[2] + m[17]) >> 2 : UINT32_MAX;
    out[3] = m[21];
    out[4] = UINT32_MAX;
    out[5] = (m[2] + m[3]) >> 1;
    out[6] = m[0];
    out[7] = flags | (uint32_t(half(std::bit_cast<float>(m[27]))) << 16);
    out[8] = m[12], out[9] = m[13], out[10] = m[14], out[11] = m[15];
    out[12] = (m[4] << 12) | ((m[5] >> 16) & 0xfff);
    const float bias = float(int16_t(m[7] >> 16)) * 3.0518509447574615478515625e-05f;
    out[13] = half(bias * -2.0480000972747802734375f) | (uint32_t(half(std::bit_cast<float>(m[11]))) << 16);
    out[14] = (m[2] + m[16]) >> 4;
    out[15] = m[6];
    return out;
}

Msm2Mesh::Msm2Mesh(const msm2::assets::ModelMesh& mesh) : skin(mesh.skin), indices(mesh.idx) {
    raw.resize(mesh.verts.size() / 4);
    std::memcpy(raw.data(), mesh.verts.data(), mesh.verts.size());
    vertices = raw;
    previousVertices = raw;
    const auto sub = msm2Subset(mesh.record);
    subsets.assign(sub.begin(), sub.end());
    subsets[0] = subsets[14] = 0;
    for (uint32_t s = 0; s < 2; ++s) {
        subsets[s == 0 ? 2 : 1] = mesh.uv[s].empty() ? UINT32_MAX : uint32_t(raw.size());
        raw.insert(raw.end(), mesh.uv[s].begin(), mesh.uv[s].end());
    }
    const uint32_t n = uint32_t(mesh.verts.size() / 16);
    if (mesh.flags & 1) {
        subsets[7] |= 1;  // the frame skinning pass selects SkinVB rather than the managed/main stream
        for (uint32_t first = 0; first < n; first += 4064) {
            const uint32_t count = std::min(4064u, n - first);
            skinRecords.insert(skinRecords.end(), {first, first, first / 32, mesh.skinClusters, 0, UINT32_MAX, count, 0});
        }
    }
}

Msm2Hero::Msm2Hero(const msm2::assets::Archives& a, const msm2::SuitLook& look, const std::string& cache) {
    std::map<std::string, std::pair<std::vector<uint32_t>, std::vector<uint32_t>>> programs;
    for (const auto& part : look.parts) {
        if (part.model.empty()) continue;
        Part p;
        p.path = part.model.ends_with(".actor") ? msm2::assets::ActorModel(a, part.model) : part.model;
        p.model = msm2::assets::LoadModel(a, p.path);
        for (size_t i = 0; i < p.model.materials.size(); ++i) {
            Material m;
            m.path = p.model.materials[i];
            for (const auto& o : look.materials)
                if (p.model.materialNames[i] == o.slot) m.path = o.material;
            m.data = msm2::assets::LoadMaterial(a, m.path);
            using msm2::programs::Slot;
            if (msm2::programs::HasProgram(a, m.data.graph, Slot::GBufferVs) &&
                msm2::programs::HasProgram(a, m.data.graph, Slot::GBufferPs)) {
                auto [it, fresh] = programs.try_emplace(m.data.graph);
                if (fresh) {
                    it->second.first = msm2::programs::CachedTranslate(cache, msm2::programs::GraphProgram(a, m.data.graph, Slot::GBufferVs));
                    it->second.second = msm2::programs::CachedTranslate(cache, msm2::programs::GraphProgram(a, m.data.graph, Slot::GBufferPs));
                }
                m.vs = it->second.first, m.ps = it->second.second;
                for (const auto& s : m.data.slots) m.textures.push_back(msm2::assets::LoadTexture(a, s.texture));
            }
            p.materials.push_back(std::move(m));
        }
        for (const auto& mesh : p.model.meshes) p.meshes.emplace_back(mesh);
        parts.push_back(std::move(p));
    }
}

}  // namespace tse
