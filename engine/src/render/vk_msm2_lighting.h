// MSM2 deferred tile classification and work queues, from the installed exe's own DXIL programs.
#pragma once
#include "vk_programs.h"

namespace tse::vk {
struct LightingPrograms {
    std::vector<uint32_t> halfFlags, tileFlags, workQueue;
    LightingPrograms(const std::string& install, const std::string& cache);
};
// Reused across frames. Append counter doubles as DispatchIndirect {x,1,1}; queue entries are the original packed
// 8x8 tile/half/flags words, produced entirely on the GPU. Generate flags once; reuse queue per material kind.
struct LightingQueue {
    uint32_t width, height, tilesX, tilesY;
    std::unique_ptr<Programs::Targets> halfFlags, tileFlags;
    std::unique_ptr<Programs::DeviceBuffer> work, dispatch;
    LightingQueue(Programs& gpu, uint32_t width, uint32_t height);
};
// Inputs: world b6, materials t102, G-buffer0/1 t118/119. The half-res program owns material/SSR flag decisions;
// the tile program ORs each 4x4 half-res block plus bit128 from its one-pixel border (exe programs #622/#618).
void classifyLighting(Programs& gpu, const LightingPrograms& programs, LightingQueue& queue, Programs::Resources inputs);
// Original #620 append: mask is MiscIntCBuffer.m_C.x, usually 1 << the GBuffer0 lighting kind. No CPU count read.
void buildLightingQueue(Programs& gpu, const LightingPrograms& programs, LightingQueue& queue, uint32_t mask);
}  // namespace tse::vk
