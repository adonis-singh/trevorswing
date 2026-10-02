#include "vk_compute.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace {

void Check(VkResult r, const char* what) {
  if (r == VK_SUCCESS) return;
  std::fprintf(stderr, "vk_compute: %s failed (%d)\n", what, int(r));
  std::abort();
}

}  // namespace

VkCompute::VkCompute() {
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  Check(vkCreateInstance(&ici, nullptr, &instance_), "vkCreateInstance");
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(instance_, &n, nullptr);
  std::vector<VkPhysicalDevice> gpus(n);
  vkEnumeratePhysicalDevices(instance_, &n, gpus.data());
  gpu_ = VK_NULL_HANDLE;
  for (VkPhysicalDevice d : gpus) {
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(d, &p);
    if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) gpu_ = d;
  }
  if (gpu_ == VK_NULL_HANDLE) Check(VK_ERROR_INITIALIZATION_FAILED, "finding a discrete GPU");
  vkGetPhysicalDeviceQueueFamilyProperties(gpu_, &n, nullptr);
  std::vector<VkQueueFamilyProperties> families(n);
  vkGetPhysicalDeviceQueueFamilyProperties(gpu_, &n, families.data());
  while (!(families[family_].queueFlags & VK_QUEUE_COMPUTE_BIT)) ++family_;
  const float priority = 1;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = family_;
  qci.queueCount = 1;
  qci.pQueuePriorities = &priority;
  VkPhysicalDeviceFeatures features{};
  features.shaderStorageImageReadWithoutFormat = VK_TRUE;
  features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &qci;
  dci.pEnabledFeatures = &features;
  Check(vkCreateDevice(gpu_, &dci, nullptr, &device_), "vkCreateDevice");
  vkGetDeviceQueue(device_, family_, 0, &queue_);
}

VkCompute::~VkCompute() {
  vkDestroyDevice(device_, nullptr);
  vkDestroyInstance(instance_, nullptr);
}

void VkCompute::run(const uint32_t* spirv, size_t bytes, uint32_t groups, const std::vector<Buffer>& buffers) {
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(gpu_, &mp);
  const VkMemoryPropertyFlags hostFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  struct Resource {
    VkBuffer buffer;
    VkDeviceMemory memory;
    VkBufferView view;
    size_t bytes;
  };
  std::vector<Resource> res;
  std::map<uint32_t, std::vector<VkDescriptorSetLayoutBinding>> layout;
  for (const Buffer& b : buffers) {
    Resource r{};
    r.bytes = (b.data->size() * 4 + 15) / 16 * 16;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = r.bytes;
    bci.usage = b.storage ? VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT : VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT;
    Check(vkCreateBuffer(device_, &bci, nullptr, &r.buffer), "vkCreateBuffer");
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(device_, r.buffer, &mr);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < mp.memoryTypeCount && mai.memoryTypeIndex == UINT32_MAX; ++i)
      if ((mr.memoryTypeBits >> i & 1) && (mp.memoryTypes[i].propertyFlags & hostFlags) == hostFlags) mai.memoryTypeIndex = i;
    Check(vkAllocateMemory(device_, &mai, nullptr, &r.memory), "vkAllocateMemory");
    Check(vkBindBufferMemory(device_, r.buffer, r.memory, 0), "vkBindBufferMemory");
    void* p;
    Check(vkMapMemory(device_, r.memory, 0, VK_WHOLE_SIZE, 0, &p), "vkMapMemory");
    std::memset(p, 0, r.bytes);
    std::memcpy(p, b.data->data(), b.data->size() * 4);
    vkUnmapMemory(device_, r.memory);
    VkBufferViewCreateInfo vci{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    vci.buffer = r.buffer;
    vci.format = b.storage ? VK_FORMAT_R32G32B32A32_UINT : VK_FORMAT_R32_UINT;
    vci.range = VK_WHOLE_SIZE;
    Check(vkCreateBufferView(device_, &vci, nullptr, &r.view), "vkCreateBufferView");
    layout[b.set].push_back({b.binding, b.storage ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
                             VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
    res.push_back(r);
  }
  const uint32_t nsets = layout.empty() ? 0 : layout.rbegin()->first + 1;
  std::vector<VkDescriptorSetLayout> setLayouts(nsets);
  for (uint32_t s = 0; s < nsets; ++s) {
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = uint32_t(layout[s].size());
    lci.pBindings = layout[s].data();
    Check(vkCreateDescriptorSetLayout(device_, &lci, nullptr, &setLayouts[s]), "vkCreateDescriptorSetLayout");
  }
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = nsets;
  plci.pSetLayouts = setLayouts.data();
  VkPipelineLayout pipelineLayout;
  Check(vkCreatePipelineLayout(device_, &plci, nullptr, &pipelineLayout), "vkCreatePipelineLayout");
  VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  smci.codeSize = bytes;
  smci.pCode = spirv;
  VkShaderModule module;
  Check(vkCreateShaderModule(device_, &smci, nullptr, &module), "vkCreateShaderModule");
  VkComputePipelineCreateInfo cpci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cpci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module, "main", nullptr};
  cpci.layout = pipelineLayout;
  VkPipeline pipeline;
  Check(vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &cpci, nullptr, &pipeline), "vkCreateComputePipelines");

  const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, uint32_t(buffers.size())},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, uint32_t(buffers.size())}};
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = nsets;
  dpci.poolSizeCount = 2;
  dpci.pPoolSizes = sizes;
  VkDescriptorPool pool;
  Check(vkCreateDescriptorPool(device_, &dpci, nullptr, &pool), "vkCreateDescriptorPool");
  std::vector<VkDescriptorSet> sets(nsets);
  VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dsai.descriptorPool = pool;
  dsai.descriptorSetCount = nsets;
  dsai.pSetLayouts = setLayouts.data();
  Check(vkAllocateDescriptorSets(device_, &dsai, sets.data()), "vkAllocateDescriptorSets");
  for (size_t i = 0; i < buffers.size(); ++i) {
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = sets[buffers[i].set];
    w.dstBinding = buffers[i].binding;
    w.descriptorCount = 1;
    w.descriptorType = buffers[i].storage ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    w.pTexelBufferView = &res[i].view;
    vkUpdateDescriptorSets(device_, 1, &w, 0, nullptr);
  }

  VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cpi.queueFamilyIndex = family_;
  VkCommandPool commandPool;
  Check(vkCreateCommandPool(device_, &cpi, nullptr, &commandPool), "vkCreateCommandPool");
  VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool = commandPool;
  cbai.commandBufferCount = 1;
  VkCommandBuffer cb;
  Check(vkAllocateCommandBuffers(device_, &cbai, &cb), "vkAllocateCommandBuffers");
  VkCommandBufferBeginInfo cbbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  Check(vkBeginCommandBuffer(cb, &cbbi), "vkBeginCommandBuffer");
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, nsets, sets.data(), 0, nullptr);
  vkCmdDispatch(cb, groups, 1, 1);
  const VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
  Check(vkEndCommandBuffer(cb), "vkEndCommandBuffer");
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cb;
  Check(vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE), "vkQueueSubmit");
  Check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle");

  for (size_t i = 0; i < buffers.size(); ++i) {
    if (buffers[i].storage) {
      void* p;
      Check(vkMapMemory(device_, res[i].memory, 0, VK_WHOLE_SIZE, 0, &p), "vkMapMemory");
      std::memcpy(buffers[i].data->data(), p, buffers[i].data->size() * 4);
      vkUnmapMemory(device_, res[i].memory);
    }
    vkDestroyBufferView(device_, res[i].view, nullptr);
    vkDestroyBuffer(device_, res[i].buffer, nullptr);
    vkFreeMemory(device_, res[i].memory, nullptr);
  }
  vkDestroyCommandPool(device_, commandPool, nullptr);
  vkDestroyDescriptorPool(device_, pool, nullptr);
  vkDestroyPipeline(device_, pipeline, nullptr);
  vkDestroyShaderModule(device_, module, nullptr);
  vkDestroyPipelineLayout(device_, pipelineLayout, nullptr);
  for (VkDescriptorSetLayout l : setLayouts) vkDestroyDescriptorSetLayout(device_, l, nullptr);
}
