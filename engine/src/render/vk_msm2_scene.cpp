#include "vk_msm2_scene.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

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
} // namespace tse::vk
