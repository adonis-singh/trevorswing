// Runs runtime-translated MSM2 programs on Vulkan 1.3, also used by their differential tests: a compute dispatch, or a
// draw of a triangle list into colour targets with a depth test, using the buffers, images and samplers a test places
// at (set, binding, array element), in descriptor buffers as vkd3d-proton binds MSM2's (a binding given several
// descriptor types is mutable, as its heaps are). Storage texel buffers, storage images and colour targets are read back.
#pragma once

#include <vulkan/vulkan.h>

#include <memory>
#include <cstdint>
#include "vk.h"

namespace tse::vk {
#include <vector>

class Programs {
 public:
  struct At {
    uint32_t set, binding, element = 0;
  };
  enum class BufferKind { Uniform, UniformTexel, StorageTexel, Storage };  // Storage: read-only SSBO
  struct Buffer {
    At at;
    BufferKind kind;
    std::vector<uint32_t>* data;
    VkFormat format = VK_FORMAT_R32_UINT;  // of a texel buffer's view
  };
  struct Image {  // sampled (depth formats as depth); data in D3D subresource order (each layer's mips, mip 0 first)
    At at;
    VkFormat format;
    VkImageViewType view;
    uint32_t width, height, depth, layers, mips;
    const std::vector<uint8_t>* data;
    float minLod = 0;              // the view's (VK_EXT_image_view_min_lod, D3D12's ResourceMinLODClamp)
    VkComponentMapping swizzle{};  // the view's
  };
  struct Sampler {
    At at;
    VkFilter filter;
    VkSamplerMipmapMode mipmap;
    VkSamplerAddressMode address;
    VkCompareOp compare;  // VK_COMPARE_OP_NEVER: no comparison
    float anisotropy;     // 0: off; else anisotropic filtering up to this (D3D12 ANISOTROPIC filters, MaxAnisotropy 1 too)
  };
  struct StorageImage {  // 2D, cleared to 0 or filled from initial (tightly packed), read back tightly packed
    At at;
    VkFormat format;
    uint32_t width, height;
    std::vector<uint32_t>* data;
    const std::vector<uint32_t>* initial = nullptr;
  };
  struct Resources {
    std::vector<Buffer> buffers;
    std::vector<Image> images;
    std::vector<Sampler> samplers;
    std::vector<StorageImage> storageImages;
    std::vector<uint32_t> pushConstants;  // from offset 0, every stage
  };
  struct Target {  // colour attachment, cleared to 0, read back tightly packed
    VkFormat format;
    std::vector<uint32_t>* data;
    const std::vector<uint32_t>* initial = nullptr;
  };
  struct Draw {
    const std::vector<uint32_t>* vs;
    const std::vector<uint32_t>* fs;
    uint32_t vertices, width, height;
    std::vector<Target> targets;
    const std::vector<uint16_t>* indices = nullptr;  // local vertex indices; no vertex input bindings
    std::vector<uint32_t>* depth = nullptr;  // D32: input if non-empty, output after draw
  };

  Programs();  // owns a descriptor-buffer Context for offscreen runs
  explicit Programs(Context& context);  // context must enable MSM2 descriptor-buffer features
  ~Programs();
  Programs(const Programs&) = delete;
  Programs& operator=(const Programs&) = delete;
  void compute(const std::vector<uint32_t>& spirv, uint32_t groups, const Resources& r);
  void draw(const Draw& d, const Resources& r);

 private:
  std::unique_ptr<Context> owned_;
  void init(Context& context);
  struct Bound;
  void run(const Resources& r, const Draw* d, const std::vector<uint32_t>* cs, uint32_t groups);
  VkInstance instance_;
  VkPhysicalDevice gpu_;
  VkDevice device_;
  VkQueue queue_;
  uint32_t family_ = 0;
  VkPhysicalDeviceDescriptorBufferPropertiesEXT descriptorBuffer_{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_PROPERTIES_EXT};
  PFN_vkGetDescriptorSetLayoutSizeEXT layoutSize_;
  PFN_vkGetDescriptorSetLayoutBindingOffsetEXT bindingOffset_;
  PFN_vkGetDescriptorEXT getDescriptor_;
  PFN_vkCmdBindDescriptorBuffersEXT bindDescriptorBuffers_;
  PFN_vkCmdSetDescriptorBufferOffsetsEXT setDescriptorBufferOffsets_;
};

}  // namespace tse::vk
