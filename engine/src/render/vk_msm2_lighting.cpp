#include "vk_msm2_lighting.h"
#include "msm2/programs.h"
#include <array>
#include <stdexcept>

namespace tse::vk {
LightingPrograms::LightingPrograms(const std::string& install, const std::string& cache) {
    auto program = [&](const char* name) { return msm2::programs::CachedTranslate(cache, msm2::programs::ExeProgram(install, name)); };
    halfFlags = program("CS_GenerateHalfResFlags");
    tileFlags = program("CS_GenerateGBufferFlags");
    workQueue = program("CS_GenerateGBufferWorkQueue");
    constexpr const char* names[] = {"Std", "Skin", "Cloth", "Hair", "DualAniso", "Foliage", "Subsurface"};
    for (size_t kind = 0; kind < apply.size(); ++kind)
        apply[kind] = program((std::string("CS_ApplyGBufferLighting_") + names[kind]).c_str());
}
LightingQueue::LightingQueue(Programs& gpu, uint32_t w, uint32_t h)
    : width(w), height(h), tilesX((w + 7) / 8), tilesY((h + 7) / 8) {
    if (!w || !h || tilesX > 2048 || tilesY > 1024) throw std::runtime_error("MSM2 lighting tile dimensions");
    const VkFormat flags = VK_FORMAT_R32_UINT;
    halfFlags = gpu.createTargets((w + 1) / 2, (h + 1) / 2, {&flags, 1});
    tileFlags = gpu.createTargets(tilesX, tilesY, {&flags, 1});
    work = gpu.createBuffer(std::vector<uint32_t>(size_t(tilesX) * tilesY * 2));
    dispatch = gpu.createBuffer(std::array<uint32_t, 4>{0, 1, 1, 0});
}
void classifyLighting(Programs& gpu, const LightingPrograms& p, LightingQueue& q, Programs::Resources inputs) {
    using K = Programs::BufferKind;
    // HResCBuffer +8 m_DispatchOffset = (0,0), all other fields unused by these two programs.
    std::vector<uint32_t> hres(28);
    gpu.clearTargets(*q.halfFlags);
    inputs.buffers.push_back({{0, 2}, K::Uniform, &hres});
    inputs.residentImages.push_back({{5, 0}, &q.halfFlags->colour[0], VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});
    gpu.compute(p.halfFlags, (q.halfFlags->width + 7) / 8, inputs, (q.halfFlags->height + 7) / 8);
    gpu.clearTargets(*q.tileFlags);
    Programs::Resources tile;
    tile.buffers = {{{0, 2}, K::Uniform, &hres}};
    tile.residentImages = {{{1, 0}, &q.halfFlags->colour[0]},
                           {{5, 0}, &q.tileFlags->colour[0], VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}};
    gpu.compute(p.tileFlags, (q.tilesX + 7) / 8, tile, (q.tilesY + 7) / 8);
}
void buildLightingQueue(Programs& gpu, const LightingPrograms& p, LightingQueue& q, uint32_t mask) {
    using K = Programs::BufferKind;
    gpu.updateBuffer(*q.dispatch, std::array<uint32_t, 4>{0, 1, 1, 0});
    std::vector<uint32_t> misc(16);
    // MiscIntCBuffer m_A: offset0; m_B +16: valid tile bounds; m_C +32: material mask.
    misc[6] = q.tilesX, misc[7] = q.tilesY, misc[8] = mask;
    Programs::Resources r;
    r.buffers = {{{0, 2}, K::Uniform, &misc},
                 {{5, 0}, K::StorageTexel, nullptr, VK_FORMAT_R32_UINT, q.work.get()},
                 {{7, 0}, K::StorageTexel, nullptr, VK_FORMAT_R32_UINT, q.dispatch.get()}};
    r.residentImages = {{{1, 0}, &q.tileFlags->colour[0]}};
    gpu.compute(p.workQueue, (q.tilesX + 7) / 8, r, (q.tilesY + 7) / 8);
}
void applyLighting(Programs& gpu, const LightingPrograms& p, LightingQueue& q, uint32_t kind, Programs::Resources inputs) {
    if (kind >= p.apply.size()) throw std::runtime_error("MSM2 lighting kind requires Uber BRDF batch queues");
    buildLightingQueue(gpu, p, q, 1u << kind);
    inputs.buffers.push_back({{1, 56}, Programs::BufferKind::UniformTexel, nullptr, VK_FORMAT_R32_UINT, q.work.get()});
    gpu.computeIndirect(p.apply[kind], *q.dispatch, inputs);
}
void bindLightingGBuffer(Programs::Resources& inputs, Programs::Targets& gbuffer) {
    if (gbuffer.colour.size() != 5) throw std::runtime_error("MSM2 G-buffer output count");
    inputs.residentImages.insert(inputs.residentImages.end(), {{{1, 116}, &gbuffer.colour[0]},
                                {{1, 118}, &gbuffer.colour[2]}, {{1, 119}, &gbuffer.colour[3]}, {{1, 120}, &gbuffer.colour[4]}});
}
}  // namespace tse::vk
