#include "vk_programs.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <bit>
#include <mutex>
#include <set>
#include <stdexcept>
#include <limits>
#include <cmath>

namespace tse::vk {

namespace {

void Check(VkResult r, const char* what) {
  if (r == VK_SUCCESS) return;
  std::fprintf(stderr, "vk_programs: %s failed (%d)\n", what, int(r));
  std::abort();
}

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "vk_programs: %s\n", what);
  std::abort();
}

// Bytes of a 4x4 block (block-compressed) or of a texel.
struct FormatSize {
  uint32_t bytes;
  bool blocks;
};
FormatSize SizeOf(VkFormat f) {
  switch (f) {
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK: case VK_FORMAT_BC1_RGBA_SRGB_BLOCK: case VK_FORMAT_BC4_UNORM_BLOCK: return {8, true};
    case VK_FORMAT_BC5_UNORM_BLOCK: case VK_FORMAT_BC6H_UFLOAT_BLOCK: case VK_FORMAT_BC7_UNORM_BLOCK: case VK_FORMAT_BC7_SRGB_BLOCK:
      return {16, true};
    case VK_FORMAT_R8_UNORM: return {1, false};
    case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R16_SFLOAT: case VK_FORMAT_D16_UNORM: return {2, false};
    case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_R32_UINT: case VK_FORMAT_R32_SFLOAT:
    case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
    case VK_FORMAT_D32_SFLOAT: return {4, false};
    case VK_FORMAT_R32G32_UINT: case VK_FORMAT_R32G32_SFLOAT: case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R16G16B16A16_SINT:
      return {8, false};
    case VK_FORMAT_R32G32B32A32_UINT: case VK_FORMAT_R32G32B32A32_SFLOAT: return {16, false};
    default: throw std::invalid_argument("format not handled: "+std::to_string(f));
  }
}

size_t MipBytes(VkFormat f, uint32_t w, uint32_t h, uint32_t d) {
  const FormatSize s = SizeOf(f);
  return s.blocks ? size_t((w + 3) / 4) * ((h + 3) / 4) * d * s.bytes : size_t(w) * h * d * s.bytes;
}

VkImageAspectFlags AspectOf(VkFormat f) {
  if(f==VK_FORMAT_D32_SFLOAT_S8_UINT)return VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT;
  return f == VK_FORMAT_D32_SFLOAT || f == VK_FORMAT_D16_UNORM ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
}

void DestroySurface(VkDevice device,Programs::Surface& surface) {
  if(surface.attachmentView)vkDestroyImageView(device,surface.attachmentView,nullptr);
  if(surface.view)vkDestroyImageView(device,surface.view,nullptr);
  if(surface.image)vkDestroyImage(device,surface.image,nullptr);
  if(surface.memory)vkFreeMemory(device,surface.memory,nullptr);
}

VkDescriptorType TypeOf(Programs::BufferKind k) {
  switch (k) {
    case Programs::BufferKind::Uniform: return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    case Programs::BufferKind::UniformTexel: return VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    case Programs::BufferKind::StorageTexel: return VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
    case Programs::BufferKind::Storage: return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  }
  Fail("buffer kind");
}

}  // namespace

// Whole host buffers are recycled only when their Bound/Recorded owner is released
// after GPU completion. No allocation is reused merely because command recording ended.
struct Programs::BufferPool {
  struct Entry { VkBuffer buffer;VkDeviceMemory memory;void* mapped;VkDeviceSize bytes,allocationBytes;VkBufferUsageFlags usage; };
  VkDevice device;
  VkPhysicalDeviceMemoryProperties properties;
  std::mutex mutex;
  std::map<std::pair<VkDeviceSize,VkBufferUsageFlags>,std::vector<Entry>> available;
  uint64_t allocations=0,cachedBytes=0;
  static constexpr uint64_t budget=128ull*1024*1024;
  explicit BufferPool(Context& context):device(context.dev),properties(context.memProps){}
  Entry acquire(size_t bytes,VkBufferUsageFlags usage) {
    if(uint64_t(bytes)>(uint64_t(1)<<63))Fail("pooled buffer size overflow");
    const VkDeviceSize size=std::bit_ceil(std::max(uint64_t(bytes),uint64_t(16)));
    usage|=VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    std::lock_guard lock(mutex);
    auto& entries=available[{size,usage}];
    if(!entries.empty()) {auto result=entries.back();entries.pop_back();cachedBytes-=result.allocationBytes;return result;}
    Entry result{VK_NULL_HANDLE,VK_NULL_HANDLE,nullptr,size,0,usage};
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};info.size=size;info.usage=usage;
    Check(vkCreateBuffer(device,&info,nullptr,&result.buffer),"pooled vkCreateBuffer");
    VkMemoryRequirements req;vkGetBufferMemoryRequirements(device,result.buffer,&req);result.allocationBytes=req.size;
    VkMemoryAllocateFlagsInfo flags{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};flags.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,&flags};allocation.allocationSize=req.size;allocation.memoryTypeIndex=UINT32_MAX;
    constexpr auto needed=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(uint32_t i=0;i<properties.memoryTypeCount;++i)
      if((req.memoryTypeBits&(1u<<i))&&(properties.memoryTypes[i].propertyFlags&needed)==needed){allocation.memoryTypeIndex=i;break;}
    if(allocation.memoryTypeIndex==UINT32_MAX)Fail("no pooled host memory type");
    Check(vkAllocateMemory(device,&allocation,nullptr,&result.memory),"pooled vkAllocateMemory");
    Check(vkBindBufferMemory(device,result.buffer,result.memory,0),"pooled vkBindBufferMemory");
    Check(vkMapMemory(device,result.memory,0,VK_WHOLE_SIZE,0,&result.mapped),"pooled vkMapMemory");
    ++allocations;return result;
  }
  void destroy(const Entry& entry) {
    vkUnmapMemory(device,entry.memory);vkDestroyBuffer(device,entry.buffer,nullptr);vkFreeMemory(device,entry.memory,nullptr);
  }
  void retire(Entry entry) {
    std::lock_guard lock(mutex);
    if(entry.allocationBytes>budget-cachedBytes){destroy(entry);return;}
    cachedBytes+=entry.allocationBytes;available[{entry.bytes,entry.usage}].push_back(entry);
  }
  uint64_t count() {std::lock_guard lock(mutex);return allocations;}
  ~BufferPool(){for(auto& [key,entries]:available)for(const auto& entry:entries)destroy(entry);}
};
Programs::Stats Programs::stats() const {
  auto result=stats_;result.hostBufferAllocations=hostBuffers_?hostBuffers_->count():0;return result;
}

Programs::Programs() : owned_(std::make_unique<Context>(std::vector<const char*>{}, true)) { init(*owned_); }
Programs::Programs(Context& context) { init(context); }
void Programs::init(Context& context) {
  conservativeRasterization_=context.conservativeRasterization;
  nullDescriptor_=context.nullDescriptor;
  customBorderColorWithoutFormat_=context.customBorderColorWithoutFormat;
  instance_ = context.instance;
  gpu_ = context.phys;
  device_ = context.dev;
  queue_ = context.queue;
  family_ = context.queueFamily;
  hostBuffers_=std::make_shared<BufferPool>(context);
  VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &descriptorBuffer_};
  vkGetPhysicalDeviceProperties2(gpu_, &props);
  limits_=props.properties.limits;
  auto load = [&](const char* name) {
    const PFN_vkVoidFunction f = vkGetDeviceProcAddr(device_, name);
    if (!f) Fail(name);
    return f;
  };
  layoutSize_ = PFN_vkGetDescriptorSetLayoutSizeEXT(load("vkGetDescriptorSetLayoutSizeEXT"));
  bindingOffset_ = PFN_vkGetDescriptorSetLayoutBindingOffsetEXT(load("vkGetDescriptorSetLayoutBindingOffsetEXT"));
  getDescriptor_ = PFN_vkGetDescriptorEXT(load("vkGetDescriptorEXT"));
  bindDescriptorBuffers_ = PFN_vkCmdBindDescriptorBuffersEXT(load("vkCmdBindDescriptorBuffersEXT"));
  setDescriptorBufferOffsets_ = PFN_vkCmdSetDescriptorBufferOffsetsEXT(load("vkCmdSetDescriptorBufferOffsetsEXT"));
}

void Programs::compute(const std::vector<uint32_t>& spirv, uint32_t groups, const Resources& r, uint32_t groupsY, uint32_t groupsZ) {
  run(r, nullptr, &spirv, groups, groupsY, groupsZ);
}
void Programs::computeIndirect(const std::vector<uint32_t>& spirv, DeviceBuffer& arguments, const Resources& r, size_t offset) {
  if (arguments.device_ != device_ || offset % 4 || offset + 12 > arguments.bytes) Fail("indirect arguments size/device");
  run(r, nullptr, &spirv, 0, 1, 1, &arguments, offset);
}

void Programs::draw(const Draw& d, const Resources& r) { run(r, &d, nullptr, 0); }

// Everything one run creates, destroyed at its end.
struct Programs::Bound {
  VkDevice device;
  VkPhysicalDeviceMemoryProperties mp;
  std::vector<std::pair<VkBuffer, VkDeviceMemory>> buffers;
  std::vector<std::pair<VkImage, VkDeviceMemory>> images;
  std::vector<VkImageView> imageViews;
  std::shared_ptr<BufferPool> pool;
  std::vector<BufferPool::Entry> pooled;

  VkDeviceMemory Allocate(VkMemoryRequirements mr, VkMemoryPropertyFlags flags) {
    VkMemoryAllocateFlagsInfo flagsInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
    flagsInfo.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &flagsInfo};
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < mp.memoryTypeCount && mai.memoryTypeIndex == UINT32_MAX; ++i)
      if ((mr.memoryTypeBits >> i & 1) && (mp.memoryTypes[i].propertyFlags & flags) == flags) mai.memoryTypeIndex = i;
    if (mai.memoryTypeIndex == UINT32_MAX) Fail("no memory type");
    VkDeviceMemory m;
    Check(vkAllocateMemory(device, &mai, nullptr, &m), "vkAllocateMemory");
    return m;
  }
  // Host-visible buffer holding bytes (zero-padded to 16).
  VkBuffer HostBuffer(const void* bytes, size_t n, VkBufferUsageFlags usage) {
    if(pool) {
      auto entry=pool->acquire(n,usage);
      std::memset(entry.mapped,0,entry.bytes);
      if(bytes)std::memcpy(entry.mapped,bytes,n);
      pooled.push_back(entry);return entry.buffer;
    }
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = (n + 15) / 16 * 16;
    bci.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    VkBuffer b;
    Check(vkCreateBuffer(device, &bci, nullptr, &b), "vkCreateBuffer");
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(device, b, &mr);
    VkDeviceMemory m = Allocate(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    Check(vkBindBufferMemory(device, b, m, 0), "vkBindBufferMemory");
    void* p;
    Check(vkMapMemory(device, m, 0, VK_WHOLE_SIZE, 0, &p), "vkMapMemory");
    std::memset(p, 0, bci.size);
    if (bytes) std::memcpy(p, bytes, n);
    vkUnmapMemory(device, m);
    buffers.push_back({b, m});
    return b;
  }
  VkDeviceAddress Address(VkBuffer b) const {
    const VkBufferDeviceAddressInfo i{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, nullptr, b};
    return vkGetBufferDeviceAddress(device, &i);
  }
  void Read(VkBuffer b, void* out, size_t n) {
    for(const auto& entry:pooled)if(entry.buffer==b) {
      if(n>entry.bytes)Fail("pooled buffer read outside allocation");
      std::memcpy(out,entry.mapped,n);return;
    }
    for (auto& [buf, mem] : buffers) {
      if (buf != b) continue;
      void* p;
      Check(vkMapMemory(device, mem, 0, VK_WHOLE_SIZE, 0, &p), "vkMapMemory");
      std::memcpy(out, p, n);
      vkUnmapMemory(device, mem);
      return;
    }
    Fail("read of an unknown buffer");
  }
  VkImage DeviceImage(const VkImageCreateInfo& ici) {
    VkImage im;
    Check(vkCreateImage(device, &ici, nullptr, &im), "vkCreateImage");
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(device, im, &mr);
    VkDeviceMemory m = Allocate(mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    Check(vkBindImageMemory(device, im, m, 0), "vkBindImageMemory");
    images.push_back({im, m});
    return im;
  }
  ~Bound() {
    for(auto entry:pooled)pool->retire(entry);
    for (VkImageView v : imageViews) vkDestroyImageView(device, v, nullptr);
    for (auto& [im, m] : images) {
      vkDestroyImage(device, im, nullptr);
      vkFreeMemory(device, m, nullptr);
    }
    for (auto& [b, m] : buffers) {
      vkDestroyBuffer(device, b, nullptr);
      vkFreeMemory(device, m, nullptr);
    }
  }
};

struct Programs::Pipeline {
  VkDevice device;
  std::vector<VkDescriptorSetLayout> sets;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  ~Pipeline() {
    if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
    if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
    for (VkDescriptorSetLayout set : sets) vkDestroyDescriptorSetLayout(device, set, nullptr);
  }
};

namespace {

void Barrier(VkCommandBuffer cb, VkImage im, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = from == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_MEMORY_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  b.oldLayout = from;
  b.newLayout = to;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = im;
  b.subresourceRange = {aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void Transition(VkCommandBuffer cb, Programs::Surface& surface, VkImageLayout layout) {
  Barrier(cb, surface.image, AspectOf(surface.format), surface.layout, layout);
  surface.layout = layout;
}

struct Submission {
  VkDevice device;
  VkQueue queue;
  VkCommandPool pool;
  VkCommandBuffer cb;
  Submission(VkDevice device, VkQueue queue, uint32_t family) : device(device), queue(queue) {
    VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpi.queueFamilyIndex = family;
    Check(vkCreateCommandPool(device, &cpi, nullptr, &pool), "vkCreateCommandPool");
    VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbai.commandPool = pool;
    cbai.commandBufferCount = 1;
    Check(vkAllocateCommandBuffers(device, &cbai, &cb), "vkAllocateCommandBuffers");
    const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    Check(vkBeginCommandBuffer(cb, &begin), "vkBeginCommandBuffer");
  }
  void finish() {
    const VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    Check(vkEndCommandBuffer(cb), "vkEndCommandBuffer");
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    Check(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE), "vkQueueSubmit");
    Check(vkQueueWaitIdle(queue), "vkQueueWaitIdle");
  }
  ~Submission() { vkDestroyCommandPool(device, pool, nullptr); }
};

}  // namespace

struct Programs::Batch {
  std::unique_ptr<Submission> submission;
  VkCommandBuffer cb;
  std::vector<std::unique_ptr<Bound>> resources;
};
struct Programs::Recorded::Data { std::vector<std::unique_ptr<Bound>> resources; };
Programs::Recorded::Recorded() : data_(std::make_unique<Data>()) {}
Programs::Recorded::~Recorded() = default;

Programs::~Programs() {
  if (batch_ && !batch_->submission) Fail("unfinished renderer command batch");
  if (batch_) endBatch();
  for(const auto& [state,sampler]:samplers_)vkDestroySampler(device_,sampler,nullptr);
}
Programs::DeviceBuffer::~DeviceBuffer() {
  if (buffer) vkDestroyBuffer(device_, buffer, nullptr);
  if (memory) vkFreeMemory(device_, memory, nullptr);
}
Programs::Texture::~Texture() {
  if (view) vkDestroyImageView(device_, view, nullptr);
  if (image) vkDestroyImage(device_, image, nullptr);
  if (memory) vkFreeMemory(device_, memory, nullptr);
}

void Programs::beginBatch(VkCommandBuffer external) {
  if (batch_) Fail("nested GPU batch");
  batch_ = std::make_unique<Batch>();
  if (external) batch_->cb = external;
  else {
    batch_->submission = std::make_unique<Submission>(device_, queue_, family_);
    batch_->cb = batch_->submission->cb;
  }
}
std::unique_ptr<Programs::Recorded> Programs::endBatch() {
  if (!batch_) Fail("end without GPU batch");
  std::unique_ptr<Recorded> recorded;
  if (batch_->submission) {
    batch_->submission->finish();
    ++stats_.submissions;
  } else {
    recorded = std::unique_ptr<Recorded>(new Recorded());
    recorded->data_->resources = std::move(batch_->resources);
  }
  batch_.reset();
  return recorded;
}

std::unique_ptr<Programs::DeviceBuffer> Programs::createBuffer(std::span<const uint32_t> data) {
  if (batch_) Fail("create static buffer before beginning GPU batch");
  auto out = std::unique_ptr<DeviceBuffer>(new DeviceBuffer(device_));
  out->bytes = std::max<size_t>(16, data.size_bytes());
  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = (out->bytes + 15) / 16 * 16;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
              VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT |
              VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
  Check(vkCreateBuffer(device_, &bci, nullptr, &out->buffer), "vkCreateBuffer");
  VkMemoryRequirements mr;
  vkGetBufferMemoryRequirements(device_, out->buffer, &mr);
  Bound staging{device_, {}, {}, {}, {}};
  vkGetPhysicalDeviceMemoryProperties(gpu_, &staging.mp);
  out->memory = staging.Allocate(mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  Check(vkBindBufferMemory(device_, out->buffer, out->memory, 0), "vkBindBufferMemory");
  const VkBuffer source = staging.HostBuffer(nullptr, bci.size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  if (!data.empty()) {
    void* p;
    Check(vkMapMemory(device_, staging.buffers.back().second, 0, VK_WHOLE_SIZE, 0, &p), "vkMapMemory");
    std::memcpy(p, data.data(), data.size_bytes());
    vkUnmapMemory(device_, staging.buffers.back().second);
  }
  Submission submission(device_, queue_, family_);
  const VkBufferCopy copy{0, 0, bci.size};
  vkCmdCopyBuffer(submission.cb, source, out->buffer, 1, &copy);
  submission.finish();
  ++stats_.bufferUploads, ++stats_.submissions;
  return out;
}

void Programs::updateBuffer(DeviceBuffer& buffer, std::span<const uint32_t> data) {
  if (buffer.device_ != device_ || data.empty() || data.size_bytes() > buffer.bytes || data.size_bytes() > 65536)
    Fail("dynamic buffer update size/device");
  auto submission = batch_ ? nullptr : std::make_unique<Submission>(device_, queue_, family_);
  const VkCommandBuffer cb = batch_ ? batch_->cb : submission->cb;
  const VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                                VK_ACCESS_TRANSFER_WRITE_BIT};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
  vkCmdUpdateBuffer(cb, buffer.buffer, 0, data.size_bytes(), data.data());
  ++stats_.bufferUploads;
  if (submission) { submission->finish(); ++stats_.submissions; }
}

Programs::Targets::Targets(VkDevice device, uint32_t width, uint32_t height) : width(width), height(height), device_(device) {}
Programs::Targets::~Targets() {
  for(auto& s:colour)DestroySurface(device_,s);
  DestroySurface(device_,depth);
}
Programs::Volume::~Volume() {DestroySurface(device_,surface);}

Programs::Surface Programs::surface(uint32_t width,uint32_t height,VkFormat format,uint32_t volumeDepth,VkImageType type) {
  if (!width || !height) Fail("zero target size");
  Surface s{VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, format, VK_IMAGE_LAYOUT_UNDEFINED, width, height};
  s.depth=volumeDepth;s.imageType=type;
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = type;
  ici.format = format;
  ici.extent = {width,height,volumeDepth};
  ici.mipLevels = ici.arrayLayers = 1;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  const bool depth = AspectOf(format)&VK_IMAGE_ASPECT_DEPTH_BIT;
  ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
              (depth?VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT:VK_IMAGE_USAGE_STORAGE_BIT |
               (type==VK_IMAGE_TYPE_2D?VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT:0));
  Check(vkCreateImage(device_, &ici, nullptr, &s.image), "vkCreateImage");
  VkMemoryRequirements mr;
  vkGetImageMemoryRequirements(device_, s.image, &mr);
  Bound bound{device_, {}, {}, {}, {}};
  vkGetPhysicalDeviceMemoryProperties(gpu_, &bound.mp);
  s.memory = bound.Allocate(mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  Check(vkBindImageMemory(device_, s.image, s.memory, 0), "vkBindImageMemory");
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = s.image;
  vci.viewType = type==VK_IMAGE_TYPE_3D?VK_IMAGE_VIEW_TYPE_3D:VK_IMAGE_VIEW_TYPE_2D;
  vci.format = format;
  vci.subresourceRange = {depth?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  Check(vkCreateImageView(device_, &vci, nullptr, &s.view), "vkCreateImageView");
  if(format==VK_FORMAT_D32_SFLOAT_S8_UINT) {
    vci.subresourceRange.aspectMask=AspectOf(format);
    Check(vkCreateImageView(device_,&vci,nullptr,&s.attachmentView),"vkCreateImageView depth/stencil");
  }
  return s;
}

std::unique_ptr<Programs::Targets> Programs::createTargets(uint32_t width, uint32_t height, std::span<const VkFormat> formats,
                                                         VkFormat depthFormat) {
  if(depthFormat!=VK_FORMAT_D32_SFLOAT&&depthFormat!=VK_FORMAT_D32_SFLOAT_S8_UINT)
    throw std::invalid_argument("unsupported target depth format");
  VkFormatProperties properties;vkGetPhysicalDeviceFormatProperties(gpu_,depthFormat,&properties);
  constexpr auto needed=VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
  if((properties.optimalTilingFeatures&needed)!=needed)
    throw std::invalid_argument("target depth format unsupported by device");
  auto targets = std::unique_ptr<Targets>(new Targets(device_, width, height));
  for (VkFormat format : formats) targets->colour.push_back(surface(width, height, format));
  targets->depth = surface(width, height, depthFormat);
  return targets;
}

std::unique_ptr<Programs::Volume> Programs::createVolume(uint32_t width,uint32_t height,uint32_t depth,VkFormat format) {
  if(!width||!height||!depth||AspectOf(format)!=VK_IMAGE_ASPECT_COLOR_BIT)
    throw std::invalid_argument("volume dimensions/colour format required");
  VkImageFormatProperties properties{};
  constexpr VkImageUsageFlags usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|
      VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if(vkGetPhysicalDeviceImageFormatProperties(gpu_,format,VK_IMAGE_TYPE_3D,VK_IMAGE_TILING_OPTIMAL,usage,0,&properties)!=VK_SUCCESS||
     width>properties.maxExtent.width||height>properties.maxExtent.height||depth>properties.maxExtent.depth)
    throw std::invalid_argument("volume format/dimensions unsupported by device");
  if(MipBytes(format,width,height,depth)>properties.maxResourceSize)
    throw std::invalid_argument("volume exceeds device resource size");
  auto volume=std::unique_ptr<Volume>(new Volume(device_));
  volume->surface=surface(width,height,format,depth,VK_IMAGE_TYPE_3D);++stats_.volumeAllocations;
  return volume;
}

void Programs::clearVolume(Volume& volume) {
  if(volume.device_!=device_)throw std::invalid_argument("volume belongs to another device");
  auto submission=batch_?nullptr:std::make_unique<Submission>(device_,queue_,family_);
  const VkCommandBuffer cb=batch_?batch_->cb:submission->cb;
  auto& s=volume.surface;Transition(cb,s,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  const VkClearColorValue zero{};const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdClearColorImage(cb,s.image,s.layout,&zero,1,&range);
  if(submission){submission->finish();++stats_.submissions;}
}

void Programs::updateVolume(Volume& volume,std::span<const uint8_t> data) {
  auto& s=volume.surface;
  if(volume.device_!=device_||data.size()!=MipBytes(s.format,s.width,s.height,s.depth))
    throw std::invalid_argument("volume source size/device differs");
  auto allocation=std::make_unique<Bound>(Bound{device_,{},{},{},{}});
  allocation->pool=hostBuffers_;vkGetPhysicalDeviceMemoryProperties(gpu_,&allocation->mp);
  const auto buffer=allocation->HostBuffer(data.data(),data.size(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  auto submission=batch_?nullptr:std::make_unique<Submission>(device_,queue_,family_);
  const VkCommandBuffer cb=batch_?batch_->cb:submission->cb;
  Transition(cb,s,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  const VkBufferImageCopy region{0,0,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{s.width,s.height,s.depth}};
  vkCmdCopyBufferToImage(cb,buffer,s.image,s.layout,1,&region);++stats_.imageUploads;
  if(submission){submission->finish();++stats_.submissions;}
  else batch_->resources.push_back(std::move(allocation));
}

void Programs::readVolume(Volume& volume,std::vector<uint8_t>& data) {
  auto& s=volume.surface;
  if(batch_||volume.device_!=device_||s.layout==VK_IMAGE_LAYOUT_UNDEFINED)
    throw std::invalid_argument("volume read device/initialization/batch differs");
  data.resize(MipBytes(s.format,s.width,s.height,s.depth));
  Bound staging{device_,{},{},{},{}};vkGetPhysicalDeviceMemoryProperties(gpu_,&staging.mp);
  const auto buffer=staging.HostBuffer(nullptr,data.size(),VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  Submission submission(device_,queue_,family_);Transition(submission.cb,s,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  const VkBufferImageCopy region{0,0,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{s.width,s.height,s.depth}};
  vkCmdCopyImageToBuffer(submission.cb,s.image,s.layout,buffer,1,&region);submission.finish();
  ++stats_.imageReadbacks;++stats_.submissions;staging.Read(buffer,data.data(),data.size());
}

void Programs::clearTargets(Targets& targets, bool clearDepth, float farDepth,uint32_t stencil) {
  if(stencil>255)throw std::invalid_argument("target stencil clear outside8-bit range");
  if (targets.device_ != device_) Fail("targets belong to a different device");
  auto submission = batch_ ? nullptr : std::make_unique<Submission>(device_, queue_, family_);
  const VkCommandBuffer cb = batch_ ? batch_->cb : submission->cb;
  const VkImageSubresourceRange colour{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}, depth{AspectOf(targets.depth.format), 0, 1, 0, 1};
  const VkClearColorValue zero{};
  for (auto& s : targets.colour) {
    Transition(cb, s, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    vkCmdClearColorImage(cb, s.image, s.layout, &zero, 1, &colour);
  }
  if (clearDepth) {
    Transition(cb, targets.depth, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkClearDepthStencilValue one{farDepth, stencil};
    vkCmdClearDepthStencilImage(cb, targets.depth.image, targets.depth.layout, &one, 1, &depth);
  }
  if (submission) { submission->finish(); ++stats_.submissions; }
}

void Programs::copySurface(Surface& source, Surface& destination) {
  if (!source.image || !destination.image || source.image == destination.image || source.layout == VK_IMAGE_LAYOUT_UNDEFINED ||
      source.format != destination.format || source.width != destination.width || source.height != destination.height ||
      source.depth != destination.depth || source.imageType != destination.imageType)
    Fail("surface copy format/dimensions/initialization");
  auto submission = batch_ ? nullptr : std::make_unique<Submission>(device_, queue_, family_);
  const VkCommandBuffer cb = batch_ ? batch_->cb : submission->cb;
  Transition(cb, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  Transition(cb, destination, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  std::vector<VkImageCopy> regions;
  for(auto aspect:{VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_ASPECT_STENCIL_BIT})if(AspectOf(source.format)&aspect) {
    const VkImageSubresourceLayers subresource{VkImageAspectFlags(aspect),0,0,1};
    regions.push_back({subresource,{0,0,0},subresource,{0,0,0},{source.width,source.height,source.depth}});
  }
  vkCmdCopyImage(cb, source.image, source.layout, destination.image, destination.layout, uint32_t(regions.size()), regions.data());
  if (submission) { submission->finish(); ++stats_.submissions; }
}

void Programs::readTargets(Targets& targets, std::span<std::vector<uint32_t>> colour, std::vector<uint32_t>& depth) {
  if (batch_) Fail("read targets after ending GPU batch");
  if (targets.device_ != device_ || colour.size() != targets.colour.size()) Fail("read target set differs");
  Bound bound{device_, {}, {}, {}, {}};
  vkGetPhysicalDeviceMemoryProperties(gpu_, &bound.mp);
  Submission submission(device_, queue_, family_);
  std::vector<VkBuffer> staging;
  auto copy = [&](Surface& s, std::vector<uint32_t>& out) {
    if (s.layout == VK_IMAGE_LAYOUT_UNDEFINED) Fail("read of an uninitialized target");
    out.resize(s.format==VK_FORMAT_D32_SFLOAT_S8_UINT?size_t(s.width)*s.height:MipBytes(s.format, s.width, s.height, 1) / 4);
    const VkBuffer b = bound.HostBuffer(nullptr, out.size() * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    staging.push_back(b);
    Transition(submission.cb, s, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    const auto aspect=(AspectOf(s.format)&VK_IMAGE_ASPECT_DEPTH_BIT)?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT;
    const VkBufferImageCopy region{0, 0, 0, {VkImageAspectFlags(aspect), 0, 0, 1}, {0, 0, 0}, {s.width, s.height, 1}};
    vkCmdCopyImageToBuffer(submission.cb, s.image, s.layout, b, 1, &region);
  };
  for (size_t i = 0; i < colour.size(); ++i) copy(targets.colour[i], colour[i]);
  copy(targets.depth, depth);
  submission.finish();
  ++stats_.submissions;
  stats_.imageReadbacks += colour.size() + 1;
  for (size_t i = 0; i < colour.size(); ++i) bound.Read(staging[i], colour[i].data(), colour[i].size() * 4);
  bound.Read(staging.back(), depth.data(), depth.size() * 4);
}

void Programs::readStencil(Targets& targets,std::vector<uint8_t>& stencil) {
  if(batch_||targets.device_!=device_||targets.depth.format!=VK_FORMAT_D32_SFLOAT_S8_UINT||
     targets.depth.layout==VK_IMAGE_LAYOUT_UNDEFINED)throw std::invalid_argument("stencil read target/batch differs");
  Bound bound{device_,{},{},{},{}};vkGetPhysicalDeviceMemoryProperties(gpu_,&bound.mp);
  stencil.resize(size_t(targets.width)*targets.height);
  const auto buffer=bound.HostBuffer(nullptr,stencil.size(),VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  Submission submission(device_,queue_,family_);
  Transition(submission.cb,targets.depth,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  const VkBufferImageCopy region{0,0,0,{VK_IMAGE_ASPECT_STENCIL_BIT,0,0,1},{0,0,0},{targets.width,targets.height,1}};
  vkCmdCopyImageToBuffer(submission.cb,targets.depth.image,targets.depth.layout,buffer,1,&region);
  submission.finish();++stats_.submissions;++stats_.imageReadbacks;
  bound.Read(buffer,stencil.data(),stencil.size());
}

VkImageView Programs::uploadTexture(VkCommandBuffer cb, Bound& allocation, Bound& uploads, const Image& i) {
    if(!i.data || !i.width || !i.height || !i.depth || !i.layers || !i.mips)
      throw std::invalid_argument("sampled image data/dimensions missing");
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    const bool cube = i.view == VK_IMAGE_VIEW_TYPE_CUBE || i.view == VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
    ici.flags = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    ici.imageType = i.view == VK_IMAGE_VIEW_TYPE_3D ? VK_IMAGE_TYPE_3D
                    : i.view == VK_IMAGE_VIEW_TYPE_1D || i.view == VK_IMAGE_VIEW_TYPE_1D_ARRAY ? VK_IMAGE_TYPE_1D
                                                                                                : VK_IMAGE_TYPE_2D;
    ici.format = i.format;
    ici.extent = {i.width, i.height, i.depth};
    ici.mipLevels = i.mips;
    ici.arrayLayers = i.layers;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const VkImage im = allocation.DeviceImage(ici);
    std::vector<VkBufferImageCopy> regions;
    size_t at = 0;
    for (uint32_t l = 0; l < i.layers; ++l)
      for (uint32_t m = 0; m < i.mips; ++m) {
        const uint32_t w = std::max(1u, i.width >> m), h = std::max(1u, i.height >> m), dd = std::max(1u, i.depth >> m);
        regions.push_back({at, 0, 0, {AspectOf(i.format), m, l, 1}, {0, 0, 0}, {w, h, dd}});
        at += MipBytes(i.format, w, h, dd);
      }
    if (at != i.data->size()) Fail("image data size does not match its mips");
    const VkBuffer staging = uploads.HostBuffer(i.data->data(), at, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    Barrier(cb, im, AspectOf(i.format), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    vkCmdCopyBufferToImage(cb, staging, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(regions.size()), regions.data());
    Barrier(cb, im, AspectOf(i.format), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    const VkImageViewMinLodCreateInfoEXT mlci{VK_STRUCTURE_TYPE_IMAGE_VIEW_MIN_LOD_CREATE_INFO_EXT, nullptr, i.minLod};
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, &mlci};
    vci.image = im;
    vci.viewType = i.view;
    vci.format = i.format;
    vci.components = i.swizzle;
    vci.subresourceRange = {AspectOf(i.format), 0, i.mips, 0, i.layers};
    VkImageView view;
    Check(vkCreateImageView(device_, &vci, nullptr, &view), "vkCreateImageView");
    allocation.imageViews.push_back(view);
    ++stats_.imageUploads;
    return view;
}

void Programs::readBuffer(DeviceBuffer& buffer, std::span<uint32_t> data) {
  if (batch_ || buffer.device_ != device_ || data.size_bytes() > buffer.bytes) Fail("buffer readback size/device/batch");
  Bound staging{device_, {}, {}, {}, {}};
  vkGetPhysicalDeviceMemoryProperties(gpu_, &staging.mp);
  const VkBuffer output = staging.HostBuffer(nullptr, data.size_bytes(), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  Submission submission(device_, queue_, family_);
  const VkMemoryBarrier dependency{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT};
  vkCmdPipelineBarrier(submission.cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &dependency, 0, nullptr, 0, nullptr);
  const VkBufferCopy copy{0, 0, data.size_bytes()};
  vkCmdCopyBuffer(submission.cb, buffer.buffer, output, 1, &copy);
  submission.finish();
  staging.Read(output, data.data(), data.size_bytes());
  ++stats_.bufferReadbacks, ++stats_.submissions;
}

std::unique_ptr<Programs::Texture> Programs::createTexture(const Image& image) {
  if (batch_ || image.resident) Fail("create static texture before beginning GPU batch");
  Bound allocation{device_, {}, {}, {}, {}}, uploads{device_, {}, {}, {}, {}};
  vkGetPhysicalDeviceMemoryProperties(gpu_, &allocation.mp);
  uploads.mp = allocation.mp;
  Submission submission(device_, queue_, family_);
  auto out = std::unique_ptr<Texture>(new Texture(device_));
  out->view = uploadTexture(submission.cb, allocation, uploads, image);
  out->image = allocation.images.back().first;
  out->memory = allocation.images.back().second;
  allocation.images.clear(), allocation.imageViews.clear();
  submission.finish();
  ++stats_.submissions;
  return out;
}

uint32_t Programs::programId(const std::vector<uint32_t>& program) {
  // A bounded sample selects a bucket without scanning large skin shaders twice. It never defines identity:
  // the owned whole-content comparison below also detects edits outside the sample and all hash collisions.
  size_t hash=program.size();
  const size_t stride=std::max(size_t(1),program.size()/16);
  for(size_t at=0;at<program.size();at+=stride)hash=(hash^program[at])*size_t(0x9e3779b9u);
  auto& bucket=programCodes_[hash];
  for(const auto& code:bucket)if(code.words==program)return code.id;
  if(nextProgramId_==std::numeric_limits<uint32_t>::max())throw std::length_error("MSM2 shader identity capacity");
  const uint32_t id=nextProgramId_++;bucket.push_back({program,id});return id;
}
void Programs::run(const Resources& r, const Draw* d, const std::vector<uint32_t>* cs, uint32_t groups, uint32_t groupsY, uint32_t groupsZ, DeviceBuffer* indirect, size_t indirectOffset) {
  if(!r.nullSampledImages.empty() && !nullDescriptor_)
    throw std::invalid_argument("native null descriptors are not enabled on this device");
  for(const auto& image:r.images)
    if((!image.resident && (!image.data || !image.width || !image.height || !image.depth || !image.layers || !image.mips)) ||
       (image.resident && !image.resident->view))
      throw std::invalid_argument("sampled image data/resource missing");
  for(const auto& image:r.residentImages)
    if(!image.surface || !image.surface->image || !image.surface->view || image.surface->layout==VK_IMAGE_LAYOUT_UNDEFINED)
      throw std::invalid_argument("resident image is missing or uninitialized");
  for(const auto& s:r.samplers) {
    if(bool(s.customBorder)!=(s.border==VK_BORDER_COLOR_FLOAT_CUSTOM_EXT)||
       (s.customBorder&&(!customBorderColorWithoutFormat_||
         std::any_of(s.customBorder->begin(),s.customBorder->end(),[](float colour){return !std::isfinite(colour);}))))
      throw std::invalid_argument("native custom border colour is invalid or not enabled on this device");
    if(!std::isfinite(s.bias)||!std::isfinite(s.minLod)||!std::isfinite(s.maxLod)||
       !std::isfinite(s.anisotropy)||s.maxLod<s.minLod||std::abs(s.bias)>limits_.maxSamplerLodBias||
       s.anisotropy<0||s.anisotropy>limits_.maxSamplerAnisotropy)
      throw std::invalid_argument("sampler scalar state outside device limits");
    const auto address=[](VkSamplerAddressMode mode){return mode>=VK_SAMPLER_ADDRESS_MODE_REPEAT&&mode<=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;};
    if(!address(s.address)||!address(s.addressV.value_or(s.address))||!address(s.addressW.value_or(s.address))||
       (s.filter!=VK_FILTER_NEAREST&&s.filter!=VK_FILTER_LINEAR)||
       (s.magFilter&&*s.magFilter!=VK_FILTER_NEAREST&&*s.magFilter!=VK_FILTER_LINEAR)||
       (s.mipmap!=VK_SAMPLER_MIPMAP_MODE_NEAREST&&s.mipmap!=VK_SAMPLER_MIPMAP_MODE_LINEAR)||
       s.compare<VK_COMPARE_OP_NEVER||s.compare>VK_COMPARE_OP_ALWAYS||
       ((s.border<VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK||s.border>VK_BORDER_COLOR_INT_OPAQUE_WHITE)&&
        s.border!=VK_BORDER_COLOR_FLOAT_CUSTOM_EXT))
      throw std::invalid_argument("unsupported sampler filter/address/compare/border state");
  }
  if(d) {
    const Surface* depth=d->resident?&d->resident->depth:d->borrowedDepth;
    if((depth&&(depth->depth!=1||depth->imageType!=VK_IMAGE_TYPE_2D))||
       (d->resident&&std::any_of(d->resident->colour.begin(),d->resident->colour.end(),
        [](const auto& s){return s.depth!=1||s.imageType!=VK_IMAGE_TYPE_2D;})))
      throw std::invalid_argument("3D volumes cannot be used as draw attachments");
    if(depth&&depth->format==VK_FORMAT_D32_SFLOAT_S8_UINT&&!depth->attachmentView)
      throw std::invalid_argument("retained depth/stencil attachment view missing");
    if(d->stencilReference&&(*d->stencilReference>255||!depth||depth->format!=VK_FORMAT_D32_SFLOAT_S8_UINT||!depth->attachmentView))
      throw std::invalid_argument("draw stencil requires an8-bit retained stencil attachment");
    if(!d->vs || d->vs->empty() || (d->fs&&d->fs->empty()) || (d->gs&&d->gs->empty()) || !d->width || !d->height)
      throw std::invalid_argument("draw program/dimensions missing");
    const size_t colours=d->resident?d->resident->colour.size():d->targets.size();
    if(!d->fs&&colours)throw std::invalid_argument("a draw without a fragment stage must be depth-only");
    if(d->borrowedDepth) {
      const auto& depth=*d->borrowedDepth;
      if(d->resident || !d->targets.empty() || d->depth || !depth.image || !depth.view ||
         (depth.format!=VK_FORMAT_D32_SFLOAT&&depth.format!=VK_FORMAT_D32_SFLOAT_S8_UINT) || depth.width!=d->width || depth.height!=d->height ||
         depth.layout==VK_IMAGE_LAYOUT_UNDEFINED)throw std::invalid_argument("borrowed draw depth differs or is uninitialized");
    }
    if(d->region) {
      const auto& region=*d->region;
      if(region.offset.x<0 || region.offset.y<0 || !region.extent.width || !region.extent.height ||
         uint64_t(region.offset.x)+region.extent.width>d->width ||
         uint64_t(region.offset.y)+region.extent.height>d->height)throw std::invalid_argument("draw region outside attachment");
    }
    if(d->depthBias)for(float factor:*d->depthBias)
      if(!std::isfinite(factor))throw std::invalid_argument("nonfinite draw depth bias");
    if((d->cull&~VkCullModeFlags(VK_CULL_MODE_FRONT_AND_BACK))||
       (d->frontFace!=VK_FRONT_FACE_COUNTER_CLOCKWISE&&d->frontFace!=VK_FRONT_FACE_CLOCKWISE))
      throw std::invalid_argument("invalid draw culling state");
    if(d->depthCompare&&(*d->depthCompare<VK_COMPARE_OP_NEVER||*d->depthCompare>VK_COMPARE_OP_ALWAYS))
      throw std::invalid_argument("invalid draw depth comparison");
    if(d->conservativeRaster&&!conservativeRasterization_)
      throw std::invalid_argument("native conservative rasterization is not enabled on this device");
    if(d->indices) {
      if(d->indices->size()>UINT32_MAX||uint64_t(d->firstIndex)+d->indexCount.value_or(uint32_t(d->indices->size()))>d->indices->size())
        throw std::invalid_argument("indexed draw range outside source buffer");
    }else if(d->indexCount||d->firstIndex||d->baseVertex)
      throw std::invalid_argument("indexed range requires an index buffer");
  }
  if (d && !r.storageImages.empty()) Fail("storage images are for compute");
  if (d && d->residentIndices && (!d->indices || d->residentIndices->device_ != device_ ||
      d->residentIndices->bytes < d->indices->size()*2)) Fail("resident index buffer differs");
  if (d && d->resident && (d->resident->device_ != device_ || d->resident->width != d->width ||
      d->resident->height != d->height || !d->targets.empty() || d->depth)) Fail("resident draw targets differ");
  if (batch_) {
    if (!r.storageImages.empty() || (d && !d->resident&&!d->borrowedDepth)) Fail("CPU image outputs cannot be used in a GPU batch");
    for (const Buffer& b : r.buffers)
      if (b.kind == BufferKind::StorageTexel && !b.resident) Fail("CPU buffer outputs cannot be used in a GPU batch");
  }
  auto allocation = std::make_unique<Bound>(Bound{device_, {}, {}, {}, {}});
  Bound& bound = *allocation;
  bound.pool=hostBuffers_;
  vkGetPhysicalDeviceMemoryProperties(gpu_, &bound.mp);

  // Layout: per set, per binding the descriptor types and count (highest element + 1).
  std::map<uint32_t, std::map<uint32_t, std::pair<std::set<VkDescriptorType>, uint32_t>>> layout;
  std::set<std::array<uint32_t,3>> occupied;
  auto place = [&](const At& at, VkDescriptorType t) {
    // Mutable heaps may have different types at different elements, but one element has one live resource.
    if(!occupied.insert({at.set,at.binding,at.element}).second)
      throw std::invalid_argument("duplicate MSM2 resource at set"+std::to_string(at.set)+
                                  " binding"+std::to_string(at.binding)+" element"+std::to_string(at.element));
    auto& [types, count] = layout[at.set][at.binding];
    types.insert(t);
    count = std::max(count, at.element + 1);
  };
  for (const Buffer& b : r.buffers) place(b.at, TypeOf(b.kind));
  for (const Image& i : r.images) place(i.at, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE);
  for (const At& at : r.nullSampledImages) place(at, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE);
  for (const Sampler& s : r.samplers) place(s.at, VK_DESCRIPTOR_TYPE_SAMPLER);
  for (const StorageImage& s : r.storageImages) place(s.at, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
  for (const ResidentImage& i : r.residentImages) {
    if (i.type != VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE && i.type != VK_DESCRIPTOR_TYPE_STORAGE_IMAGE) Fail("resident image descriptor type");
    place(i.at, i.type);
  }
  const uint32_t nsets = layout.empty() ? 0 : layout.rbegin()->first + 1;
  // Pipeline compatibility depends on the declared layout, attachments and programs, never on resource
  // addresses. Program IDs refer to owned, whole-content-checked code, never just a hash or borrowed address.
  // Different programs usually share a large layout. Compare owned program
  // identities first; retain the complete layout/state as exact key fields.
  std::vector<uint32_t> key{d ? 1u : 0u};
  auto programKey = [&](const std::vector<uint32_t>& program) {
    key.push_back(programId(program));
  };
  if(d) {
    programKey(*d->vs);key.push_back(bool(d->gs));if(d->gs)programKey(*d->gs);
    key.push_back(bool(d->fs));if(d->fs)programKey(*d->fs);
  }else programKey(*cs);
  key.insert(key.end(),{uint32_t(r.pushConstants.size()),nsets});
  for (const auto& [s, bs] : layout) {
    key.insert(key.end(), {s, uint32_t(bs.size())});
    for (const auto& [binding, tc] : bs) {
      key.insert(key.end(), {binding, tc.second, uint32_t(tc.first.size())});
      for (VkDescriptorType type : tc.first) key.push_back(uint32_t(type));
    }
  }
  if (d) {
    key.push_back(uint32_t(d->resident ? d->resident->colour.size() : d->targets.size()));
    if (d->resident) for (const auto& s : d->resident->colour) key.push_back(uint32_t(s.format));
    else for (const auto& t : d->targets) key.push_back(uint32_t(t.format));
    key.push_back(d->reversedDepth);
    key.push_back(d->inclusiveDepth);key.push_back(bool(d->depthBias));
    key.push_back(bool(d->depthCompare));if(d->depthCompare)key.push_back(uint32_t(*d->depthCompare));
    key.push_back(d->depthWrite);key.push_back(d->conservativeRaster);
    key.push_back(d->cull);key.push_back(uint32_t(d->frontFace));
    const Surface* depth=d->resident?&d->resident->depth:d->borrowedDepth;
    key.push_back(depth?uint32_t(depth->format):uint32_t(VK_FORMAT_D32_SFLOAT));
    key.push_back(bool(d->stencilReference));if(d->stencilReference)key.push_back(*d->stencilReference);
    if(d->depthBias)for(float factor:*d->depthBias)key.push_back(std::bit_cast<uint32_t>(factor));
  }
  auto [cached, fresh] = pipelines_.try_emplace(std::move(key));
  if (fresh) {
    cached->second = std::make_unique<Pipeline>();
    cached->second->device = device_;
    cached->second->sets.resize(nsets);
  }
  Pipeline& compiled = *cached->second;
  const auto& setLayouts = compiled.sets;
  std::vector<std::vector<VkDescriptorType>> mutableLists;
  for (const auto& [s, bs] : layout)
    for (const auto& [binding, tc] : bs)
      if (tc.first.size() > 1) mutableLists.emplace_back(tc.first.begin(), tc.first.end());
  if (fresh) for (uint32_t s = 0; s < nsets; ++s) {
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    std::vector<VkMutableDescriptorTypeListEXT> lists;
    for (auto& [binding, tc] : layout[s]) {
      const bool mut = tc.first.size() > 1;
      const VkDescriptorType t = mut ? VK_DESCRIPTOR_TYPE_MUTABLE_EXT : *tc.first.begin();
      bindings.push_back({binding, t, tc.second, VK_SHADER_STAGE_ALL, nullptr});
      const auto list = std::find(mutableLists.begin(), mutableLists.end(), std::vector<VkDescriptorType>(tc.first.begin(), tc.first.end()));
      lists.push_back(mut ? VkMutableDescriptorTypeListEXT{uint32_t(list->size()), list->data()} : VkMutableDescriptorTypeListEXT{});
    }
    VkMutableDescriptorTypeCreateInfoEXT mci{VK_STRUCTURE_TYPE_MUTABLE_DESCRIPTOR_TYPE_CREATE_INFO_EXT};
    mci.mutableDescriptorTypeListCount = uint32_t(lists.size());
    mci.pMutableDescriptorTypeLists = lists.data();
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, &mci};
    lci.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT;
    lci.bindingCount = uint32_t(bindings.size());
    lci.pBindings = bindings.data();
    Check(vkCreateDescriptorSetLayout(device_, &lci, nullptr, &compiled.sets[s]), "vkCreateDescriptorSetLayout");
  }
  // One descriptor buffer holds every set, each at an aligned offset; a binding's elements are one descriptor apart (the
  // largest of its types' for a mutable one).
  const VkPhysicalDeviceDescriptorBufferPropertiesEXT& db = descriptorBuffer_;
  auto sizeOf = [&](VkDescriptorType t) -> size_t {
    switch (t) {
      case VK_DESCRIPTOR_TYPE_SAMPLER: return db.samplerDescriptorSize;
      case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE: return db.sampledImageDescriptorSize;
      case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE: return db.storageImageDescriptorSize;
      case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER: return db.robustUniformTexelBufferDescriptorSize;
      case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER: return db.robustStorageTexelBufferDescriptorSize;
      case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER: return db.robustUniformBufferDescriptorSize;
      case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER: return db.robustStorageBufferDescriptorSize;
      default: Fail("descriptor type");
    }
  };
  std::vector<VkDeviceSize> setOffsets(nsets);
  VkDeviceSize descriptorBytes = 0;
  for (uint32_t s = 0; s < nsets; ++s) {
    setOffsets[s] = descriptorBytes;
    VkDeviceSize n;
    layoutSize_(device_, setLayouts[s], &n);
    const VkDeviceSize align = db.descriptorBufferOffsetAlignment;
    descriptorBytes = (descriptorBytes + n + align - 1) / align * align;
  }
  std::vector<uint8_t> descriptors(std::max<VkDeviceSize>(descriptorBytes, 16));

  auto submission = batch_ ? nullptr : std::make_unique<Submission>(device_, queue_, family_);
  const VkCommandBuffer cb = batch_ ? batch_->cb : submission->cb;
  const VkMemoryBarrier dependency{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT,
                                   VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &dependency, 0, nullptr, 0, nullptr);

  auto write = [&](const At& at, VkDescriptorType t, VkDescriptorDataEXT data) {
    VkDeviceSize offset;
    bindingOffset_(device_, setLayouts[at.set], at.binding, &offset);
    size_t stride = 0;
    for (VkDescriptorType u : layout[at.set][at.binding].first) stride = std::max(stride, sizeOf(u));
    const VkDescriptorGetInfoEXT gi{VK_STRUCTURE_TYPE_DESCRIPTOR_GET_INFO_EXT, nullptr, t, data};
    getDescriptor_(device_, &gi, sizeOf(t), &descriptors[setOffsets[at.set] + offset + at.element * stride]);
  };
  std::vector<VkBuffer> storage(r.buffers.size(), VK_NULL_HANDLE);
  for (size_t i = 0; i < r.buffers.size(); ++i) {
    const Buffer& b = r.buffers[i];
    const VkBufferUsageFlags usage = b.kind == BufferKind::Uniform        ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT
                                     : b.kind == BufferKind::UniformTexel ? VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT
                                     : b.kind == BufferKind::Storage      ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
                                                                          : VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT;
    if (b.resident && b.resident->device_ != device_) Fail("buffer belongs to another device");
    if (!b.resident && !b.data) Fail("buffer has no data or resident resource");
    const VkBuffer buf = b.resident ? b.resident->buffer : bound.HostBuffer(b.data->data(), b.data->size() * 4, usage);
    if (!b.resident) ++stats_.bufferUploads;
    const bool texel = b.kind == BufferKind::UniformTexel || b.kind == BufferKind::StorageTexel;
    const VkDescriptorAddressInfoEXT ai{VK_STRUCTURE_TYPE_DESCRIPTOR_ADDRESS_INFO_EXT, nullptr, bound.Address(buf), b.resident ? b.resident->bytes : b.data->size() * 4,
                                        texel ? b.format : VK_FORMAT_UNDEFINED};
    VkDescriptorDataEXT data;
    data.pUniformBuffer = &ai;  // every buffer member of the union is this pointer type
    write(b.at, TypeOf(b.kind), data);
    if (b.kind == BufferKind::StorageTexel && !b.resident) storage[i] = buf;
  }
  for (const Image& i : r.images) {
    if (i.resident && i.resident->device_ != device_) Fail("texture belongs to another device");
    const VkImageView view = i.resident ? i.resident->view : uploadTexture(cb, bound, bound, i);
    const VkDescriptorImageInfo ii{VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorDataEXT data;
    data.pSampledImage = &ii;
    write(i.at, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, data);
  }
  // VkDescriptorDataEXT permits a NULL pSampledImage when nullDescriptor is enabled.
  // https://docs.vulkan.org/refpages/latest/refpages/source/VkDescriptorDataEXT.html
  for(const At& at:r.nullSampledImages)write(at,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,VkDescriptorDataEXT{});
  // Several descriptors may view one image (environment cube and cube-array). Transition it once and keep
  // every alias coherent. Simultaneous UAV/SRV views use GENERAL for both descriptors.
  std::map<VkImage,VkImageLayout> imageLayouts;
  for (const ResidentImage& i : r.residentImages) {
    if (!i.surface || i.surface->layout == VK_IMAGE_LAYOUT_UNDEFINED) Fail("resident image is uninitialized");
    auto [it,fresh]=imageLayouts.emplace(i.surface->image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if(i.type==VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)it->second=VK_IMAGE_LAYOUT_GENERAL;
  }
  std::set<VkImage> transitioned;
  for (const ResidentImage& i : r.residentImages) {
    const auto target=imageLayouts.at(i.surface->image);
    if(transitioned.insert(i.surface->image).second)Transition(cb,*i.surface,target);
    else i.surface->layout=target;
    const VkDescriptorImageInfo ii{VK_NULL_HANDLE, i.surface->view, i.surface->layout};
    VkDescriptorDataEXT data;
    data.pSampledImage = &ii;
    write(i.at, i.type, data);
  }
  for (const Sampler& s : r.samplers) {
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    VkSamplerCustomBorderColorCreateInfoEXT custom{VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT};
    if(s.customBorder) {
      std::copy(s.customBorder->begin(),s.customBorder->end(),custom.customBorderColor.float32);
      custom.format=VK_FORMAT_UNDEFINED;sci.pNext=&custom;
    }
    sci.minFilter = s.filter;sci.magFilter=s.magFilter.value_or(s.filter);
    sci.mipmapMode = s.mipmap;
    sci.addressModeU = s.address;sci.addressModeV=s.addressV.value_or(s.address);sci.addressModeW=s.addressW.value_or(s.address);
    sci.mipLodBias=s.bias;sci.minLod=s.minLod;sci.maxLod=s.maxLod;sci.borderColor=s.border;
    sci.anisotropyEnable = s.anisotropy > 0;
    sci.maxAnisotropy = s.anisotropy;
    sci.compareEnable = s.comparison.value_or(s.compare != VK_COMPARE_OP_NEVER);
    sci.compareOp = s.compare;
    std::array<uint32_t,18> state{uint32_t(sci.minFilter),uint32_t(sci.mipmapMode),uint32_t(sci.addressModeU),
      uint32_t(sci.compareOp),std::bit_cast<uint32_t>(sci.maxAnisotropy),uint32_t(sci.addressModeV),
      uint32_t(sci.addressModeW),uint32_t(sci.magFilter),std::bit_cast<uint32_t>(sci.mipLodBias),
      std::bit_cast<uint32_t>(sci.minLod),std::bit_cast<uint32_t>(sci.maxLod),uint32_t(sci.borderColor),uint32_t(sci.compareEnable)};
    state[13]=bool(s.customBorder);
    if(s.customBorder)for(size_t channel=0;channel<4;++channel)state[14+channel]=std::bit_cast<uint32_t>((*s.customBorder)[channel]);
    auto [cached,fresh]=samplers_.try_emplace(state,VK_NULL_HANDLE);
    if(fresh){Check(vkCreateSampler(device_,&sci,nullptr,&cached->second),"vkCreateSampler");++stats_.samplerBuilds;}
    VkDescriptorDataEXT data;
    data.pSampler = &cached->second;
    write(s.at, VK_DESCRIPTOR_TYPE_SAMPLER, data);
  }

  std::vector<VkImage> storageImages;
  for (const StorageImage& s : r.storageImages) {
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = s.format;
    ici.extent = {s.width, s.height, 1};
    ici.mipLevels = ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const VkImage im = bound.DeviceImage(ici);
    storageImages.push_back(im);
    Barrier(cb, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (s.initial) {
      const size_t bytes = MipBytes(s.format, s.width, s.height, 1);
      if (s.initial->size() * 4 != bytes) Fail("storage image initial data size");
      const VkBuffer staging = bound.HostBuffer(s.initial->data(), bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
      const VkBufferImageCopy region{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {s.width, s.height, 1}};
      vkCmdCopyBufferToImage(cb, staging, im, VK_IMAGE_LAYOUT_GENERAL, 1, &region);
    } else {
      const VkClearColorValue zero{};
      vkCmdClearColorImage(cb, im, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
    }
    Barrier(cb, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = im;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = s.format;
    vci.subresourceRange = range;
    VkImageView view;
    Check(vkCreateImageView(device_, &vci, nullptr, &view), "vkCreateImageView");
    bound.imageViews.push_back(view);
    const VkDescriptorImageInfo ii{VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_GENERAL};
    VkDescriptorDataEXT data;
    data.pStorageImage = &ii;
    write(s.at, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, data);
  }
  const VkBufferUsageFlags descriptorUsage =
      VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT | VK_BUFFER_USAGE_SAMPLER_DESCRIPTOR_BUFFER_BIT_EXT;
  const VkBuffer descriptorBuffer = bound.HostBuffer(descriptors.data(), descriptors.size(), descriptorUsage);
  const VkDescriptorBufferBindingInfoEXT descriptorBinding{VK_STRUCTURE_TYPE_DESCRIPTOR_BUFFER_BINDING_INFO_EXT, nullptr,
                                                           bound.Address(descriptorBuffer), descriptorUsage};
  const std::vector<uint32_t> bufferIndices(nsets, 0);
  auto bindDescriptors = [&](VkPipelineBindPoint point, VkPipelineLayout pipelineLayout) {
    if (!nsets) return;
    bindDescriptorBuffers_(cb, 1, &descriptorBinding);
    setDescriptorBufferOffsets_(cb, point, pipelineLayout, 0, nsets, bufferIndices.data(), setOffsets.data());
  };

  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = nsets;
  plci.pSetLayouts = setLayouts.data();
  const VkPushConstantRange push{VK_SHADER_STAGE_ALL, 0, uint32_t(r.pushConstants.size() * 4)};
  plci.pushConstantRangeCount = r.pushConstants.empty() ? 0 : 1;
  plci.pPushConstantRanges = &push;
  if (fresh) Check(vkCreatePipelineLayout(device_, &plci, nullptr, &compiled.layout), "vkCreatePipelineLayout");
  const VkPipelineLayout pipelineLayout = compiled.layout;
  auto module = [&](const std::vector<uint32_t>& spirv) {
    VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    smci.codeSize = spirv.size() * 4;
    smci.pCode = spirv.data();
    VkShaderModule m;
    Check(vkCreateShaderModule(device_, &smci, nullptr, &m), "vkCreateShaderModule");
    return m;
  };
  std::vector<VkShaderModule> modules;
  VkPipeline& pipeline = compiled.pipeline;
  const VkPipelineBindPoint point = d ? VK_PIPELINE_BIND_POINT_GRAPHICS : VK_PIPELINE_BIND_POINT_COMPUTE;
  std::vector<VkImage> targets;
  std::vector<VkBuffer> readback;
  VkBuffer depthReadback = VK_NULL_HANDLE;
  if (!d) {
    if (fresh) {
      modules.push_back(module(*cs));
      VkComputePipelineCreateInfo cpci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
      cpci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, modules[0], "main", nullptr};
      cpci.flags = VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT;
      cpci.layout = pipelineLayout;
      Check(vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &cpci, nullptr, &pipeline), "vkCreateComputePipelines");
    }
    vkCmdBindPipeline(cb, point, pipeline);
    bindDescriptors(point, pipelineLayout);
    if (!r.pushConstants.empty()) vkCmdPushConstants(cb, pipelineLayout, VK_SHADER_STAGE_ALL, 0, push.size, r.pushConstants.data());
    if (indirect) vkCmdDispatchIndirect(cb, indirect->buffer, indirectOffset);
    else vkCmdDispatch(cb, groups, groupsY, groupsZ);
    for (size_t k = 0; k < storageImages.size(); ++k) {
      const StorageImage& s = r.storageImages[k];
      readback.push_back(bound.HostBuffer(nullptr, MipBytes(s.format, s.width, s.height, 1), VK_BUFFER_USAGE_TRANSFER_DST_BIT));
      Barrier(cb, storageImages[k], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      const VkBufferImageCopy region{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {s.width, s.height, 1}};
      vkCmdCopyImageToBuffer(cb, storageImages[k], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.back(), 1, &region);
    }
  } else {
    std::vector<VkPipelineShaderStageCreateInfo> stages;
    auto stage = [&](VkShaderStageFlagBits kind, const std::vector<uint32_t>* code) {
      if (!code) return;
      VkShaderModule handle=VK_NULL_HANDLE;
      if (fresh) {handle=module(*code);modules.push_back(handle);}
      stages.push_back({VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,kind,handle,"main",nullptr});
    };
    stage(VK_SHADER_STAGE_VERTEX_BIT,d->vs);
    stage(VK_SHADER_STAGE_GEOMETRY_BIT,d->gs);
    stage(VK_SHADER_STAGE_FRAGMENT_BIT,d->fs);
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkRect2D scissor=d->region.value_or(VkRect2D{{0,0},{d->width,d->height}});
    const VkViewport viewport{float(scissor.offset.x),float(scissor.offset.y)+(d->nativeClipY?float(scissor.extent.height):0.f),
                               float(scissor.extent.width),d->nativeClipY?-float(scissor.extent.height):float(scissor.extent.height),0,1};
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    const VkDynamicState dynamicStates[]{VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    VkPipelineRasterizationConservativeStateCreateInfoEXT conservative{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_CONSERVATIVE_STATE_CREATE_INFO_EXT};
    if(d->conservativeRaster) {
      conservative.conservativeRasterizationMode=VK_CONSERVATIVE_RASTERIZATION_MODE_OVERESTIMATE_EXT;
      rs.pNext=&conservative;
    }
    rs.cullMode = d->cull;rs.frontFace=d->frontFace;
    rs.lineWidth = 1;
    if(d->depthBias) {
      rs.depthBiasEnable=VK_TRUE;
      rs.depthBiasConstantFactor=(*d->depthBias)[0];rs.depthBiasSlopeFactor=(*d->depthBias)[1];
    }
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable=VK_TRUE;ds.depthWriteEnable=d->depthWrite;
    ds.depthCompareOp=d->depthCompare.value_or(d->reversedDepth ? (d->inclusiveDepth?VK_COMPARE_OP_GREATER_OR_EQUAL:VK_COMPARE_OP_GREATER) :
                                                               (d->inclusiveDepth?VK_COMPARE_OP_LESS_OR_EQUAL:VK_COMPARE_OP_LESS));
    if(d->stencilReference) {
      ds.stencilTestEnable=VK_TRUE;
      ds.front=ds.back={VK_STENCIL_OP_KEEP,VK_STENCIL_OP_KEEP,VK_STENCIL_OP_KEEP,VK_COMPARE_OP_EQUAL,255,255,*d->stencilReference};
    }
    std::vector<VkFormat> formats;
    if (d->resident) for (const Surface& s : d->resident->colour) formats.push_back(s.format);
    else for (const Target& t : d->targets) formats.push_back(t.format);
    std::vector<VkPipelineColorBlendAttachmentState> blends(formats.size());
    for (auto& b : blends) b.colorWriteMask = 0xf;
    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = uint32_t(blends.size());
    cbs.pAttachments = blends.data();
    VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rci.colorAttachmentCount = uint32_t(formats.size());
    rci.pColorAttachmentFormats = formats.data();
    const Surface* suppliedDepth=d->resident?&d->resident->depth:d->borrowedDepth;
    rci.depthAttachmentFormat = suppliedDepth?suppliedDepth->format:VK_FORMAT_D32_SFLOAT;
    const bool stencil=rci.depthAttachmentFormat==VK_FORMAT_D32_SFLOAT_S8_UINT;
    if(stencil)rci.stencilAttachmentFormat=rci.depthAttachmentFormat;
    VkGraphicsPipelineCreateInfo gpci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rci};
    gpci.stageCount = uint32_t(stages.size());
    gpci.pStages = stages.data();
    gpci.pVertexInputState = &vi;
    gpci.pInputAssemblyState = &ia;
    gpci.pViewportState = &vp;
    gpci.pRasterizationState = &rs;
    gpci.pMultisampleState = &ms;
    gpci.pDepthStencilState = &ds;
    gpci.pColorBlendState = &cbs;
    gpci.pDynamicState = &dynamic;
    gpci.flags = VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT;
    gpci.layout = pipelineLayout;
    if (fresh) Check(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &gpci, nullptr, &pipeline), "vkCreateGraphicsPipelines");

    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.extent = {d->width, d->height, 1};
    ici.mipLevels = ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    std::vector<VkRenderingAttachmentInfo> colour;
    auto view2d = [&](VkImage im, VkFormat f, VkImageAspectFlags aspect) {
      VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      vci.image = im;
      vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
      vci.format = f;
      vci.subresourceRange = {aspect, 0, 1, 0, 1};
      VkImageView v;
      Check(vkCreateImageView(device_, &vci, nullptr, &v), "vkCreateImageView");
      bound.imageViews.push_back(v);
      return v;
    };
    if (d->resident) for (Surface& s : d->resident->colour) {
      if (s.layout == VK_IMAGE_LAYOUT_UNDEFINED) Fail("draw to an uninitialized resident target");
      Transition(cb, s, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
      a.imageView = s.view;
      a.imageLayout = s.layout;
      a.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      colour.push_back(a);
    }
    for (const Target& t : d->targets) {
      ici.format = t.format;
      ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
      const VkImage im = bound.DeviceImage(ici);
      targets.push_back(im);
      if (t.initial) {
        const size_t bytes = MipBytes(t.format, d->width, d->height, 1);
        if (t.initial->size() * 4 != bytes) Fail("target initial data size");
        const VkBuffer staging = bound.HostBuffer(t.initial->data(), bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        Barrier(cb, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        const VkBufferImageCopy region{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {d->width, d->height, 1}};
        vkCmdCopyBufferToImage(cb, staging, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        Barrier(cb, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      } else {
        Barrier(cb, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      }
      VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
      a.imageView = view2d(im, t.format, VK_IMAGE_ASPECT_COLOR_BIT);
      a.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      a.loadOp = t.initial ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
      a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      colour.push_back(a);
    }
    ici.format = VK_FORMAT_D32_SFLOAT;
    ici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    Surface* retainedDepth=d->resident?&d->resident->depth:d->borrowedDepth;
    const VkImage depth = retainedDepth ? retainedDepth->image : bound.DeviceImage(ici);
    const bool loadDepth = retainedDepth || (d->depth && !d->depth->empty());
    if (retainedDepth) {
      if (retainedDepth->layout == VK_IMAGE_LAYOUT_UNDEFINED) Fail("draw to uninitialized resident depth");
      Transition(cb, *retainedDepth, stencil?VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    } else if (loadDepth) {
      if (d->depth->size() != size_t(d->width) * d->height) Fail("depth initial data size");
      const VkBuffer staging = bound.HostBuffer(d->depth->data(), d->depth->size() * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
      Barrier(cb, depth, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      const VkBufferImageCopy region{0, 0, 0, {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, {0, 0, 0}, {d->width, d->height, 1}};
      vkCmdCopyBufferToImage(cb, staging, depth, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
      Barrier(cb, depth, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    } else {
      Barrier(cb, depth, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = retainedDepth ? (stencil?retainedDepth->attachmentView:retainedDepth->view) : view2d(depth, VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT);
    da.imageLayout = stencil?VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = loadDepth ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
    da.storeOp = retainedDepth || d->depth ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    da.clearValue.depthStencil = {d->reversedDepth ? 0.f : 1.f, 0};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = scissor;
    ri.layerCount = 1;
    ri.colorAttachmentCount = uint32_t(colour.size());
    ri.pColorAttachments = colour.data();
    ri.pDepthAttachment = &da;
    if(stencil)ri.pStencilAttachment=&da;
    vkCmdBeginRendering(cb, &ri);
    vkCmdBindPipeline(cb, point, pipeline);
    vkCmdSetViewport(cb,0,1,&viewport);
    vkCmdSetScissor(cb,0,1,&scissor);
    bindDescriptors(point, pipelineLayout);
    if (!r.pushConstants.empty()) vkCmdPushConstants(cb, pipelineLayout, VK_SHADER_STAGE_ALL, 0, push.size, r.pushConstants.data());
    if (d->indices) {
      const VkBuffer indices = d->residentIndices ? d->residentIndices->buffer :
                                 bound.HostBuffer(d->indices->data(), d->indices->size() * 2, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
      vkCmdBindIndexBuffer(cb, indices, 0, VK_INDEX_TYPE_UINT16);
      vkCmdDrawIndexed(cb, d->indexCount.value_or(uint32_t(d->indices->size())), d->instances,
                       d->firstIndex,d->baseVertex,d->firstInstance);
    } else {
      vkCmdDraw(cb, d->vertices, d->instances, 0, d->firstInstance);
    }
    vkCmdEndRendering(cb);
    if (d->depth) {
      depthReadback = bound.HostBuffer(nullptr, size_t(d->width) * d->height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
      Barrier(cb, depth, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      const VkBufferImageCopy region{0, 0, 0, {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, {0, 0, 0}, {d->width, d->height, 1}};
      vkCmdCopyImageToBuffer(cb, depth, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, depthReadback, 1, &region);
    }
    for (size_t t = 0; t < targets.size(); ++t) {
      const size_t bytes = MipBytes(d->targets[t].format, d->width, d->height, 1);
      readback.push_back(bound.HostBuffer(nullptr, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT));
      Barrier(cb, targets[t], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      const VkBufferImageCopy region{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {d->width, d->height, 1}};
      vkCmdCopyImageToBuffer(cb, targets[t], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.back(), 1, &region);
    }
  }
  if (submission) { submission->finish(); ++stats_.submissions; }
  if (fresh) ++stats_.pipelineBuilds;
  stats_.imageReadbacks += readback.size() + (depthReadback ? 1 : 0);

  if (depthReadback) {
    d->depth->resize(size_t(d->width) * d->height);
    bound.Read(depthReadback, d->depth->data(), d->depth->size() * 4);
  }

  for (size_t i = 0; i < r.buffers.size(); ++i)
    if (storage[i] != VK_NULL_HANDLE) bound.Read(storage[i], r.buffers[i].data->data(), r.buffers[i].data->size() * 4);
  for (size_t t = 0; t < readback.size(); ++t) {
    const VkFormat f = d ? d->targets[t].format : r.storageImages[t].format;
    std::vector<uint32_t>& out = d ? *d->targets[t].data : *r.storageImages[t].data;
    out.resize(d ? MipBytes(f, d->width, d->height, 1) / 4 : MipBytes(f, r.storageImages[t].width, r.storageImages[t].height, 1) / 4);
    bound.Read(readback[t], out.data(), out.size() * 4);
  }
  for (VkShaderModule m : modules) vkDestroyShaderModule(device_, m, nullptr);
  if (batch_) batch_->resources.push_back(std::move(allocation));
}

}  // namespace tse::vk
