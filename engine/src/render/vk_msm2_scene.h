// GPU layout bridge for actual GTA reflection and local-light inputs to MSM2's original lighting programs.
#pragma once
#include "vk_programs.h"
#include <array>

namespace tse::vk {
class HeroEnvironment {
public:
    HeroEnvironment(Context& context,uint32_t side,uint32_t mips);
    ~HeroEnvironment();
    HeroEnvironment(const HeroEnvironment&)=delete;
    HeroEnvironment& operator=(const HeroEnvironment&)=delete;
    // In the caller's frame batch: no image upload/readback/submission. Source must already contain GTA's mips.
    void record(Programs& programs,Programs::Surface& gtaReflection);
    Programs::Surface cube,array;  // t58 and t60 views of the same image, MSM2 axes
    const Image& image() const { return image_; }
    uint32_t mips() const { return image_.mips; }
private:
    Context& context_;
    Image image_;
    std::vector<Programs::Surface> levels_;
};
class HeroLightLookup {
public:
    HeroLightLookup(Context& context,uint32_t width,uint32_t height,uint32_t maximumLights);
    ~HeroLightLookup();
    HeroLightLookup(const HeroLightLookup&)=delete;
    HeroLightLookup& operator=(const HeroLightLookup&)=delete;
    // Bounds are half-open tile rectangles. Capacity is persistent; only active native words are generated.
    void record(Programs& programs,std::span<const std::array<uint32_t,4>> bounds);
    Programs::Surface lookup;  // t71, sampled as R32_UINT texture2DArray
    const Image& image() const { return image_; }
    uint32_t capacity() const { return capacity_; }
private:
    Context& context_;
    Image image_;
    uint32_t capacity_;
};
} // namespace tse::vk
