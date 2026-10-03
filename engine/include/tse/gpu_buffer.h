// GTA CreateCommittedResource boundary 0x1e9f5e7. Native CPU code chooses these values;
// the backend supplies actual storage, mapping and GPU addresses. No COM emulation here.
#pragma once
#include <cstdint>
#include <memory>

namespace tse {
struct RenderDevice;
struct GpuHeapProperties {
    uint32_t type, cpuPageProperty, memoryPoolPreference, creationNodeMask, visibleNodeMask;
};
// D3D12_RESOURCE_DESC's named fields (padding is not input).
struct GpuBufferDescription {
    uint32_t dimension;
    uint64_t alignment, width;
    uint32_t height;
    uint16_t depthOrArraySize, mipLevels;
    uint32_t format, sampleCount, sampleQuality, layout, flags;
};
struct GpuRange { uint64_t begin, end; };

class GpuBuffer {
public:
    virtual ~GpuBuffer() = default;
    virtual uint64_t size() const = 0;
    virtual uint64_t gpuAddress() const = 0;
    // Only subresource 0 exists. Null range means the entire buffer; an empty range
    // declares no CPU access. Map returns the base, never base + range.begin.
    // Nested maps retain the same address. CPU/GPU ownership and fences are caller-owned.
    virtual void* map(uint32_t subresource, const GpuRange* readRange) = 0;
    virtual void unmap(uint32_t subresource, const GpuRange* writtenRange) = 0;
};
// Device must have bufferDeviceAddress enabled and outlive the resource. Destruction
// requires completed GPU work. Unsupported descriptors/heaps fail explicitly.
std::unique_ptr<GpuBuffer> createGpuBuffer(const RenderDevice&, const GpuHeapProperties&,
                                         uint32_t heapFlags, const GpuBufferDescription&, uint32_t initialState);
} // namespace tse
