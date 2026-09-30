#include "tse/renderer.h"

#include <vulkan/vulkan.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace tse {

static const uint32_t kVertSpv[] = {
#include "world.vert.inc"
};
static const uint32_t kFragSpv[] = {
#include "world.frag.inc"
};

#define VK(x)                                                                              \
    do {                                                                                   \
        VkResult r_ = (x);                                                                 \
        if (r_ != VK_SUCCESS) fatal(std::string(#x) + " failed: " + std::to_string(r_)); \
    } while (0)

static uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

namespace {

struct DrawData {
    float row[12];
    uint32_t texture, flags;  // flags: DrawFlag bits, tint palette row in bits 8..15
    float alphaRef;
    uint32_t palette;  // tint palette texture slot
};

namespace DrawFlag {
constexpr uint32_t AlphaTest = 1, VertexAlpha = 2, TintCol0 = 4, TintCol1 = 8, VertexColour = 16, Water = 32;
}
static_assert(sizeof(DrawData) == 64);

struct PushConstants {
    float viewProj[16];
    float camPos[4];
    float sunDir[4];
};

struct Buffer {
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

enum class MatClass : uint8_t { Opaque, Cutout, Decal, Alpha, Skip };

}  // namespace

struct Renderer::Impl {
    const Cache& cache;
    WorldView world;
    std::span<const fmt::Drawable> drawables;
    std::span<const fmt::Model> models;
    std::span<const fmt::Geom> geoms;
    std::span<const fmt::Material> materials;
    std::span<const fmt::Param> params;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};

    Buffer vbuf, ibuf, staging;
    std::vector<VkDeviceMemory> imageBlocks;
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<uint32_t> matTexture;  // per material: GPU texture slot or ~0
    std::vector<uint32_t> matPalette;  // per material: tint palette slot or ~0
    std::vector<uint32_t> matFlags;
    std::vector<MatClass> matClass;
    std::vector<float> matAlphaRef;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkPipelineLayout pipeLayout = VK_NULL_HANDLE;
    VkPipeline pipeOpaque = VK_NULL_HANDLE, pipeBlend = VK_NULL_HANDLE;
    static constexpr VkFormat kColor = VK_FORMAT_R8G8B8A8_SRGB, kDepth = VK_FORMAT_D32_SFLOAT;

    Impl(const Cache& c, const std::unordered_set<std::string>& ipl)
        : cache(c),
          world(c, ipl),
          drawables(c.drawables.get<fmt::Drawable>("drawables")),
          models(c.drawables.get<fmt::Model>("models")),
          geoms(c.drawables.get<fmt::Geom>("geoms")),
          materials(c.drawables.get<fmt::Material>("materials")),
          params(c.drawables.get<fmt::Param>("params")) {
        initDevice();
        staging = makeBuffer(512ull << 20, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        auto t0 = std::chrono::steady_clock::now();
        uploadGeometry();
        classifyMaterials();
        uploadTextures();
        createPipelines();
        double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("renderer: uploaded %.2f GiB geometry, %zu textures in %.1f s\n", (vbuf.size + ibuf.size) / 1073741824.0, images.size(), s);
    }

    ~Impl() {
        vkDeviceWaitIdle(dev);
        vkDestroyPipeline(dev, pipeOpaque, nullptr);
        vkDestroyPipeline(dev, pipeBlend, nullptr);
        vkDestroyPipelineLayout(dev, pipeLayout, nullptr);
        vkDestroyDescriptorPool(dev, descPool, nullptr);
        vkDestroyDescriptorSetLayout(dev, setLayout, nullptr);
        vkDestroySampler(dev, sampler, nullptr);
        for (auto v : views) vkDestroyImageView(dev, v, nullptr);
        for (auto i : images) vkDestroyImage(dev, i, nullptr);
        for (auto m : imageBlocks) vkFreeMemory(dev, m, nullptr);
        for (Buffer* b : {&vbuf, &ibuf, &staging}) destroy(*b);
        vkDestroyCommandPool(dev, pool, nullptr);
        vkDestroyDevice(dev, nullptr);
        vkDestroyInstance(instance, nullptr);
    }

    void initDevice() {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "trevorswing";
        app.apiVersion = VK_API_VERSION_1_3;
        VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ici.pApplicationInfo = &app;
        const char* layer = "VK_LAYER_KHRONOS_validation";
        if (std::getenv("TSE_VALIDATION")) {
            ici.enabledLayerCount = 1;
            ici.ppEnabledLayerNames = &layer;
        }
        VK(vkCreateInstance(&ici, nullptr, &instance));
        uint32_t n = 0;
        vkEnumeratePhysicalDevices(instance, &n, nullptr);
        std::vector<VkPhysicalDevice> devs(n);
        vkEnumeratePhysicalDevices(instance, &n, devs.data());
        // The discrete GPU with the most device-local memory (the RTX 5090 on this machine).
        VkDeviceSize best = 0;
        for (auto d : devs) {
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceProperties(d, &p);
            VkPhysicalDeviceMemoryProperties mp;
            vkGetPhysicalDeviceMemoryProperties(d, &mp);
            VkDeviceSize local = 0;
            for (uint32_t i = 0; i < mp.memoryHeapCount; i++)
                if (mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) local = std::max(local, mp.memoryHeaps[i].size);
            if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && local > best) {
                best = local;
                phys = d;
            }
        }
        if (!phys) fatal("no discrete Vulkan GPU");
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(phys, &props);
        std::printf("renderer: %s\n", props.deviceName);
        vkGetPhysicalDeviceMemoryProperties(phys, &memProps);

        vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, nullptr);
        std::vector<VkQueueFamilyProperties> qf(n);
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, qf.data());
        queueFamily = UINT32_MAX;
        for (uint32_t i = 0; i < n; i++)
            if (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                queueFamily = i;
                break;
            }
        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qci.queueFamilyIndex = queueFamily;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;

        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        f13.dynamicRendering = VK_TRUE;
        f13.synchronization2 = VK_TRUE;
        VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        f12.pNext = &f13;
        f12.descriptorIndexing = VK_TRUE;
        f12.runtimeDescriptorArray = VK_TRUE;
        f12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
        f12.descriptorBindingPartiallyBound = VK_TRUE;
        f12.descriptorBindingVariableDescriptorCount = VK_TRUE;
        VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        f2.pNext = &f12;
        f2.features.multiDrawIndirect = VK_TRUE;
        f2.features.drawIndirectFirstInstance = VK_TRUE;
        f2.features.textureCompressionBC = VK_TRUE;
        f2.features.samplerAnisotropy = VK_TRUE;
        VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dci.pNext = &f2;
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        VK(vkCreateDevice(phys, &dci, nullptr, &dev));
        vkGetDeviceQueue(dev, queueFamily, 0, &queue);
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = queueFamily;
        VK(vkCreateCommandPool(dev, &pci, nullptr, &pool));
    }

    uint32_t memType(uint32_t bits, VkMemoryPropertyFlags want) {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++)
            if ((bits & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & want) == want) return i;
        fatal("no suitable memory type");
    }

    Buffer makeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props) {
        Buffer b;
        b.size = size;
        VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bci.size = size;
        bci.usage = usage;
        VK(vkCreateBuffer(dev, &bci, nullptr, &b.buf));
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(dev, b.buf, &req);
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mai.allocationSize = req.size;
        mai.memoryTypeIndex = memType(req.memoryTypeBits, props);
        VK(vkAllocateMemory(dev, &mai, nullptr, &b.mem));
        VK(vkBindBufferMemory(dev, b.buf, b.mem, 0));
        if (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) VK(vkMapMemory(dev, b.mem, 0, VK_WHOLE_SIZE, 0, &b.mapped));
        return b;
    }

    void destroy(Buffer& b) {
        if (b.mapped) vkUnmapMemory(dev, b.mem);
        vkDestroyBuffer(dev, b.buf, nullptr);
        vkFreeMemory(dev, b.mem, nullptr);
        b = {};
    }

    VkCommandBuffer beginCmd() {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        VkCommandBuffer cb;
        VK(vkAllocateCommandBuffers(dev, &ai, &cb));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK(vkBeginCommandBuffer(cb, &bi));
        return cb;
    }

    void submitWait(VkCommandBuffer cb) {
        VK(vkEndCommandBuffer(cb));
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cb;
        VK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
        VK(vkQueueWaitIdle(queue));
        vkFreeCommandBuffers(dev, pool, 1, &cb);
    }

    // Copies a large host range into a device buffer through the staging buffer.
    void uploadBuffer(Buffer& dst, const uint8_t* src, VkDeviceSize size) {
        for (VkDeviceSize off = 0; off < size; off += staging.size) {
            VkDeviceSize n = std::min(staging.size, size - off);
            std::memcpy(staging.mapped, src + off, n);
            VkCommandBuffer cb = beginCmd();
            VkBufferCopy bc{0, off, n};
            vkCmdCopyBuffer(cb, staging.buf, dst.buf, 1, &bc);
            submitWait(cb);
        }
    }

    void uploadGeometry() {
        auto v = cache.drawables.bytes("vertices");
        auto i = cache.drawables.bytes("indices");
        vbuf = makeBuffer(v.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ibuf = makeBuffer((i.size() + 3) & ~size_t(3), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        uploadBuffer(vbuf, v.data(), v.size());
        uploadBuffer(ibuf, i.data(), i.size());
    }

    // Material class from GTA's render bucket (0 opaque, 1 alpha, 2 decal, 3 cutout, 6 water) and shader, following
    // CodeWalker's BasicShader: colour texture is DiffuseSampler (first terrain layer for terrain shaders); _tnt shaders
    // multiply by TintPaletteSampler at column = vertex colour0.b (colour1.b for trees), row = entity tint; decals
    // scale alpha by vertex colour0.a. Shaders that write no albedo (shadow proxies, normal/spec/ambient/emissive-only
    // decals), cables and distance maps are not drawn.
    void classifyMaterials() {
        const uint32_t hDiffuse = joaat("diffusesampler"), hLayer0 = joaat("texturesampler_layer0"), hPalette = joaat("tintpalettesampler");
        static const std::unordered_set<std::string> skip = {"trees_shadow_proxy", "decal_shadow_only", "decal_normal_only", "decal_spec_only",
                                                             "decal_amb_only", "spec_decal", "decal_emissive_only", "decal_emissivenight_only",
                                                             "distance_map", "cable"};
        matTexture.assign(materials.size(), UINT32_MAX);
        matPalette.assign(materials.size(), UINT32_MAX);
        matFlags.assign(materials.size(), 0);
        matClass.assign(materials.size(), MatClass::Opaque);
        matAlphaRef.assign(materials.size(), 0.5f);
        auto slotOf = [](uint32_t tex) { return (tex == fmt::kTexNull || tex == fmt::kTexUnresolved) ? UINT32_MAX : tex; };
        for (size_t m = 0; m < materials.size(); m++) {
            const auto& ma = materials[m];
            std::string shader = cache.drawables.str(ma.shaderName);
            uint32_t tex = fmt::kTexNull, pal = fmt::kTexNull;
            for (uint32_t p = ma.paramStart; p < ma.paramStart + ma.paramCount; p++) {
                if (params[p].type != fmt::ParamTexture) continue;
                if (params[p].hash == hDiffuse) tex = params[p].texture;
                if (params[p].hash == hPalette) pal = params[p].texture;
            }
            if (tex == fmt::kTexNull)
                for (uint32_t p = ma.paramStart; p < ma.paramStart + ma.paramCount; p++)
                    if (params[p].type == fmt::ParamTexture && params[p].hash == hLayer0) tex = params[p].texture;
            matTexture[m] = slotOf(tex);
            matPalette[m] = slotOf(pal);
            uint32_t f = 0;
            if (matPalette[m] != UINT32_MAX) f |= shader.starts_with("trees") ? DrawFlag::TintCol1 : DrawFlag::TintCol0;
            if (shader == "cpv_only") f |= DrawFlag::VertexColour;
            switch (ma.renderBucket) {
                case 0: matClass[m] = MatClass::Opaque; break;
                case 3: matClass[m] = MatClass::Cutout; f |= DrawFlag::AlphaTest; break;
                case 2: matClass[m] = MatClass::Decal; f |= DrawFlag::VertexAlpha; break;
                case 6: matClass[m] = MatClass::Alpha; f |= DrawFlag::Water; break;
                default: matClass[m] = MatClass::Alpha; break;
            }
            if (skip.count(shader)) matClass[m] = MatClass::Skip;
            matFlags[m] = f;
        }
    }

    void uploadTextures() {
        auto texs = cache.textures.get<fmt::Texture>("textures");
        auto data = cache.textures.bytes("texdata");
        // only the colour textures the materials use
        std::unordered_map<uint32_t, uint32_t> slot;
        std::vector<uint32_t> order;
        for (auto* v : {&matTexture, &matPalette})
            for (auto& t : *v) {
                if (t == UINT32_MAX) continue;
                auto [it, ins] = slot.try_emplace(t, static_cast<uint32_t>(order.size()));
                if (ins) order.push_back(t);
                t = it->second;
            }
        images.resize(order.size());
        views.resize(order.size());

        // create images, sub-allocate device memory in 1 GiB blocks
        std::vector<VkDeviceSize> offsets(order.size());
        std::vector<uint32_t> blockOf(order.size());
        VkDeviceSize blockSize = 1ull << 30, cur = blockSize;
        uint32_t typeBits = 0;
        std::vector<VkDeviceSize> blockUsed;
        for (size_t k = 0; k < order.size(); k++) {
            const auto& t = texs[order[k]];
            uint32_t maxMips = 1 + static_cast<uint32_t>(std::floor(std::log2(std::max(t.width, t.height))));
            if (t.mips > maxMips) fatal(std::string("texture ") + cache.textures.str(t.name) + " has too many mips");
            VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ic.imageType = VK_IMAGE_TYPE_2D;
            ic.format = static_cast<VkFormat>(t.vkFormat);
            ic.extent = {t.width, t.height, 1};
            ic.mipLevels = t.mips;
            ic.arrayLayers = 1;
            ic.samples = VK_SAMPLE_COUNT_1_BIT;
            ic.tiling = VK_IMAGE_TILING_OPTIMAL;
            ic.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            VK(vkCreateImage(dev, &ic, nullptr, &images[k]));
            VkMemoryRequirements req;
            vkGetImageMemoryRequirements(dev, images[k], &req);
            typeBits = req.memoryTypeBits;
            cur = (cur + req.alignment - 1) & ~(req.alignment - 1);
            if (imageBlocks.empty() || cur + req.size > blockSize) {
                VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                mai.allocationSize = std::max(blockSize, req.size);
                mai.memoryTypeIndex = memType(typeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                VkDeviceMemory mem;
                VK(vkAllocateMemory(dev, &mai, nullptr, &mem));
                imageBlocks.push_back(mem);
                cur = 0;
            }
            VK(vkBindImageMemory(dev, images[k], imageBlocks.back(), cur));
            cur += req.size;
        }

        // copy mips through the staging buffer, batched
        VkCommandBuffer cb = VK_NULL_HANDLE;
        VkDeviceSize stOff = 0;
        auto flush = [&]() {
            if (cb) submitWait(cb);
            cb = VK_NULL_HANDLE;
            stOff = 0;
        };
        for (size_t k = 0; k < order.size(); k++) {
            const auto& t = texs[order[k]];
            if (stOff + t.size > staging.size) flush();
            if (t.size > staging.size) fatal("texture larger than staging buffer");
            if (!cb) cb = beginCmd();
            std::memcpy(static_cast<uint8_t*>(staging.mapped) + stOff, data.data() + t.offset, t.size);
            VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
            b.srcStageMask = VK_PIPELINE_STAGE_2_NONE;
            b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.image = images[k];
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, t.mips, 0, 1};
            VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            di.imageMemoryBarrierCount = 1;
            di.pImageMemoryBarriers = &b;
            vkCmdPipelineBarrier2(cb, &di);
            std::vector<VkBufferImageCopy> regions;
            VkDeviceSize off = stOff;
            bool bc = t.vkFormat >= 131 && t.vkFormat <= 146;
            uint32_t blockBytes = (t.vkFormat == 133 || t.vkFormat == 134 || t.vkFormat == 139) ? 8 : 16;
            uint32_t pixBytes = t.vkFormat == 9 ? 1 : (t.vkFormat == 8 || t.vkFormat == 16 || t.vkFormat == 70 || t.vkFormat == 76) ? 2
                               : (t.vkFormat == 91 || t.vkFormat == 97) ? 8 : t.vkFormat == 109 ? 16 : 4;
            for (uint32_t m = 0; m < t.mips; m++) {
                uint32_t w = std::max(1u, t.width >> m), h = std::max(1u, t.height >> m);
                VkBufferImageCopy r{};
                r.bufferOffset = off;
                r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1};
                r.imageExtent = {w, h, 1};
                regions.push_back(r);
                off += bc ? VkDeviceSize((w + 3) / 4) * ((h + 3) / 4) * blockBytes : VkDeviceSize(w) * h * pixBytes;
            }
            if (off - stOff != t.size) fatal(std::string("texture ") + cache.textures.str(t.name) + " mip sizes do not add up");
            vkCmdCopyBufferToImage(cb, staging.buf, images[k], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());
            b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            b.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            vkCmdPipelineBarrier2(cb, &di);
            stOff = (off + 15) & ~VkDeviceSize(15);

            VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vci.image = images[k];
            vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vci.format = static_cast<VkFormat>(t.vkFormat);
            vci.components = {static_cast<VkComponentSwizzle>(t.swizzle & 0xFF), static_cast<VkComponentSwizzle>((t.swizzle >> 8) & 0xFF),
                              static_cast<VkComponentSwizzle>((t.swizzle >> 16) & 0xFF), static_cast<VkComponentSwizzle>(t.swizzle >> 24)};
            vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, t.mips, 0, 1};
            VK(vkCreateImageView(dev, &vci, nullptr, &views[k]));
        }
        flush();
    }

    VkShaderModule shader(const uint32_t* code, size_t bytes) {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = bytes;
        ci.pCode = code;
        VkShaderModule m;
        VK(vkCreateShaderModule(dev, &ci, nullptr, &m));
        return m;
    }

    void createPipelines() {
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sci.anisotropyEnable = VK_TRUE;
        sci.maxAnisotropy = 16;
        sci.maxLod = VK_LOD_CLAMP_NONE;
        VK(vkCreateSampler(dev, &sci, nullptr, &sampler));

        uint32_t nTex = std::max<uint32_t>(1, static_cast<uint32_t>(views.size()));
        VkDescriptorSetLayoutBinding binds[3] = {
            {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, nTex, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorBindingFlags bflags[3] = {0, 0, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT};
        VkDescriptorSetLayoutBindingFlagsCreateInfo bfi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
        bfi.bindingCount = 3;
        bfi.pBindingFlags = bflags;
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.pNext = &bfi;
        lci.bindingCount = 3;
        lci.pBindings = binds;
        VK(vkCreateDescriptorSetLayout(dev, &lci, nullptr, &setLayout));
        VkDescriptorPoolSize sizes[3] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_SAMPLER, 1}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, nTex}};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 1;
        dpi.poolSizeCount = 3;
        dpi.pPoolSizes = sizes;
        VK(vkCreateDescriptorPool(dev, &dpi, nullptr, &descPool));
        VkDescriptorSetVariableDescriptorCountAllocateInfo vai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_VARIABLE_DESCRIPTOR_COUNT_ALLOCATE_INFO};
        vai.descriptorSetCount = 1;
        vai.pDescriptorCounts = &nTex;
        VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dai.pNext = &vai;
        dai.descriptorPool = descPool;
        dai.descriptorSetCount = 1;
        dai.pSetLayouts = &setLayout;
        VK(vkAllocateDescriptorSets(dev, &dai, &set));
        VkDescriptorImageInfo si{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        std::vector<VkDescriptorImageInfo> ii(views.size());
        for (size_t k = 0; k < views.size(); k++) ii[k] = {VK_NULL_HANDLE, views[k], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w[2]{{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
        w[0].dstSet = set;
        w[0].dstBinding = 1;
        w[0].descriptorCount = 1;
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        w[0].pImageInfo = &si;
        w[1].dstSet = set;
        w[1].dstBinding = 2;
        w[1].descriptorCount = static_cast<uint32_t>(ii.size());
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        w[1].pImageInfo = ii.data();
        vkUpdateDescriptorSets(dev, ii.empty() ? 1 : 2, w, 0, nullptr);

        VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants)};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1;
        pli.pSetLayouts = &setLayout;
        pli.pushConstantRangeCount = 1;
        pli.pPushConstantRanges = &pcr;
        VK(vkCreatePipelineLayout(dev, &pli, nullptr, &pipeLayout));

        VkShaderModule vs = shader(kVertSpv, sizeof(kVertSpv)), fs = shader(kFragSpv, sizeof(kFragSpv));
        VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";
        VkVertexInputBindingDescription vb{0, sizeof(fmt::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription va[6] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fmt::Vertex, pos)},   {1, 0, VK_FORMAT_R16G16B16A16_SNORM, offsetof(fmt::Vertex, nrm)},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(fmt::Vertex, uv0)},     {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(fmt::Vertex, uv1)},
            {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(fmt::Vertex, col0)},   {5, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(fmt::Vertex, col1)}};
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &vb;
        vi.vertexAttributeDescriptionCount = 6;
        vi.pVertexAttributeDescriptions = va;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = VK_TRUE;
        ds.depthWriteEnable = VK_TRUE;
        ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;  // reversed Z
        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = 0xF;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;
        VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkFormat colorFmt = kColor;
        VkPipelineRenderingCreateInfo pr{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        pr.colorAttachmentCount = 1;
        pr.pColorAttachmentFormats = &colorFmt;
        pr.depthAttachmentFormat = kDepth;
        VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        gp.pNext = &pr;
        gp.stageCount = 2;
        gp.pStages = stages;
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pDepthStencilState = &ds;
        gp.pColorBlendState = &cb;
        gp.pDynamicState = &dy;
        gp.layout = pipeLayout;
        VK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gp, nullptr, &pipeOpaque));
        // blended: alpha blending, no depth writes, small depth bias toward the camera for decals
        ds.depthWriteEnable = VK_FALSE;
        rs.depthBiasEnable = VK_TRUE;
        rs.depthBiasConstantFactor = 2.0f;
        rs.depthBiasSlopeFactor = 1.0f;
        cba.blendEnable = VK_TRUE;
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
        VK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gp, nullptr, &pipeBlend));
        vkDestroyShaderModule(dev, vs, nullptr);
        vkDestroyShaderModule(dev, fs, nullptr);
    }

    RenderStats render(const Camera& cam, const std::string& png) {
        const int ss = 2;  // supersampling factor
        uint32_t W = cam.width * ss, H = cam.height * ss;

        // draw list
        std::vector<DrawData> draws;
        std::vector<VkDrawIndexedIndirectCommand> opaque, blend;
        std::vector<std::pair<float, VkDrawIndexedIndirectCommand>> alpha;  // sorted back to front after the decals
        auto visible = world.visibleEntities(cam.eye);
        uint64_t tris = 0;
        for (uint32_t ei : visible) {
            const auto& e = world.entities[ei];
            const auto& a = world.archetypes[e.archetype];
            if (a.drawable == fmt::kNone) continue;
            const auto& d = drawables[a.drawable];
            float dx = e.pos[0] - cam.eye.x, dy = e.pos[1] - cam.eye.y, dz = e.pos[2] - cam.eye.z;
            float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            int lod = drawableLod(d, dist);
            if (lod < 0) continue;
            Mat34 em = entityMatrix(e, true);
            for (uint32_t mi = d.modelStart[lod]; mi < d.modelStart[lod] + d.modelCount[lod]; mi++) {
                const auto& mo = models[mi];
                Mat34 m = em * Mat34::from(mo.xform);
                for (uint32_t gi = mo.geomStart; gi < mo.geomStart + mo.geomCount; gi++) {
                    const auto& g = geoms[gi];
                    MatClass mc = matClass[g.material];
                    if (mc == MatClass::Skip) continue;
                    DrawData dd{};
                    std::memcpy(dd.row, m.m.data(), sizeof(dd.row));
                    dd.texture = matTexture[g.material];
                    dd.palette = matPalette[g.material];
                    dd.flags = matFlags[g.material] | (std::min(e.tint, 255u) << 8);
                    dd.alphaRef = matAlphaRef[g.material];
                    VkDrawIndexedIndirectCommand c{g.indexCount, 1, g.indexStart, static_cast<int32_t>(g.vertexStart), static_cast<uint32_t>(draws.size())};
                    if (mc == MatClass::Alpha) alpha.push_back({dist, c});
                    else (mc == MatClass::Decal ? blend : opaque).push_back(c);
                    draws.push_back(dd);
                    tris += g.indexCount / 3;
                }
            }
        }
        std::stable_sort(alpha.begin(), alpha.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (auto& [dist, c] : alpha) blend.push_back(c);
        Buffer drawBuf = makeBuffer(std::max<size_t>(64, draws.size() * sizeof(DrawData)), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        std::memcpy(drawBuf.mapped, draws.data(), draws.size() * sizeof(DrawData));
        size_t nCmd = opaque.size() + blend.size();
        Buffer cmdBuf = makeBuffer(std::max<size_t>(64, nCmd * sizeof(VkDrawIndexedIndirectCommand)), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        std::memcpy(cmdBuf.mapped, opaque.data(), opaque.size() * sizeof(VkDrawIndexedIndirectCommand));
        std::memcpy(static_cast<uint8_t*>(cmdBuf.mapped) + opaque.size() * sizeof(VkDrawIndexedIndirectCommand), blend.data(),
                    blend.size() * sizeof(VkDrawIndexedIndirectCommand));
        VkDescriptorBufferInfo dbi{drawBuf.buf, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet wd{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wd.dstSet = set;
        wd.dstBinding = 0;
        wd.descriptorCount = 1;
        wd.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        wd.pBufferInfo = &dbi;
        vkUpdateDescriptorSets(dev, 1, &wd, 0, nullptr);

        // targets
        auto makeImage = [&](VkFormat f, VkImageUsageFlags usage, VkImageAspectFlags aspect, VkImage& img, VkDeviceMemory& mem, VkImageView& view) {
            VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ic.imageType = VK_IMAGE_TYPE_2D;
            ic.format = f;
            ic.extent = {W, H, 1};
            ic.mipLevels = ic.arrayLayers = 1;
            ic.samples = VK_SAMPLE_COUNT_1_BIT;
            ic.tiling = VK_IMAGE_TILING_OPTIMAL;
            ic.usage = usage;
            VK(vkCreateImage(dev, &ic, nullptr, &img));
            VkMemoryRequirements req;
            vkGetImageMemoryRequirements(dev, img, &req);
            VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            mai.allocationSize = req.size;
            mai.memoryTypeIndex = memType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            VK(vkAllocateMemory(dev, &mai, nullptr, &mem));
            VK(vkBindImageMemory(dev, img, mem, 0));
            VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vci.image = img;
            vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vci.format = f;
            vci.subresourceRange = {aspect, 0, 1, 0, 1};
            VK(vkCreateImageView(dev, &vci, nullptr, &view));
        };
        VkImage colorImg, depthImg;
        VkDeviceMemory colorMem, depthMem;
        VkImageView colorView, depthView;
        makeImage(kColor, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT, colorImg, colorMem, colorView);
        makeImage(kDepth, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, depthImg, depthMem, depthView);

        // camera: right-handed view (z-up world), reversed-Z infinite perspective, Vulkan clip space (y down)
        Vec3 f{cam.target.x - cam.eye.x, cam.target.y - cam.eye.y, cam.target.z - cam.eye.z};
        auto norm = [](Vec3 v) {
            float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return Vec3{v.x / l, v.y / l, v.z / l};
        };
        auto cross = [](Vec3 a, Vec3 b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
        f = norm(f);
        Vec3 r = norm(cross(f, {0, 0, 1}));
        Vec3 u = cross(r, f);
        float t = 1.0f / std::tan(cam.vfovDeg * 0.5f * 3.14159265f / 180.0f);
        float aspect = static_cast<float>(cam.width) / cam.height, nearZ = 0.25f;
        // row-major clip = P * V; clip.x = t/aspect * (r.p), clip.y = -t * (u.p), clip.z = near, clip.w = f.p  (p = world - eye)
        auto dotE = [&](Vec3 a) { return -(a.x * cam.eye.x + a.y * cam.eye.y + a.z * cam.eye.z); };
        float rows[4][4] = {{t / aspect * r.x, t / aspect * r.y, t / aspect * r.z, t / aspect * dotE(r)},
                            {-t * u.x, -t * u.y, -t * u.z, -t * dotE(u)},
                            {0, 0, 0, nearZ},
                            {f.x, f.y, f.z, dotE(f)}};
        PushConstants pc{};
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) pc.viewProj[j * 4 + i] = rows[i][j];  // column-major for GLSL
        pc.camPos[0] = cam.eye.x;
        pc.camPos[1] = cam.eye.y;
        pc.camPos[2] = cam.eye.z;
        Vec3 sun = norm({-0.35f, 0.45f, 0.82f});
        pc.sunDir[0] = sun.x;
        pc.sunDir[1] = sun.y;
        pc.sunDir[2] = sun.z;

        Buffer readback = makeBuffer(VkDeviceSize(W) * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        VkCommandBuffer cb = beginCmd();
        VkImageMemoryBarrier2 bars[2]{{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2}, {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2}};
        bars[0].dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        bars[0].dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        bars[0].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        bars[0].image = colorImg;
        bars[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        bars[1].dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        bars[1].dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        bars[1].newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        bars[1].image = depthImg;
        bars[1].subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        di.imageMemoryBarrierCount = 2;
        di.pImageMemoryBarriers = bars;
        vkCmdPipelineBarrier2(cb, &di);

        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = colorView;
        ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ca.clearValue.color = {{0.36f, 0.48f, 0.66f, 1.0f}};
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = depthView;
        da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        da.clearValue.depthStencil = {0.0f, 0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {W, H}};
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &ca;
        ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cb, &ri);
        VkViewport vpt{0, 0, static_cast<float>(W), static_cast<float>(H), 0, 1};
        VkRect2D sc{{0, 0}, {W, H}};
        vkCmdSetViewport(cb, 0, 1, &vpt);
        vkCmdSetScissor(cb, 0, 1, &sc);
        VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cb, 0, 1, &vbuf.buf, &zero);
        vkCmdBindIndexBuffer(cb, ibuf.buf, 0, VK_INDEX_TYPE_UINT16);
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeLayout, 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cb, pipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeOpaque);
        if (!opaque.empty()) vkCmdDrawIndexedIndirect(cb, cmdBuf.buf, 0, static_cast<uint32_t>(opaque.size()), sizeof(VkDrawIndexedIndirectCommand));
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeBlend);
        if (!blend.empty())
            vkCmdDrawIndexedIndirect(cb, cmdBuf.buf, opaque.size() * sizeof(VkDrawIndexedIndirectCommand), static_cast<uint32_t>(blend.size()),
                                     sizeof(VkDrawIndexedIndirectCommand));
        vkCmdEndRendering(cb);

        bars[0].srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        bars[0].srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        bars[0].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        bars[0].dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        bars[0].oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        bars[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        di.imageMemoryBarrierCount = 1;
        vkCmdPipelineBarrier2(cb, &di);
        VkBufferImageCopy rc{};
        rc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        rc.imageExtent = {W, H, 1};
        vkCmdCopyImageToBuffer(cb, colorImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buf, 1, &rc);
        submitWait(cb);

        // box-filter the supersampled image (in linear light) and write the PNG
        std::vector<uint8_t> out(size_t(cam.width) * cam.height * 3);
        const uint8_t* px = static_cast<const uint8_t*>(readback.mapped);
        float toLin[256];
        for (int i = 0; i < 256; i++) {
            float c = i / 255.0f;
            toLin[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }
        for (int y = 0; y < cam.height; y++)
            for (int x = 0; x < cam.width; x++)
                for (int ch = 0; ch < 3; ch++) {
                    float s = 0;
                    for (int sy = 0; sy < ss; sy++)
                        for (int sx = 0; sx < ss; sx++) s += toLin[px[(size_t(y * ss + sy) * W + (x * ss + sx)) * 4 + ch]];
                    s /= ss * ss;
                    float srgb = s <= 0.0031308f ? s * 12.92f : 1.055f * std::pow(s, 1.0f / 2.4f) - 0.055f;
                    out[(size_t(y) * cam.width + x) * 3 + ch] = static_cast<uint8_t>(std::clamp(srgb * 255.0f + 0.5f, 0.0f, 255.0f));
                }
        if (!stbi_write_png(png.c_str(), cam.width, cam.height, 3, out.data(), cam.width * 3)) fatal("cannot write " + png);

        vkDestroyImageView(dev, colorView, nullptr);
        vkDestroyImageView(dev, depthView, nullptr);
        vkDestroyImage(dev, colorImg, nullptr);
        vkDestroyImage(dev, depthImg, nullptr);
        vkFreeMemory(dev, colorMem, nullptr);
        vkFreeMemory(dev, depthMem, nullptr);
        destroy(readback);
        destroy(drawBuf);
        destroy(cmdBuf);
        return {static_cast<uint32_t>(visible.size()), static_cast<uint32_t>(draws.size()), static_cast<uint32_t>(blend.size()),
                static_cast<uint32_t>(tris)};
    }
};

Renderer::Renderer(const Cache& cache, const std::unordered_set<std::string>& ipl) : impl_(std::make_unique<Impl>(cache, ipl)) {}
Renderer::~Renderer() = default;
RenderStats Renderer::render(const Camera& cam, const std::string& png) { return impl_->render(cam, png); }

}  // namespace tse
