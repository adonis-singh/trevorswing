#include "vk_msm2_composite.h"
#include <stdexcept>
namespace tse::vk {
void compositeHero(Programs& gpu, Programs::Surface& nativeHdr, Programs::Surface& nativeDepth,
                   Programs::Surface& worldHdr, Programs::Surface& worldDepth, bool reversedDepth) {
    if (worldHdr.format != VK_FORMAT_R16G16B16A16_SFLOAT || nativeDepth.format != VK_FORMAT_D32_SFLOAT ||
        worldDepth.format != nativeDepth.format || nativeHdr.width != worldHdr.width || nativeHdr.height != worldHdr.height ||
        nativeDepth.width != worldHdr.width || nativeDepth.height != worldHdr.height ||
        worldDepth.width != worldHdr.width || worldDepth.height != worldHdr.height)
        throw std::runtime_error("MSM2/GTA composition dimensions/formats differ");
    static const std::vector<uint32_t> program = {
#include "msm2_composite.comp.inc"
    };
    Programs::Resources r;
    r.pushConstants={worldHdr.width,worldHdr.height,uint32_t(reversedDepth)};
    r.residentImages={{{1,0},&nativeHdr},{{1,1},&nativeDepth},{{1,2},&worldDepth},
                      {{5,0},&worldHdr,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}};
    gpu.compute(program,(worldHdr.width*worldHdr.height+63)/64,r);
    // World fog/post effects now see the visible hero surface, also preserving occluded world depth.
    gpu.copySurface(nativeDepth,worldDepth);
}
}  // namespace tse::vk
