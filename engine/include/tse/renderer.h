// Headless Vulkan deferred renderer for the imported world (offscreen, PNG output), porting GTA V's G-buffer,
// directional lighting, fog, exposure and tonemap shaders. See docs/engine/ARCHITECTURE.md and RENDER_VERIFICATION.md.
#pragma once
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "tse/cache.h"
#include "tse/render_device.h"
#include "tse/lighting.h"
#include "tse/ped.h"
#include "tse/world.h"

namespace msm2 { struct SuitLook; struct Vec3; namespace pose { class Rig; struct Pose; struct Matrix; class SuitPose; } }
namespace tse {

struct Camera {
    Vec3 eye, target;
    float vfovDeg;  // vertical field of view, as GTA's SET_CAM_FOV
    int width, height;
    Vec3 up{0,0,1};  // supplied camera up in GTA axes; preserves native roll, world Z for static look-at callers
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
    uint32_t nativeCharacterDraws = 0;  // meshes actually recorded through the installed MSM2 programs
    uint64_t nativePipelineBuilds = 0;  // native pipelines built by this frame, including first suit use
    uint64_t nativeTextureUploads = 0;  // static native textures uploaded; warm/resize frames must reuse them
    uint64_t nativeBufferAllocations = 0;  // transient host buffers acquired from driver, after fence-safe recycling
    uint32_t sceneSamples = 0, obscuranceSteps = 0;  // present:1/1; snapshot render:8/32
    uint32_t nativeWebDraws = 0;  // native procedural core meshes actually recorded this frame
    uint32_t nativeWebRebuilds = 0, nativeWebHistoryDraws = 0;  // native key misses/prior streams this draw
    uint32_t nativeConeDraws = 0;  // installed cone meshes skinned from the supplied native joint snapshot
    uint32_t nativeShadowDraws = 0; // suit mesh/cascade draws into the GTA atlas, once per scene frame
    uint32_t nativeSuitCacheEntries = 0, nativeSuitCacheHit = 0; // bounded resident suit owners, actual selection hit
};

// Immutable native rope snapshot for this frame (MSM2 world axes). Identity is
// the rope handle including generation; +2c/+83c points, +864 radius, +870 tile,
// +840!=0 linear. Caller retains the span until the render call returns.
struct NativeWebKnots {
    uint32_t flags;  // Rope +878
    // +87c..89c: intervals, XY scales, Z scales, fade distance, start/end offsets.
    std::array<float,9> values;
    uint32_t modelCount;  // Rope +8a0; zero means its render list was not installed
    uint64_t listAssetId = 0;  // installed RopeManagerData.KnotListConfig; required for a nonempty list
};
struct NativeWeb {
    uint32_t identity;
    std::span<const msm2::Vec3> points;
    float radius,tileDistance;
    bool linear;
    std::optional<NativeWebKnots> knots{};
};

// A published native splat model, separate from the rope's lifetime. Model-space
// joints are in the installed Model::joints order, after native JointFrame/Submit;
// the renderer applies inverse bind only. sceneObject is the published 320-byte
// SceneObject2b122f0 numeric record (world/colour/fade/mode), not native pointers.
// Missing snapshots never imply bind pose or default object/shader fields.
struct NativeWebCone {
    uint32_t identity;  // splat handle including generation
    uint64_t modelAssetId;
    std::span<const msm2::pose::Matrix> current, previous;
    std::array<float,16> actor, previousActor;
    std::span<const uint8_t> sceneObject;
};

// Native graph poses and the traversal's current/prior placement. All matrices use MSM2 row vectors/metres.
// Pointers must remain valid for this call; simulation owns binding/cloth/prior
// part matrices. Renderer retains only GPU suit assets and consumes before inverse bind.
struct NativeCharacter {
    const msm2::pose::Rig* rig;
    const msm2::pose::Pose* pose;
    const msm2::pose::Pose* previous;
    std::array<float,16> actor, previousActor;
    const msm2::SuitLook* look;
    float deltaTime;  // actual simulation step, including recording playback
    std::span<const NativeWeb> webs{};
    const msm2::pose::SuitPose* suit{};
    std::span<const NativeWebCone> cones{};
};

class Renderer {
public:
    // instanceExtensions: what a window's presentation needs (SDL_Vulkan_GetInstanceExtensions); when given, the
    // device also enables VK_KHR_swapchain. A sharedDevice from GraphicsDevice instead
    // reuses its device/queue; its owner must outlive Renderer and all submitted work.
    // Shared device and native presentation submissions must be externally serialized.
    Renderer(const Cache& cache, const std::unordered_set<std::string>& activeIplGroups,
             const std::vector<const char*>& instanceExtensions = {}, const std::string& msm2Dir = {},
             const RenderDevice* sharedDevice = nullptr);
    ~Renderer();
    RenderDevice device() const;
    // The frame into the output image, a VkImage (R8G8B8A8_UNORM, cam.width x cam.height) returned as its handle,
    // left in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL for a presenter that samples it on the renderer's queue after
    // this call. Returns once the frame is submitted; the GPU work overlaps the next frame's draw list. The handle
    // changes only with the size. Live presentation records one unjittered scene/AO sample; temporal history
    // reprojection remains unported. Offscreen render retains the static-view 8-sample/32-step reference.
    uint64_t present(const Camera& cam, const Conditions& cond, std::span<const SkinnedMesh> meshes,
                     const NativeCharacter* character = nullptr);
    const RenderStats& lastStats() const;  // present()'s draw evidence, without a readback
    RenderStats render(const Camera& cam, const Conditions& cond, const std::string& pngPath);
    // Also draws world-space meshes (the posed player ped) with their drawables.tsc materials, into the view and
    // every shadow cascade.
    RenderStats render(const Camera& cam, const Conditions& cond, const std::string& pngPath,
                       std::span<const SkinnedMesh> meshes, const NativeCharacter* character = nullptr);
    // The frame into `rgb` (width x height x 3 bytes, rows top down) instead of a PNG.
    RenderStats render(const Camera& cam, const Conditions& cond, std::vector<uint8_t>& rgb,
                       std::span<const SkinnedMesh> meshes, const NativeCharacter* character = nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace tse
