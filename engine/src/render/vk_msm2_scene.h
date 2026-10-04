// GPU layout bridge for actual GTA reflection and local-light inputs to MSM2's original lighting programs.
#pragma once
#include "vk_programs.h"
#include "msm2_hero.h"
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

// Scene data shared by every suit part. Static lookup buffers/textures are uploaded once; frame values are
// derived from GTA's real light list and camera. The absent Manhattan grids use native environment fallback.
class HeroScene {
public:
    HeroScene(Programs& programs,const msm2::assets::Archives& archives,const std::string& install);
    void prepare(const LightingConstants& lighting,const Camera& camera,const Conditions& conditions,
                 uint32_t frame,std::span<const DeferredLight> lights,float deltaTime);
    Programs::Resources bindings(const std::array<uint32_t,152>& viewport,HeroEnvironment& environment,
                                 HeroLightLookup& lookup,Programs::Surface& gtaAo,Programs::Surface& gtaAtlas,
                                 Programs::Surface& gtaCloud);
    // Before the atlas pass: source globals without sampling the atlas being written.
    Programs::Resources casterBindings(const std::array<uint32_t,152>& viewport);
    std::span<const std::array<uint32_t,4>> bounds() const { return bounds_; }
private:
    Programs& programs_;
    Programs::Resources static_;
    std::vector<std::unique_ptr<Programs::DeviceBuffer>> buffers_;
    std::vector<std::unique_ptr<Programs::Texture>> textures_;
    std::vector<uint32_t> viewport_,world_,kernel_,lights_;
    std::vector<std::array<uint32_t,4>> bounds_;
};
} // namespace tse::vk
