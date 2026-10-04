// Runs runtime-translated MSM2 programs on Vulkan 1.3, also used by their differential tests: a compute dispatch, or a
// draw of a triangle list into colour targets with a depth test, using the buffers, images and samplers a test places
// at (set, binding, array element), in descriptor buffers as vkd3d-proton binds MSM2's (a binding given several
// descriptor types is mutable, as its heaps are). Storage texel buffers, storage images and colour targets are read back.
#pragma once

#include <vulkan/vulkan.h>

#include <memory>
#include <array>
#include <map>
#include <optional>
#include <cstdint>
#include <span>
#include <vector>
#include <unordered_map>
#include "vk.h"

namespace tse::vk {

class Programs {
 public:
  class DeviceBuffer {
   public:
    ~DeviceBuffer();
    DeviceBuffer(const DeviceBuffer&) = delete;
    DeviceBuffer& operator=(const DeviceBuffer&) = delete;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    size_t bytes = 0;
   private:
    friend class Programs;
    explicit DeviceBuffer(VkDevice device) : device_(device) {}
    VkDevice device_;
  };
  class Texture {
   public:
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
   private:
    friend class Programs;
    explicit Texture(VkDevice device) : device_(device) {}
    VkDevice device_;
  };
  struct At {
    uint32_t set, binding, element = 0;
  };
  enum class BufferKind { Uniform, UniformTexel, StorageTexel, Storage };  // Storage: read-only SSBO
  struct Buffer {
    At at;
    BufferKind kind;
    std::vector<uint32_t>* data;
    VkFormat format = VK_FORMAT_R32_UINT;  // of a texel buffer's view
    DeviceBuffer* resident = nullptr;
  };
  struct Image {  // sampled (depth formats as depth); data in D3D subresource order (each layer's mips, mip 0 first)
    At at;
    VkFormat format;
    VkImageViewType view;
    uint32_t width, height, depth, layers, mips;
    const std::vector<uint8_t>* data;
    float minLod = 0;              // the view's (VK_EXT_image_view_min_lod, D3D12's ResourceMinLODClamp)
    VkComponentMapping swizzle{};  // the view's
    Texture* resident = nullptr;
  };
  struct Sampler {
    At at;
    VkFilter filter;
    VkSamplerMipmapMode mipmap;
    VkSamplerAddressMode address;
    VkCompareOp compare;  // VK_COMPARE_OP_NEVER: no comparison
    float anisotropy;     // 0: off; else anisotropic filtering up to this (D3D12 ANISOTROPIC filters, MaxAnisotropy 1 too)
    std::optional<VkSamplerAddressMode> addressV = {}, addressW = {}; // absent follows U
    std::optional<VkFilter> magFilter = {}; // absent follows minification filter
    float bias = 0, minLod = 0, maxLod = VK_LOD_CLAMP_NONE;
    VkBorderColor border = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    std::optional<bool> comparison = {}; // native comparison-NEVER is distinct from comparison disabled
    std::optional<std::array<float,4>> customBorder = {}; // native float colours, requires FLOAT_CUSTOM_EXT
  };
  struct StorageImage {  // 2D, cleared to 0 or filled from initial (tightly packed), read back tightly packed
    At at;
    VkFormat format;
    uint32_t width, height;
    std::vector<uint32_t>* data;
    const std::vector<uint32_t>* initial = nullptr;
  };
  // Images retained between draws/dispatches. Targets own their memory; the same views can be sampled by
  // deferred lighting or written as UAVs, without a CPU round trip. The Context must outlive its Targets.
  struct Surface {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint32_t width = 0, height = 0;
    VkImageView attachmentView = VK_NULL_HANDLE; // combined depth/stencil; view remains depth-only for sampling
    uint32_t depth = 1;
    VkImageType imageType = VK_IMAGE_TYPE_2D;
  };
  // A real 3D image/view for native voxel UAVs and SRVs, including depth-one
  // volumes. The caller retains it through every submitted frame that uses it.
  class Volume {
   public:
    ~Volume();
    Volume(const Volume&) = delete;
    Volume& operator=(const Volume&) = delete;
    Surface surface;
   private:
    friend class Programs;
    explicit Volume(VkDevice device) : device_(device) {}
    VkDevice device_;
  };
  class Targets {
   public:
    ~Targets();
    Targets(const Targets&) = delete;
    Targets& operator=(const Targets&) = delete;
    uint32_t width, height;
    std::vector<Surface> colour;
    Surface depth;
   private:
    friend class Programs;
    Targets(VkDevice device, uint32_t width, uint32_t height);
    VkDevice device_;
  };
  struct ResidentImage {
    At at;
    Surface* surface;
    VkDescriptorType type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;  // or STORAGE_IMAGE for a compute UAV
  };
  struct Resources {
    std::vector<Buffer> buffers;
    std::vector<Image> images;
    std::vector<Sampler> samplers;
    std::vector<StorageImage> storageImages;
    std::vector<uint32_t> pushConstants;  // from offset 0, every stage
    std::vector<ResidentImage> residentImages;
    // Explicit native null SRVs (e.g. recorded GlobalTextures1[99]). Missing image data is an error.
    std::vector<At> nullSampledImages;
  };
  struct Target {  // colour attachment, cleared to 0, read back tightly packed
    VkFormat format;
    std::vector<uint32_t>* data;
    const std::vector<uint32_t>* initial = nullptr;
  };
  struct Draw {
    const std::vector<uint32_t>* vs;
    const std::vector<uint32_t>* fs; // null is a depth-only pipeline, with no fragment stage
    uint32_t vertices, width, height;
    std::vector<Target> targets;
    const std::vector<uint16_t>* indices = nullptr;  // local vertex indices; no vertex input bindings
    std::vector<uint32_t>* depth = nullptr;  // D32: input if non-empty, output after draw
    Targets* resident = nullptr;  // when set, load/store these GPU attachments; targets/depth above must be empty
    bool reversedDepth = false;  // GTA main view uses reversed-Z (GREATER, far clear0)
    DeviceBuffer* residentIndices = nullptr;  // optional static u16 index buffer; indices still supplies the count
    bool nativeClipY = false; // native D3D clip Y stays upward; Vulkan viewport performs the raster flip
    // Depth-only load/store into a caller-owned atlas. The image/view must outlive the submitted frame's
    // fence; Programs never frees them. Mutually exclusive with resident, targets and CPU depth.
    Surface* borrowedDepth = nullptr;
    std::optional<VkRect2D> region; // viewport/scissor within the full attachment; dynamic pipeline state
    std::optional<std::array<float,2>> depthBias; // constant and slope factors, supplied by the atlas owner
    bool inclusiveDepth = false;
    uint32_t instances = 1,firstInstance = 0; // native fur shells use SV_InstanceID
    VkCullModeFlags cull = VK_CULL_MODE_NONE;
    VkFrontFace frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; // framebuffer winding, after viewport transform
    std::optional<uint32_t> stencilReference; // native fur depth12: KEEP operations, EQUAL, read/write masks255
    const std::vector<uint32_t>* gs = nullptr; // actual optional geometry program, before the fragment stage
    std::optional<VkCompareOp> depthCompare={}; // explicit native comparison, otherwise the existing reversed/inclusive state
    bool depthWrite=true;
    bool conservativeRaster=false; // native raster23: hardware overestimate, no extra dilation
    // Native indexed subset range (2b08dc0). An absent count preserves whole-mesh draws.
    std::optional<uint32_t> indexCount={};
    uint32_t firstIndex=0;
    int32_t baseVertex=0;
  };

  Programs();  // owns a descriptor-buffer Context for offscreen runs
  explicit Programs(Context& context);  // context must enable MSM2 descriptor-buffer features
  ~Programs();
  Programs(const Programs&) = delete;
  Programs& operator=(const Programs&) = delete;
  void compute(const std::vector<uint32_t>& spirv, uint32_t groups, const Resources& r, uint32_t groupsY = 1, uint32_t groupsZ = 1);
  void computeIndirect(const std::vector<uint32_t>& spirv, DeviceBuffer& arguments, const Resources& r, size_t offset = 0);
  void draw(const Draw& d, const Resources& r);
  std::unique_ptr<Targets> createTargets(uint32_t width, uint32_t height, std::span<const VkFormat> formats,
                                        VkFormat depthFormat = VK_FORMAT_D32_SFLOAT);
  void clearTargets(Targets& targets, bool clearDepth = true, float farDepth = 1.f,uint32_t stencil = 0);
  std::unique_ptr<Volume> createVolume(uint32_t width,uint32_t height,uint32_t depth,VkFormat format);
  void clearVolume(Volume& volume);
  // Full tightly packed source snapshot, retained until the current frame fence.
  void updateVolume(Volume& volume,std::span<const uint8_t> data);
  void readVolume(Volume& volume,std::vector<uint8_t>& data); // diagnostic, outside a frame batch
  // Same-format GPU copy, including borrowed renderer images; updates both tracked layouts.
  void copySurface(Surface& source, Surface& destination);
  void readTargets(Targets& targets, std::span<std::vector<uint32_t>> colour, std::vector<uint32_t>& depth);
  void readStencil(Targets& targets,std::vector<uint8_t>& stencil); // diagnostic, outside a frame batch
  std::unique_ptr<DeviceBuffer> createBuffer(std::span<const uint32_t> data);
  void updateBuffer(DeviceBuffer& buffer, std::span<const uint32_t> data);
  // Diagnostic readback only; not permitted inside a frame batch.
  void readBuffer(DeviceBuffer& buffer, std::span<uint32_t> data);
  std::unique_ptr<Texture> createTexture(const Image& image);
  class Recorded {
   public:
    ~Recorded();
    Recorded(const Recorded&) = delete;
    Recorded& operator=(const Recorded&) = delete;
   private:
    friend class Programs;
    Recorded();
    struct Data;
    std::unique_ptr<Data> data_;
  };
  // With no command buffer: owns/submits a batch, waits at endBatch. With a renderer command buffer from this
  // device: records into that frame, returns its temporary resources; retain them until the frame fence signals.
  void beginBatch(VkCommandBuffer external = VK_NULL_HANDLE);
  std::unique_ptr<Recorded> endBatch();
  bool recording() const { return bool(batch_); }
  struct Stats { uint64_t pipelineBuilds = 0, imageReadbacks = 0, bufferUploads = 0, bufferReadbacks = 0, imageUploads = 0, submissions = 0, hostBufferAllocations = 0, samplerBuilds = 0, volumeAllocations = 0; };
  Stats stats() const;

 private:
  std::unique_ptr<Context> owned_;
  void init(Context& context);
  bool conservativeRasterization_=false;
  bool nullDescriptor_=false;
  bool customBorderColorWithoutFormat_=false;
  struct BufferPool;
  std::shared_ptr<BufferPool> hostBuffers_;
  struct Bound;
  struct Pipeline;
  struct Batch;
  std::unique_ptr<Batch> batch_;
  std::map<std::vector<uint32_t>, std::unique_ptr<Pipeline>> pipelines_;
  struct ProgramCode {std::vector<uint32_t> words;uint32_t id;};
  std::unordered_map<size_t,std::vector<ProgramCode>> programCodes_;
  uint32_t nextProgramId_=0;
  uint32_t programId(const std::vector<uint32_t>& program);
  std::map<std::array<uint32_t,18>,VkSampler> samplers_;  // all effective fields and custom colour bits, independent of descriptor slot
  Stats stats_;
  Surface surface(uint32_t width,uint32_t height,VkFormat format,uint32_t depth=1,VkImageType type=VK_IMAGE_TYPE_2D);
  VkImageView uploadTexture(VkCommandBuffer cb, Bound& allocation, Bound& staging, const Image& image);
  void run(const Resources& r, const Draw* d, const std::vector<uint32_t>* cs, uint32_t groups, uint32_t groupsY = 1, uint32_t groupsZ = 1, DeviceBuffer* indirect = nullptr, size_t indirectOffset = 0);
  VkInstance instance_;
  VkPhysicalDevice gpu_;
  VkDevice device_;
  VkQueue queue_;
  uint32_t family_ = 0;
  VkPhysicalDeviceDescriptorBufferPropertiesEXT descriptorBuffer_{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_PROPERTIES_EXT};
  VkPhysicalDeviceLimits limits_{};
  PFN_vkGetDescriptorSetLayoutSizeEXT layoutSize_;
  PFN_vkGetDescriptorSetLayoutBindingOffsetEXT bindingOffset_;
  PFN_vkGetDescriptorEXT getDescriptor_;
  PFN_vkCmdBindDescriptorBuffersEXT bindDescriptorBuffers_;
  PFN_vkCmdSetDescriptorBufferOffsetsEXT setDescriptorBufferOffsets_;
};

}  // namespace tse::vk
