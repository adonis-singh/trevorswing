#include "vk_streamer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tse {

static bool isBlockCompressed(uint32_t f) { return f >= VK_FORMAT_BC1_RGB_UNORM_BLOCK && f <= VK_FORMAT_BC7_SRGB_BLOCK; }

static uint32_t blockBytes(uint32_t f) {
    return (f == VK_FORMAT_BC1_RGBA_UNORM_BLOCK || f == VK_FORMAT_BC1_RGBA_SRGB_BLOCK || f == VK_FORMAT_BC1_RGB_UNORM_BLOCK ||
            f == VK_FORMAT_BC4_UNORM_BLOCK)
               ? 8
               : 16;
}

static uint32_t pixelBytes(uint32_t f) {
    switch (f) {
        case VK_FORMAT_R8_UNORM: return 1;
        case VK_FORMAT_R8G8_UNORM:
        case VK_FORMAT_R16_UNORM:
        case VK_FORMAT_R16_SFLOAT:
        case VK_FORMAT_R5G6B5_UNORM_PACK16: return 2;
        case VK_FORMAT_R16G16B16A16_UNORM:
        case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
        default: return 4;
    }
}

bool Streamer::Ranges::alloc(uint64_t n, uint64_t& off) {
    if (n == 0) {
        off = 0;
        return true;
    }
    for (auto it = free.begin(); it != free.end(); ++it)
        if (it->second >= n) {
            off = it->first;
            uint64_t rest = it->second - n;
            free.erase(it);
            if (rest) free[off + n] = rest;
            return true;
        }
    return false;
}

void Streamer::Ranges::release(uint64_t off, uint64_t n) {
    if (n == 0) return;
    auto next = free.lower_bound(off);
    if (next != free.end() && off + n == next->first) {
        n += next->second;
        next = free.erase(next);
    }
    if (next != free.begin()) {
        auto prev = std::prev(next);
        if (prev->first + prev->second == off) {
            prev->second += n;
            return;
        }
    }
    free[off] = n;
}

Streamer::Streamer(vk::Context& ctx, const Cache& cache, StreamBudget budget)
    : ctx_(ctx),
      cache_(cache),
      budget_(budget),
      drawables_(cache.drawables.get<fmt::Drawable>("drawables")),
      models_(cache.drawables.get<fmt::Model>("models")),
      geoms_(cache.drawables.get<fmt::Geom>("geoms")),
      vertices_(cache.drawables.get<fmt::Vertex>("vertices")),
      indices_(cache.drawables.get<uint16_t>("indices")),
      textures_(cache.textures.get<fmt::Texture>("textures")),
      fxTextures_(cache.fxtextures.get<fmt::Texture>("textures")),
      hatTextures_(cache.cloudhats.get<fmt::Texture>("textures")),
      texdata_(cache.textures.bytes("texdata")),
      fxTexdata_(cache.fxtextures.bytes("texdata")),
      hatTexdata_(cache.cloudhats.bytes("texdata")),
      vRanges_(budget.vertexBytes / sizeof(fmt::Vertex)),
      iRanges_(budget.indexBytes / 2) {
    vbuf_ = ctx.buffer(budget.vertexBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    ibuf_ = ctx.buffer(budget.indexBytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    staging_ = ctx.buffer(256ull << 20, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    for (uint32_t s = kMaxTextures; s-- > 0;) freeSlots_.push_back(s);

    VkDescriptorSetLayoutBinding bind{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxTextures,
                                      VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorBindingFlags bflags = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT |
                                      VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;
    VkDescriptorSetLayoutBindingFlagsCreateInfo bfi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
    bfi.bindingCount = 1;
    bfi.pBindingFlags = &bflags;
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.pNext = &bfi;
    lci.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    lci.bindingCount = 1;
    lci.pBindings = &bind;
    VK(vkCreateDescriptorSetLayout(ctx.dev, &lci, nullptr, &setLayout_));
    VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxTextures};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    dpi.maxSets = 1;
    dpi.poolSizeCount = 1;
    dpi.pPoolSizes = &size;
    VK(vkCreateDescriptorPool(ctx.dev, &dpi, nullptr, &pool_));
    VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool = pool_;
    dai.descriptorSetCount = 1;
    dai.pSetLayouts = &setLayout_;
    VK(vkAllocateDescriptorSets(ctx.dev, &dai, &set_));
}

Streamer::~Streamer() {
    vkDeviceWaitIdle(ctx_.dev);
    for (auto& [k, e] : tex_) ctx_.destroy(e.image);
    vkDestroyDescriptorPool(ctx_.dev, pool_, nullptr);
    vkDestroyDescriptorSetLayout(ctx_.dev, setLayout_, nullptr);
    ctx_.destroy(vbuf_);
    ctx_.destroy(ibuf_);
    ctx_.destroy(staging_);
}

void Streamer::beginFrame() { frame_++; }

const std::vector<GeomPlace>& Streamer::drawable(uint32_t d, int lod) {
    uint32_t key = d * 4 + static_cast<uint32_t>(lod);
    auto it = geom_.find(key);
    if (it == geom_.end()) {
        it = geom_.emplace(key, GeomEntry{}).first;
        it->second.lastUse = frame_;
        loadDrawable(key, it->second);
    }
    it->second.lastUse = frame_;
    return it->second.places;
}

uint32_t Streamer::texture(uint32_t t) {
    auto it = tex_.find(t);
    if (it == tex_.end()) {
        it = tex_.emplace(t, TexEntry{}).first;
        it->second.lastUse = frame_;
        loadTexture(t, it->second);
    }
    it->second.lastUse = frame_;
    return it->second.slot;
}

uint32_t Streamer::fxTexture(uint32_t t) { return texture(t | kFxKey); }
const vk::Image& Streamer::fxImage(uint32_t t) {
    fxTexture(t);
    return tex_.at(t | kFxKey).image;
}

uint32_t Streamer::hatTexture(uint32_t t) { return texture(t | kHatKey); }

template <class Map>
bool Streamer::evictOne(Map& m) {
    auto victim = m.end();
    // not used by this frame nor the previous one, which may still be on the GPU (the renderer's 2 frames in flight)
    for (auto it = m.begin(); it != m.end(); ++it)
        if (it->second.lastUse + 1 < frame_ && (victim == m.end() || it->second.lastUse < victim->second.lastUse)) victim = it;
    if (victim == m.end()) return false;
    if constexpr (std::is_same_v<typename Map::mapped_type, GeomEntry>) {
        auto& e = victim->second;
        vRanges_.release(e.vStart, e.vCount);
        iRanges_.release(e.iStart, e.iCount);
        vertexBytes_ -= e.vCount * sizeof(fmt::Vertex), indexBytes_ -= e.iCount * 2;
        evictedBytes_ += e.vCount * sizeof(fmt::Vertex) + e.iCount * 2;
        drawableEvictions_++;
    } else {
        auto& e = victim->second;
        textureBytes_ -= e.image.bytes;
        evictedBytes_ += e.image.bytes;
        ctx_.destroy(e.image);
        freeSlots_.push_back(e.slot);
        textureEvictions_++;
    }
    m.erase(victim);
    return true;
}

uint8_t* Streamer::stage(uint64_t bytes, uint64_t& off) {
    if (bytes > staging_.size) fatal("upload of " + std::to_string(bytes) + " bytes exceeds the staging buffer");
    if (stageUsed_ + bytes > staging_.size) flush();
    if (!cb_) cb_ = ctx_.begin();
    off = stageUsed_;
    stageUsed_ = (stageUsed_ + bytes + 15) & ~uint64_t(15);
    return static_cast<uint8_t*>(staging_.mapped) + off;
}

void Streamer::flush() {
    if (cb_) ctx_.submitWait(cb_);
    cb_ = VK_NULL_HANDLE;
    stageUsed_ = 0;
}

void Streamer::endFrame() {
    flush();
    if (pendingSlot_.empty()) return;
    std::vector<VkWriteDescriptorSet> writes(pendingSlot_.size(), {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET});
    for (size_t i = 0; i < writes.size(); i++) {
        writes[i].dstSet = set_;
        writes[i].dstBinding = 0;
        writes[i].dstArrayElement = pendingSlot_[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[i].pImageInfo = &pendingInfo_[i];
    }
    vkUpdateDescriptorSets(ctx_.dev, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    pendingSlot_.clear();
    pendingInfo_.clear();
}

void Streamer::loadDrawable(uint32_t key, GeomEntry& e) {
    const auto& d = drawables_[key / 4];
    int lod = key % 4;
    std::vector<uint32_t> gl;
    for (uint32_t mi = d.modelStart[lod]; mi < d.modelStart[lod] + d.modelCount[lod]; mi++)
        for (uint32_t gi = models_[mi].geomStart; gi < models_[mi].geomStart + models_[mi].geomCount; gi++) gl.push_back(gi);
    e.vCount = e.iCount = 0;
    for (uint32_t gi : gl) {
        e.vCount += geoms_[gi].vertexCount;
        e.iCount += geoms_[gi].indexCount;
    }
    while (!vRanges_.alloc(e.vCount, e.vStart))
        if (!evictOne(geom_)) fatal("vertex budget exhausted by the current frame");
    while (!iRanges_.alloc(e.iCount, e.iStart))
        if (!evictOne(geom_)) fatal("index budget exhausted by the current frame");
    uint64_t v = e.vStart, i = e.iStart;
    for (uint32_t gi : gl) {
        const auto& g = geoms_[gi];
        e.places.push_back({static_cast<uint32_t>(i), static_cast<int32_t>(v)});
        const fmt::Vertex* vs = &vertices_[g.vertexStart];
        uint64_t vb = uint64_t(g.vertexCount) * sizeof(fmt::Vertex), so;
        std::memcpy(stage(vb, so), vs, vb);
        VkBufferCopy c{so, v * sizeof(fmt::Vertex), vb};
        vkCmdCopyBuffer(cb_, staging_.buf, vbuf_.buf, 1, &c);
        cache_.drawables.release(vs, vb);
        const uint16_t* is = &indices_[g.indexStart];
        uint64_t ib = uint64_t(g.indexCount) * 2;
        std::memcpy(stage(ib, so), is, ib);
        c = {so, i * 2, ib};
        vkCmdCopyBuffer(cb_, staging_.buf, ibuf_.buf, 1, &c);
        cache_.drawables.release(is, ib);
        v += g.vertexCount;
        i += g.indexCount;
    }
    vertexBytes_ += e.vCount * sizeof(fmt::Vertex), indexBytes_ += e.iCount * 2;
    loadedBytes_ += e.vCount * sizeof(fmt::Vertex) + e.iCount * 2;
    drawableLoads_++;
}

void Streamer::loadTexture(uint32_t key, TexEntry& e) {
    bool fx = key & kFxKey, hat = key & kHatKey;
    const CacheFile& file = fx ? cache_.fxtextures : hat ? cache_.cloudhats : cache_.textures;
    const auto& t = (fx ? fxTextures_ : hat ? hatTextures_ : textures_)[key & ~(kFxKey | kHatKey)];
    uint32_t maxMips = 1 + static_cast<uint32_t>(std::floor(std::log2(std::max(t.width, t.height))));
    if (t.mips > maxMips) fatal(std::string("texture ") + file.str(t.name) + " has too many mips");
    while (textureBytes_ + t.size > budget_.textureBytes)
        if (!evictOne(tex_)) fatal("texture budget exhausted by the current frame");
    if (freeSlots_.empty()) fatal("out of bindless texture slots");
    VkComponentMapping sw{static_cast<VkComponentSwizzle>(t.swizzle & 0xFF), static_cast<VkComponentSwizzle>((t.swizzle >> 8) & 0xFF),
                          static_cast<VkComponentSwizzle>((t.swizzle >> 16) & 0xFF), static_cast<VkComponentSwizzle>(t.swizzle >> 24)};
    e.image = ctx_.image(static_cast<VkFormat>(t.vkFormat), t.width, t.height, t.mips, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT, sw);
    textureBytes_ += e.image.bytes;
    e.slot = freeSlots_.back();
    freeSlots_.pop_back();

    uint64_t so;
    const uint8_t* src = (fx ? fxTexdata_ : hat ? hatTexdata_ : texdata_).data() + t.offset;
    std::memcpy(stage(t.size, so), src, t.size);
    file.release(src, t.size);
    std::vector<VkBufferImageCopy> regions;
    uint64_t off = so;
    bool bc = isBlockCompressed(t.vkFormat);
    for (uint32_t m = 0; m < t.mips; m++) {
        uint32_t w = std::max(1u, t.width >> m), h = std::max(1u, t.height >> m);
        VkBufferImageCopy r{};
        r.bufferOffset = off;
        r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1};
        r.imageExtent = {w, h, 1};
        regions.push_back(r);
        off += bc ? uint64_t((w + 3) / 4) * ((h + 3) / 4) * blockBytes(t.vkFormat) : uint64_t(w) * h * pixelBytes(t.vkFormat);
    }
    if (off - so != t.size) fatal(std::string("texture ") + file.str(t.name) + " mip sizes do not add up");
    vk::transition(cb_, e.image.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdCopyBufferToImage(cb_, staging_.buf, e.image.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());
    vk::transition(cb_, e.image.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    pendingSlot_.push_back(e.slot);
    pendingInfo_.push_back({VK_NULL_HANDLE, e.image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
    loadedBytes_ += t.size;
    textureLoads_++;
}

StreamStats Streamer::stats() const {
    StreamStats s{};
    s.vertexBytes = vertexBytes_;
    s.indexBytes = indexBytes_;
    s.textureBytes = textureBytes_;
    s.drawablesResident = static_cast<uint32_t>(geom_.size());
    s.texturesResident = static_cast<uint32_t>(tex_.size());
    s.loadedBytes = loadedBytes_;
    s.evictedBytes = evictedBytes_;
    s.drawableLoads = drawableLoads_;
    s.textureLoads = textureLoads_;
    s.drawableEvictions = drawableEvictions_;
    s.textureEvictions = textureEvictions_;
    return s;
}

}  // namespace tse
