// Headless Vulkan renderer for the imported world (offscreen, PNG output). Placeholder lighting; see ARCHITECTURE.md.
#pragma once
#include <memory>
#include <string>
#include <unordered_set>

#include "tse/cache.h"
#include "tse/world.h"

namespace tse {

struct Camera {
    Vec3 eye, target;
    float vfovDeg;  // vertical field of view, as GTA's SET_CAM_FOV
    int width, height;
};

struct RenderStats {
    uint32_t entities, draws, blendedDraws, triangles;
};

class Renderer {
public:
    Renderer(const Cache& cache, const std::unordered_set<std::string>& activeIplGroups);
    ~Renderer();
    RenderStats render(const Camera& cam, const std::string& pngPath);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace tse
