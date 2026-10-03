#include "vk_msm2_shadow.h"
#include <cstring>
#include <stdexcept>

namespace tse::vk {
void resolveHeroShadow(Programs& gpu,const HeroShadowFrame& frame,Programs::Surface& heroDepth,
                       Programs::Surface& gtaAtlas,Programs::Surface& gtaCloudNoise,Programs::Targets& nativeShadow) {
    if(heroDepth.format!=VK_FORMAT_D32_SFLOAT || gtaAtlas.format!=VK_FORMAT_D32_SFLOAT ||
       nativeShadow.colour.size()!=1 || nativeShadow.colour[0].format!=VK_FORMAT_R32_UINT || heroDepth.width!=nativeShadow.width ||
       heroDepth.height!=nativeShadow.height || !(frame.projection[0]>0))
        throw std::runtime_error("GTA/native hero shadow formats or projection differ");
    static const std::vector<uint32_t> vertex={
#include "fullscreen.vert.inc"
    }, fragment={
#include "msm2_gta_shadow.frag.inc"
    };
    std::vector<uint32_t> constants(sizeof(frame)/4);
    std::memcpy(constants.data(),&frame,sizeof(frame));
    Programs::Resources r;
    r.buffers={{{0,0},Programs::BufferKind::Uniform,&constants}};
    r.residentImages={{{1,0},&heroDepth},{{1,1},&gtaAtlas},{{1,2},&gtaCloudNoise}};
    r.samplers={{{2,0},VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_NEAREST,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                 VK_COMPARE_OP_LESS_OR_EQUAL,0},
                {{2,1},VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_LINEAR,VK_SAMPLER_ADDRESS_MODE_REPEAT,
                 VK_COMPARE_OP_NEVER,16}};
    gpu.clearTargets(nativeShadow);
    Programs::Draw draw{&vertex,&fragment,3,nativeShadow.width,nativeShadow.height,{}};
    draw.resident=&nativeShadow;
    gpu.draw(draw,r);
}
} // namespace tse::vk
