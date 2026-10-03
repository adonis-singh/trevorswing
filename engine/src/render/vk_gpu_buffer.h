#pragma once
#include "tse/gpu_buffer.h"
#include <vulkan/vulkan.h>

namespace tse::vk {
// The logical resource may start inside a larger allocation to meet D3D's 64KiB
// GPU address alignment. All native Vulkan commands must use this offset.
struct BufferView { VkBuffer buffer; VkDeviceSize offset, size; VkDevice device; };
BufferView bufferView(const GpuBuffer&);
}
