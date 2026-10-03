#include "vk_msm2_lighting.h"
#include "msm2/programs.h"
#include <array>
#include <algorithm>
#include <stdexcept>

namespace tse::vk {
LightingPrograms::LightingPrograms(const std::string& install, const std::string& cache) {
    auto program = [&](const char* name) { return msm2::programs::CachedTranslate(cache, msm2::programs::ExeProgram(install, name)); };
    halfFlags = program("CS_GenerateHalfResFlags");
    tileFlags = program("CS_GenerateGBufferFlags");
    workQueue = program("CS_GenerateGBufferWorkQueue");
    skinBlur = program("CS_SkinSSSBlur");
    subsurface = program("CS_ApplyGBufferLighting_Subsurface");
    constexpr const char* names[] = {"Std", "Skin", "Cloth", "Hair", "DualAniso", "Foliage"};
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
void applyLighting(Programs& gpu, const LightingPrograms& p, LightingQueue& q, uint32_t kind, Programs::Resources inputs, bool subsurface) {
    if (kind >= p.apply.size()) throw std::runtime_error("MSM2 lighting kind requires Uber BRDF batch queues");
    buildLightingQueue(gpu, p, q, 1u << kind);
    inputs.buffers.push_back({{1, 56}, Programs::BufferKind::UniformTexel, nullptr, VK_FORMAT_R32_UINT, q.work.get()});
    gpu.computeIndirect(kind==1&&subsurface?p.subsurface:p.apply[kind], *q.dispatch, inputs);
}
void bindLightingGBuffer(Programs::Resources& inputs, Programs::Targets& gbuffer) {
    if (gbuffer.colour.size() != 5) throw std::runtime_error("MSM2 G-buffer output count");
    inputs.residentImages.insert(inputs.residentImages.end(), {{{1, 116}, &gbuffer.colour[0]},
                                {{1, 118}, &gbuffer.colour[2]}, {{1, 119}, &gbuffer.colour[3]}, {{1, 120}, &gbuffer.colour[4]}});
}
HeroLighting::HeroLighting(Programs& gpu,uint32_t w,uint32_t h,VkFormat hdr):queue(gpu,w,h) {
    for(size_t i=0;i<outputs.size();++i) {
        const uint32_t shift=i>=3?uint32_t(i-2):0;
        const VkFormat format=i==2&&hdr!=VK_FORMAT_R32G32B32A32_SFLOAT?VK_FORMAT_R8_UNORM:hdr;
        outputs[i]=gpu.createTargets(std::max(1u,w>>shift),std::max(1u,h>>shift),{&format,1});
    }
    skinColour=gpu.createTargets(w,h,{&hdr,1});
    const VkFormat mask=hdr==VK_FORMAT_R32G32B32A32_SFLOAT?hdr:VK_FORMAT_R8_UNORM;
    hairMask=gpu.createTargets(w,h,{&mask,1});
}
void lightHeroFrame(Programs& gpu,const LightingPrograms& p,HeroLighting& lighting,
                    Programs::Targets& gbuffer,Programs::Resources scene,bool subsurface) {
    if(gbuffer.width!=lighting.queue.width || gbuffer.height!=lighting.queue.height)
        throw std::runtime_error("MSM2 hero lighting dimensions differ");
    const auto kernel=std::find_if(scene.buffers.begin(),scene.buffers.end(),[](const auto& b) {
        return b.at.set==0&&b.at.binding==2&&b.kind==Programs::BufferKind::Uniform;
    });
    if(kernel==scene.buffers.end() || (!kernel->resident&&(!kernel->data||kernel->data->size()!=4)))
        throw std::runtime_error("MSM2 hero skin kernel requires native b2");
    auto erase=[&](uint32_t set,std::initializer_list<uint32_t> bindings) {
        auto match=[&](const auto& r) {
            return r.at.set==set && std::find(bindings.begin(),bindings.end(),r.at.binding)!=bindings.end();
        };
        std::erase_if(scene.buffers,match);std::erase_if(scene.images,match);
        std::erase_if(scene.storageImages,match);std::erase_if(scene.residentImages,match);
    };
    erase(1,{56,116,118,119,120});erase(5,{0,1,2,3,4,5});erase(7,{0});
    bindLightingGBuffer(scene,gbuffer);
    Programs::Resources classify;
    for(const auto& buffer:scene.buffers)
        if((buffer.at.set==0&&buffer.at.binding==6)||(buffer.at.set==1&&buffer.at.binding==102))classify.buffers.push_back(buffer);
    for(const auto& image:scene.residentImages)
        if(image.at.set==1&&(image.at.binding==118||image.at.binding==119))classify.residentImages.push_back(image);
    classifyLighting(gpu,p,lighting.queue,classify);
    for(auto& target:lighting.outputs)gpu.clearTargets(*target);
    gpu.clearTargets(*lighting.hairMask);
    auto apply=scene;
    for(size_t i=0;i<lighting.outputs.size();++i)
        apply.residentImages.push_back({{5,uint32_t(i)},&lighting.outputs[i]->colour[0],VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});
    // Native 2ab5430 order: Std, Hair, DualAniso, Foliage, Cloth, then Skin or Subsurface.
    for(uint32_t kind:{0u,3u,4u,5u,2u,1u}) {
        auto inputs=apply;
        if(kind==3) for(auto& image:inputs.residentImages)
            if(image.at.set==5&&image.at.binding==2)image.surface=&lighting.hairMask->colour[0];
        applyLighting(gpu,p,lighting.queue,kind,inputs,subsurface);
    }
    gpu.copySurface(lighting.outputs[0]->colour[0],lighting.skinColour->colour[0]);
    erase(1,{0,1,3,4,50,51,52});
    scene.residentImages.insert(scene.residentImages.end(),{
        {{1,0},&lighting.skinColour->colour[0]},{{1,1},&gbuffer.colour[0]},
        {{1,3},&lighting.outputs[2]->colour[0]},{{1,4},&lighting.outputs[1]->colour[0]},
        {{1,50},&lighting.outputs[3]->colour[0]},{{1,51},&lighting.outputs[4]->colour[0]},
        {{1,52},&lighting.outputs[5]->colour[0]},
        {{5,0},&lighting.outputs[0]->colour[0],VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}});
    buildLightingQueue(gpu,p,lighting.queue,1u<<1);
    scene.buffers.push_back({{1,56},Programs::BufferKind::UniformTexel,nullptr,VK_FORMAT_R32_UINT,lighting.queue.work.get()});
    gpu.computeIndirect(p.skinBlur,*lighting.queue.dispatch,scene);
}
}  // namespace tse::vk
