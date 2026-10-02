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

class Renderer {
public:
    Renderer(const Cache& cache, const std::unordered_set<std::string>& activeIplGroups);
    ~Renderer();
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
