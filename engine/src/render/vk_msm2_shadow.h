// GTA's existing sun/cloud shadow resolve on MSM2 hero depth, packed for its native lighting programs.
#pragma once
#include "vk_programs.h"
#include <array>

namespace tse::vk {
// Values from the GTA frame's Globals, with its current camera/TAA jitter. No coordinate conversion:
// both depth buffers use the GTA projection; the evaluator reconstructs GTA world positions.
struct HeroShadowFrame {
    std::array<float,4> eye,right,up,forward,projection;
    std::array<std::array<float,16>,4> cascades;
    std::array<float,4> shadowParams,cloudParams,fogParams;
};
static_assert(sizeof(HeroShadowFrame)==384);
// All images stay on the renderer's device. Only t99's low22 bits are written; no native ray tracer is implied.
void resolveHeroShadow(Programs& gpu,const HeroShadowFrame& frame,Programs::Surface& heroDepth,
                       Programs::Surface& gtaAtlas,Programs::Surface& gtaCloudNoise,Programs::Targets& nativeShadow);
} // namespace tse::vk
