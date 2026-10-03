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

std::array<uint32_t, 24> msm2MaterialGpu(const Msm2MaterialGpuInput& m) {
    std::array<uint32_t, 24> out{};
    float height = 0, pass0 = 0, pass1 = 0;
    uint32_t graphFlag = 0;
    if (m.runtimeFlags & 0x80) {
        graphFlag = uint32_t((m.graphFlags >> 39) & 1) << 27;
        if (m.runtimeFlags & 0x200) {
            if (m.passes.empty()) throw std::runtime_error("MSM2 material parallax graph has no pass");
            if (m.passes[0].flags & 0xc0) height = m.passes[0].value44;
        }
        if (!m.passes.empty()) pass0 = m.passes[0].value48;
        if (m.passes.size() > 1) pass1 = m.passes[1].value48;
    }
    out[0] = half(m.value70) | (uint32_t(half(m.value74)) << 16);
    const float first = simd::mul_ss(float(m.fadeStart), 0.0039215688593685626983642578125f);
    const float last = simd::mul_ss(float(m.fadeEnd), 0.0039215688593685626983642578125f);
    out[1] = half(first) | (uint32_t(half(simd::div_ss(1.f, simd::sub_ss(last, first)))) << 16);
    out[2] = (uint32_t(m.flags) & 0xf7ffffff) | graphFlag;
    if (m.runtimeFlags & 0x4000000) out[2] |= 0x100000;
    out[3] = uint32_t(int32_t(m.valueF4));
    out[4] = (m.flags & (uint64_t(1) << 32)) ? m.valueE0 : 0;
    out[5] = half(std::bit_cast<float>(std::bit_cast<uint32_t>(m.value78) & 0x7fffffff)) | (uint32_t(half(height)) << 16);
    out[6] = m.valueB8;
    out[7] = half(pass0) | (uint32_t(half(pass1)) << 16);
    // 0x2ae7736..0x2ae77f0: 0x2ae35c0's default BRDF input block (0x5d43fc0/0x5d43fa0), not a suit override.
    constexpr std::array<uint32_t, 16> defaultBrdf{0,0,0,0,0,0,0,0,0xffffff00,0x00ff0033,0,0,0x00ffffff,0,0,0};
    const auto& brdf = m.brdf ? *m.brdf : defaultBrdf;
    std::copy(brdf.begin(), brdf.end(), out.begin() + 8);
    return out;
}

std::array<uint32_t, 24> msm2MaterialGpu(const msm2::assets::Material& a, const Msm2MaterialSettings& settings) {
    auto read = [&]<class T>(size_t offset) { T value; std::memcpy(&value, a.sceneHeader.data()+offset, sizeof value); return value; };
    Msm2MaterialGpuInput m;
    m.flags = read.operator()<uint64_t>(8);
    if (m.flags & 0x18000000) throw std::runtime_error("MSM2 specialized material scene initialization is not ported");
    m.value70 = read.operator()<float>(0x30), m.value74 = read.operator()<float>(0x34);
    if (!(m.flags & 8) && (m.flags & 0x1c0) && m.value74 == 0) m.value74 = std::bit_cast<float>(0x3b008081u);
    m.value78 = read.operator()<float>(0x38);
    if (m.value78 <= 0) m.value78 = -settings.value178;
    m.valueB8 = a.sceneHeader[0x3e], m.valueF4 = read.operator()<int16_t>(0x42);
    m.valueE0 = read.operator()<uint32_t>(0x44), m.graphFlags = a.graphFlags;
    m.fadeStart = a.sceneHeader[0x40], m.fadeEnd = a.sceneHeader[0x41];
    if (!m.fadeEnd || m.fadeEnd <= m.fadeStart) {
        auto quantize = [](float f) {
            const float clamped = simd::cvtss_f32(simd::min_ss(simd::max_ss(simd::set_ss(f),simd::set_ss(0)),simd::set_ss(1)));
            return uint8_t(simd::cvttss_si32(simd::set_ss(simd::add_ss(simd::mul_ss(clamped,255.f),0.5f))));
        };
        m.fadeStart = quantize(settings.value1DC);
        m.fadeEnd = quantize(simd::add_ss(settings.value1D8,settings.value1DC));
    }
    // Special material families return before ready-graph initialization in 0x2ae5160.
    if (!(m.flags & 0x18000000)) {
        m.runtimeFlags = 0x80;
        if (m.graphFlags & 0xc0) m.runtimeFlags |= 0x200;
        for (const auto& pass : a.graphPasses) {
            m.passes.push_back({pass.flags,pass.value114,0}); // +0x48 is initialized to zero by 0x2aeedc0.
            if (pass.flags & 0x2000) m.runtimeFlags |= 0x4000000;
        }
        if (m.value78 <= 0) {
            m.value78 = -settings.value178;
            if (!a.graphPasses.empty() && a.graphPasses[0].value118 > 0) m.value78 = a.graphPasses[0].value118;
            else if (m.value78 <= 0 && a.graphPasses.size() > 1) {
                const auto first = a.graphPasses[0].flags, second = a.graphPasses[1].flags;
                if ((first & 0xc0) && !(second & 0xc0)) m.value78 = -settings.value170;
                else if ((first & 0x1000000) && !(second & 0x1000000)) m.value78 = -settings.value158;
                else if ((first & 8) && !(second & 8)) m.value78 = -settings.value174;
            }
        }
        if (!m.valueF4) m.valueF4 = a.graphValueF4;
        if (!a.graphPasses.empty() && a.graphPasses.back().type == 9) m.runtimeFlags &= ~0x80u;
    }
    std::array<uint32_t,16> brdf;
    if (!a.brdfOverride.empty()) {
        if (a.brdfOverride.size()!=32) throw std::runtime_error("MSM2 material BRDF override needs values and mask");
        for (size_t i=0;i<brdf.size();++i) {
            const uint32_t mask=a.brdfOverride[16+i];
            brdf[i]=(a.graphBrdfDefaults[i]&~mask)|(a.brdfOverride[i]&mask);
        }
        m.brdf=&brdf;
    }
    return msm2MaterialGpu(m);
}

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
