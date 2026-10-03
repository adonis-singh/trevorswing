// Headless Vulkan deferred renderer for the imported world (offscreen, PNG output), porting GTA V's G-buffer,
// directional lighting, fog, exposure and tonemap shaders. See docs/engine/ARCHITECTURE.md and RENDER_VERIFICATION.md.
#pragma once
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "tse/cache.h"
#include "tse/lighting.h"
#include "tse/ped.h"
#include "tse/world.h"

namespace tse {

struct Camera {
    Vec3 eye, target;
    float vfovDeg;  // vertical field of view, as GTA's SET_CAM_FOV
    int width, height;
};

struct RenderStats {
    uint32_t entities, draws, decalDraws, triangles;
    float exposureEv, sceneLuminance;
    uint64_t gpuResidentBytes;  // streamed geometry and textures
    uint64_t uploadedBytes;     // streamed in by this frame
    uint32_t drawableEvictions, textureEvictions;  // cumulative
    uint32_t lights, lodLights;  // entity and LOD lights drawn (lights.h)
    uint32_t lightSprites;       // LOD light sprites drawn
    uint32_t entityCoronas, lodCoronas, coronas;  // corona records registered, and drawn after the main view's culling
};

// The renderer's Vulkan objects, for a presenter on the same device and queue (SDL's Vulkan renderer in tse_play):
// VkInstance, VkPhysicalDevice, VkDevice, and the family of the one graphics queue (queue index 0).
struct RenderDevice {
    void* instance;
    void* physicalDevice;
    void* device;
    uint32_t queueFamily;
};

class Renderer {
public:
    // instanceExtensions: what a window's presentation needs (SDL_Vulkan_GetInstanceExtensions); when given, the
    // device also enables VK_KHR_swapchain.
    Renderer(const Cache& cache, const std::unordered_set<std::string>& activeIplGroups, const std::vector<const char*>& instanceExtensions = {});
    ~Renderer();
    RenderDevice device() const;
    // The frame into the output image, a VkImage (R8G8B8A8_UNORM, cam.width x cam.height) returned as its handle,
    // left in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL for a presenter that samples it on the renderer's queue after
    // this call. Returns once the frame is submitted; the GPU work overlaps the next frame's draw list. The handle
    // changes only with the size.
    uint64_t present(const Camera& cam, const Conditions& cond, std::span<const SkinnedMesh> meshes);
    RenderStats render(const Camera& cam, const Conditions& cond, const std::string& pngPath);
    // Also draws world-space meshes (the posed player ped) with their drawables.tsc materials, into the view and
    // every shadow cascade.
    RenderStats render(const Camera& cam, const Conditions& cond, const std::string& pngPath, std::span<const SkinnedMesh> meshes);
    // The frame into `rgb` (width x height x 3 bytes, rows top down) instead of a PNG.
    RenderStats render(const Camera& cam, const Conditions& cond, std::vector<uint8_t>& rgb, std::span<const SkinnedMesh> meshes);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace tse
