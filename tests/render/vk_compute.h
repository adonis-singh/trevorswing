#pragma once

#include <cstdint>
#include <vector>

#include <vulkan/vulkan.h>

// One compute dispatch on the first discrete GPU, for shader differential tests. Buffers are texel buffers:
// R32_UINT uniform texel buffers (inputs) and R32G32B32A32_UINT storage texel buffers (read back after the dispatch).
class VkCompute {
 public:
  struct Buffer {
    uint32_t set, binding;
    bool storage;
    std::vector<uint32_t>* data;
  };
  VkCompute();
  ~VkCompute();
  void run(const uint32_t* spirv, size_t bytes, uint32_t groups, const std::vector<Buffer>& buffers);

 private:
  VkInstance instance_;
  VkPhysicalDevice gpu_;
  VkDevice device_;
  VkQueue queue_;
  uint32_t family_ = 0;
};
