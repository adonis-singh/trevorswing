// MSM2 deferred tile classification and work queues, from the installed exe's own DXIL programs.
#pragma once
#include "vk_programs.h"
#include <array>

namespace tse::vk {
struct LightingPrograms {
    std::vector<uint32_t> halfFlags, tileFlags, workQueue, skinBlur, subsurface;
    std::vector<uint32_t> uberFlags,uberWorkQueues,uber;
    // GBuffer0 kinds0..5: Std, Skin, Cloth, Hair, DualAniso, Foliage; kind6 is Uber.
    // 2ab68c9 selects Subsurface instead of Skin for kind1 when RenderSettingsUser +1b6 is enabled.
    std::array<std::vector<uint32_t>, 6> apply;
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
// Original material lighting into caller-owned HDR/skin auxiliary images (UAV0..5); requires the exact scene
// globals/lookups/textures at their native bindings. Builds/consumes the queue without CPU readback. Skin's SSS
// downsample/blur remains a separate pass; this function leaves its auxiliary targets intact for that pass.
void applyLighting(Programs& gpu, const LightingPrograms& programs, LightingQueue& queue, uint32_t kind,
                   Programs::Resources inputs, bool subsurface=false);
// G-buffer outputs in graph PS order: T0 linear depth, T1 velocity, T2 normal/material kind, T3 albedo/material, T4.
void bindLightingGBuffer(Programs::Resources& inputs, Programs::Targets& gbuffer);

// Original Uber layout: four 32-bit shader masks in a 2x2 texel block per tile;
// eight append queues/counters reused for each batch (2ab6bc0..2ab72d0).
struct UberLightingQueue {
    std::unique_ptr<Programs::Targets> flags;
    std::array<std::unique_ptr<Programs::DeviceBuffer>,8> work,dispatch;
    UberLightingQueue(Programs& gpu,const LightingQueue& tiles);
};
void classifyUberLighting(Programs& gpu,const LightingPrograms& programs,LightingQueue& tiles,
                         UberLightingQueue& queue,Programs::Resources inputs,std::vector<uint32_t>& lookup);
// b2 is the original 48-byte MaterialToLightBatchCBuffer, including dispatch offset/bounds.
void buildUberLightingQueues(Programs& gpu,const LightingPrograms& programs,UberLightingQueue& queue,
                             std::array<uint32_t,12> batch,uint32_t groupsX,uint32_t groupsY);

// Native lighting/SSS targets, retained for the frame size. Skin's u0 diffuse is copied before the blur writes the
// final HDR image; its other UAVs are specular, mask, half, quarter and eighth colour. Shader #68 adds specular.
struct HeroLighting {
    LightingQueue queue;
    UberLightingQueue uber;
    std::array<std::unique_ptr<Programs::Targets>,6> outputs;
    std::unique_ptr<Programs::Targets> skinColour,hairMask,finalColour;
    HeroLighting(Programs& gpu,uint32_t width,uint32_t height,VkFormat hdr=VK_FORMAT_R16G16B16A16_SFLOAT);
};
// Caller supplies native scene bindings, including SkinSSSCBuffer b2 (16 B). G-buffer/queue/UAV/SSS bindings are
// generated here; no scene defaults, CPU queue counts, uploads or readbacks are introduced between the passes.
void lightHeroFrame(Programs& gpu,const LightingPrograms& programs,HeroLighting& lighting,
                    Programs::Targets& gbuffer,Programs::Resources scene,bool subsurface,
                    std::span<const std::vector<uint32_t>* const> materialPrograms={});
}  // namespace tse::vk
