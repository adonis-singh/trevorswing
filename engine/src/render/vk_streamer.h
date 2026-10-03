// GPU residency for the cache: drawable LOD geometry and textures are uploaded when a frame first needs them and
// evicted least-recently-used when a budget is exceeded. Only resources not used by the current frame are evicted, so
// a frame whose own working set exceeds the budget aborts. Host pages of uploaded ranges are released after the copy,
// so the process keeps only the world tables resident, not the 8 GB of drawables and textures.
#pragma once
#include <cstdint>
#include <map>
#include <unordered_map>
#include <vector>

#include "tse/cache.h"
#include "vk.h"

namespace tse {

struct StreamBudget {
    uint64_t vertexBytes = 2ull << 30, indexBytes = 512ull << 20, textureBytes = 6ull << 30;
};

struct StreamStats {
    uint64_t vertexBytes, indexBytes, textureBytes;         // resident now
    uint32_t drawablesResident, texturesResident;
    uint64_t loadedBytes, evictedBytes;                      // cumulative
    uint32_t drawableLoads, textureLoads, drawableEvictions, textureEvictions;
};

// Placement of one geometry in the shared vertex and index buffers.
struct GeomPlace {
    uint32_t firstIndex;
    int32_t vertexOffset;
};

class Streamer {
public:
    static constexpr uint32_t kMaxTextures = 1u << 16;

    Streamer(vk::Context& ctx, const Cache& cache, StreamBudget budget);
    ~Streamer();

    void beginFrame();
    // Placements for every geometry of the drawable's LOD models, in model then geometry order.
    const std::vector<GeomPlace>& drawable(uint32_t drawable, int lod);
    // Bindless slot of a textures.tsc index.
    uint32_t texture(uint32_t tex);
    // Bindless slot of an fxtextures.tsc index.
    uint32_t fxTexture(uint32_t tex);
    // Borrowed on this device; marks it used by the current frame. endFrame completes its pending upload.
    const vk::Image& fxImage(uint32_t tex);
    // Bindless slot of a cloudhats.tsc texture index.
    uint32_t hatTexture(uint32_t tex);
    // Submits pending uploads and waits for them.
    void endFrame();

    StreamStats stats() const;
    VkBuffer vertexBuffer() const { return vbuf_.buf; }
    VkBuffer indexBuffer() const { return ibuf_.buf; }
    VkDescriptorSetLayout textureSetLayout() const { return setLayout_; }
    VkDescriptorSet textureSet() const { return set_; }

private:
    // First-fit allocator over [0, capacity) in elements.
    struct Ranges {
        std::map<uint64_t, uint64_t> free;  // offset -> size
        explicit Ranges(uint64_t capacity) { free[0] = capacity; }
        bool alloc(uint64_t n, uint64_t& off);
        void release(uint64_t off, uint64_t n);
    };
    struct GeomEntry {
        uint64_t vStart, vCount, iStart, iCount;
        std::vector<GeomPlace> places;
        uint64_t lastUse;
    };
    struct TexEntry {
        vk::Image image;
        uint32_t slot;
        uint64_t lastUse;
    };
    static constexpr uint32_t kFxKey = 1u << 31;   // tex_ key bit of fxtextures.tsc entries
    static constexpr uint32_t kHatKey = 1u << 30;  // tex_ key bit of cloudhats.tsc entries

    void loadDrawable(uint32_t key, GeomEntry& e);
    void loadTexture(uint32_t tex, TexEntry& e);
    uint8_t* stage(uint64_t bytes, uint64_t& off);  // space in the staging buffer, flushing if full
    void flush();
    template <class Map>
    bool evictOne(Map& m);

    vk::Context& ctx_;
    const Cache& cache_;
    StreamBudget budget_;
    std::span<const fmt::Drawable> drawables_;
    std::span<const fmt::Model> models_;
    std::span<const fmt::Geom> geoms_;
    std::span<const fmt::Vertex> vertices_;
    std::span<const uint16_t> indices_;
    std::span<const fmt::Texture> textures_, fxTextures_, hatTextures_;
    std::span<const uint8_t> texdata_, fxTexdata_, hatTexdata_;

    vk::Buffer vbuf_, ibuf_, staging_;
    Ranges vRanges_, iRanges_;
    uint64_t textureBytes_ = 0, vertexBytes_ = 0, indexBytes_ = 0;
    std::unordered_map<uint32_t, GeomEntry> geom_;
    std::unordered_map<uint32_t, TexEntry> tex_;
    std::vector<uint32_t> freeSlots_;
    uint64_t frame_ = 0;

    VkCommandBuffer cb_ = VK_NULL_HANDLE;
    uint64_t stageUsed_ = 0;
    std::vector<VkDescriptorImageInfo> pendingInfo_;
    std::vector<uint32_t> pendingSlot_;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;

    uint64_t loadedBytes_ = 0, evictedBytes_ = 0;
    uint32_t drawableLoads_ = 0, textureLoads_ = 0, drawableEvictions_ = 0, textureEvictions_ = 0;
};

}  // namespace tse
