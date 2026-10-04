// Vulkan 1.3 device context and resource helpers shared by the renderer and the streamer.
#pragma once
#include <vulkan/vulkan.h>

#include <string>
#include <vector>

#include "tse/cache.h"

#define VK(x)                                                                                   \
    do {                                                                                        \
        VkResult r_ = (x);                                                                      \
        if (r_ != VK_SUCCESS) ::tse::fatal(std::string(#x) + " failed: " + std::to_string(r_)); \
    } while (0)

namespace tse {struct RenderDevice;}

namespace tse::vk {

struct Buffer {
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    void* mapped = nullptr;
    VkDeviceSize size = 0, deviceLocalBytes = 0;
};

struct Image {
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0, mips = 1;
    VkDeviceSize bytes = 0;
};

class Context {
public:
    // instanceExtensions: a window's presentation needs (VK_KHR_surface and the platform's); when given, the device
    // enables VK_KHR_swapchain
    explicit Context(const std::vector<const char*>& instanceExtensions, bool msm2Programs = false,
                     const RenderDevice* sharedDevice = nullptr);
    ~Context();
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    Buffer buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props);
    void destroy(Buffer& b);
    // Device-local image and view over all mips. Auto: six layers make a cube, other multiple layers an array;
    // explicit viewType also permits a six-layer 2D array or one-layer array.
    Image image(VkFormat format, uint32_t w, uint32_t h, uint32_t mips, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                VkComponentMapping swizzle = {}, uint32_t layers = 1,
                VkImageViewType viewType = VK_IMAGE_VIEW_TYPE_MAX_ENUM);
    // 2D colour view of one mip of one layer; the caller destroys it.
    VkImageView view(const Image& i, uint32_t mip, uint32_t layer);
    void destroy(Image& i);
    VkCommandBuffer begin();
    void submitWait(VkCommandBuffer cb);
    VkShaderModule shader(const uint32_t* code, size_t bytes);
    VkDeviceSize deviceLocalUsed() const { return deviceLocalUsed_; }

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};
    bool conservativeRasterization=false;
    bool nullDescriptor=false;
    bool customBorderColorWithoutFormat=false;

private:
    void createPool();
    uint32_t memType(uint32_t bits, VkMemoryPropertyFlags want) const;
    bool ownsDevice_ = true;
    VkDeviceSize deviceLocalUsed_ = 0;
};

// Image layout transition over all mips and layers of the given aspect.
void transition(VkCommandBuffer cb, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
                VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);

}  // namespace tse::vk
