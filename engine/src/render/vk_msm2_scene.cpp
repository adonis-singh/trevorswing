#include "vk_msm2_scene.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>
#include <tuple>
#include "lights.h"
#include "tse/renderer.h"

namespace tse::vk {
namespace {
VkImageView view(Context& context,const Image& image,VkImageViewType type,uint32_t mip,uint32_t count) {
    VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    info.image=image.img;info.viewType=type;info.format=image.format;
    info.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,mip,count,0,6};
    VkImageView result;
    if(vkCreateImageView(context.dev,&info,nullptr,&result)!=VK_SUCCESS)throw std::runtime_error("MSM2 scene image view");
    return result;
}
Programs::Surface surface(const Image& image,VkImageView view,uint32_t width,uint32_t height) {
    return {image.img,view,VK_NULL_HANDLE,image.format,VK_IMAGE_LAYOUT_GENERAL,width,height};
}
void initialize(Context& context,const Image& image) {
    const auto cb=context.begin();
    transition(cb,image.img,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
               VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT,0,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_WRITE_BIT);
    context.submitWait(cb);
}
}
HeroEnvironment::HeroEnvironment(Context& context,uint32_t side,uint32_t mips):context_(context) {
    if(!side||!mips||mips>32||uint64_t(1)<<(mips-1)>side)throw std::runtime_error("MSM2 environment dimensions");
    image_=context.image(VK_FORMAT_R16G16B16A16_SFLOAT,side,side,mips,
                         VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT,{},6);
    cube=surface(image_,image_.view,side,side);
    array=surface(image_,view(context,image_,VK_IMAGE_VIEW_TYPE_CUBE_ARRAY,0,mips),side,side);
    for(uint32_t mip=0;mip<mips;++mip)
        levels_.push_back(surface(image_,view(context,image_,VK_IMAGE_VIEW_TYPE_2D_ARRAY,mip,1),side>>mip,side>>mip));
    initialize(context,image_);
}
HeroEnvironment::~HeroEnvironment() {
    for(const auto& level:levels_)vkDestroyImageView(context_.dev,level.view,nullptr);
    vkDestroyImageView(context_.dev,array.view,nullptr);context_.destroy(image_);
}
void HeroEnvironment::record(Programs& gpu,Programs::Surface& gtaReflection) {
    if(!gpu.recording()||gtaReflection.width!=2*image_.width||gtaReflection.height!=image_.height||
       gtaReflection.format!=image_.format)throw std::runtime_error("MSM2 environment source or batch differs");
    static const std::vector<uint32_t> program={
#include "msm2_gta_environment.comp.inc"
    };
    for(uint32_t mip=0;mip<levels_.size();++mip) {
        // Programs transitions the whole image; every subresource view therefore shares the cube's layout.
        auto& level=levels_[mip];level.layout=cube.layout;
        Programs::Resources r;
        r.pushConstants={level.width,mip};
        r.residentImages={{{1,0},&gtaReflection},{{5,0},&level,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}};
        r.samplers={{{3,0},VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_LINEAR,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_COMPARE_OP_NEVER,0}};
        gpu.compute(program,(level.width+7)/8,r,(level.height+7)/8,6);
        cube.layout=array.layout=level.layout;
    }
}
HeroLightLookup::HeroLightLookup(Context& context,uint32_t width,uint32_t height,uint32_t maximumLights)
    :context_(context),capacity_(maximumLights) {
    if(!width||!height||!maximumLights)throw std::runtime_error("MSM2 local lookup dimensions");
    const uint32_t layers=(maximumLights+31)/32;
    image_=context.image(VK_FORMAT_R32_UINT,(width+7)/8,(height+7)/8,1,
                         VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT,{},layers,VK_IMAGE_VIEW_TYPE_2D_ARRAY);
    lookup=surface(image_,image_.view,image_.width,image_.height);
    initialize(context,image_);
}
HeroLightLookup::~HeroLightLookup() { context_.destroy(image_); }
void HeroLightLookup::record(Programs& gpu,std::span<const std::array<uint32_t,4>> bounds) {
    if(!gpu.recording()||bounds.size()>capacity_)throw std::runtime_error("MSM2 local lookup capacity or batch differs");
    static const std::vector<uint32_t> program={
#include "msm2_gta_light_lookup.comp.inc"
    };
    std::vector<uint32_t> records(std::max(size_t(4),bounds.size()*4));
    if(!bounds.empty())std::memcpy(records.data(),bounds.data(),bounds.size_bytes());
    Programs::Resources r;
    r.pushConstants={lookup.width,lookup.height,uint32_t(bounds.size())};
    r.buffers={{{1,0},Programs::BufferKind::Storage,&records}};
    r.residentImages={{{5,0},&lookup,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}};
    gpu.compute(program,(lookup.width+7)/8,r,(lookup.height+7)/8,std::max(1u,(uint32_t(bounds.size())+31)/32));
}

HeroScene::HeroScene(Programs& gpu,const msm2::assets::Archives& archives,const std::string& install):programs_(gpu) {
    using K=Programs::BufferKind;
    const auto buffer=[&](Programs::At at,K kind,std::vector<uint32_t> words,VkFormat format=VK_FORMAT_R32_UINT) {
        buffers_.push_back(gpu.createBuffer(words));
        static_.buffers.push_back({at,kind,nullptr,format,buffers_.back().get()});
    };
    buffer({0,7},K::Uniform,std::vector<uint32_t>(1024)); // no Manhattan weather volumes
    buffer({1,74},K::UniformTexel,std::vector<uint32_t>(32)); // no optional local-light volumes
    buffer({1,61},K::UniformTexel,std::vector<uint32_t>(32)); // no Manhattan reflection volumes
    buffer({1,75},K::UniformTexel,std::vector<uint32_t>(1u<<21));
    std::vector<uint32_t> grid(4096*4);
    // Original lighting's packed grid word3 bits6..9: 960 selects 100% default environment diffuse.
    // The GTA reflection already contains its real ambient/key/local lighting; no Manhattan irradiance exists.
    for(size_t i=3;i<grid.size();i+=4)grid[i]=960;
    buffer({1,76},K::UniformTexel,std::move(grid));
    buffer({1,80},K::UniformTexel,std::vector<uint32_t>(1u<<16));
    buffer({1,105},K::UniformTexel,std::vector<uint32_t>(4),VK_FORMAT_R32G32B32A32_UINT);
    const auto texture=[&](uint32_t binding,VkFormat format,VkImageViewType view,uint32_t width,uint32_t height,
                          uint32_t layers,uint32_t mips,const std::vector<uint8_t>& bytes) {
        Programs::Image image{{1,binding},format,view,width,height,1,layers,mips,&bytes};
        textures_.push_back(gpu.createTexture(image));
        image.data=nullptr;image.resident=textures_.back().get();static_.images.push_back(image);
    };
    Msm2LightingLookups assets(archives,install);
    for(const auto& [binding,format,view,asset]:{
        std::tuple{107u,VK_FORMAT_R8_UNORM,VK_IMAGE_VIEW_TYPE_2D_ARRAY,&assets.noise},
        std::tuple{63u,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_VIEW_TYPE_2D_ARRAY,&assets.brdf},
        std::tuple{88u,VK_FORMAT_R8G8B8A8_SRGB,VK_IMAGE_VIEW_TYPE_1D,&assets.skinProfiles}})
        texture(binding,format,view,asset->width,asset->height,asset->layers,asset->mips,asset->data);
    const std::vector<uint8_t> zero(8);
    for(uint32_t b:{115u,86u,50u})texture(b,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,1,1,1,1,zero);
    // 2ab7117 binds native null at t53 when the optional Uber shadow record is absent.
    for(uint32_t b:{49u,53u,87u})texture(b,VK_FORMAT_R32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,1,1,1,1,std::vector<uint8_t>(4));
    texture(51,VK_FORMAT_R16G16_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,1,1,1,1,std::vector<uint8_t>(4));
    for(uint32_t b:{59u,81u})texture(b,VK_FORMAT_R32_UINT,VK_IMAGE_VIEW_TYPE_2D_ARRAY,1,1,1,1,std::vector<uint8_t>(4));
    texture(69,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_VIEW_TYPE_2D,1,1,1,1,std::vector<uint8_t>(4));
    static_.samplers={
        {{3,0},VK_FILTER_NEAREST,VK_SAMPLER_MIPMAP_MODE_NEAREST,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_COMPARE_OP_NEVER,0},
        {{3,2},VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_LINEAR,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_COMPARE_OP_NEVER,1},
        {{3,4},VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_NEAREST,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_COMPARE_OP_LESS,0}};
}
void HeroScene::prepare(const LightingConstants& lighting,const Camera& camera,const Conditions& conditions,
                        uint32_t frame,std::span<const DeferredLight> lights,float deltaTime) {
    const auto world=msm2GtaWorld(lighting,camera,conditions,frame,uint32_t(lights.size()),deltaTime);
    world_.assign(world.begin(),world.end());lights_.clear();bounds_.clear();
    const float binScale=std::bit_cast<float>(world[40/4]);
    for(const auto& light:lights) {
        const auto entry=msm2GtaLightEntry(light,lighting.globalScalars3[2]);
        const auto record=msm2UnshadowedLightGpu(entry,binScale);
        lights_.insert(lights_.end(),record.begin(),record.end());
        bounds_.push_back(msm2GtaLightBounds(light,camera));
    }
    if(lights_.empty())lights_.resize(32); // valid empty descriptor; b6 word count is zero
}
Programs::Resources HeroScene::casterBindings(const std::array<uint32_t,152>& viewport) {
    if(world_.empty())throw std::logic_error("MSM2 caster bindings before prepare");
    viewport_.assign(viewport.begin(),viewport.end());
    auto r=static_;
    using K=Programs::BufferKind;
    r.buffers.insert(r.buffers.end(),{{{0,0},K::Uniform,&viewport_},{{0,6},K::Uniform,&world_}});
    return r;
}
Programs::Resources HeroScene::bindings(const std::array<uint32_t,152>& viewport,HeroEnvironment& environment,
                                       HeroLightLookup& lookup,Programs::Surface& ao,Programs::Surface& atlas,
                                       Programs::Surface& cloud) {
    if(world_.empty())throw std::logic_error("MSM2 scene bindings before prepare");
    viewport_.assign(viewport.begin(),viewport.end());
    const auto kernel=msm2SkinKernel(int32_t(ao.width),int32_t(ao.height),
                                   {std::bit_cast<float>(viewport[116]),std::bit_cast<float>(viewport[117])});
    kernel_.assign(kernel.begin(),kernel.end());
    auto r=static_;
    using K=Programs::BufferKind;
    r.buffers.insert(r.buffers.end(),{{{0,0},K::Uniform,&viewport_},{{0,6},K::Uniform,&world_},
                                    {{0,2},K::Uniform,&kernel_},{{1,73},K::UniformTexel,&lights_}});
    r.residentImages={{{1,58},&environment.cube},{{1,60},&environment.array},{{1,71},&lookup.lookup},
                      {{1,66},&ao},{{1,64},&atlas},{{1,65},&cloud}};
    return r;
}
} // namespace tse::vk
