// Actual buffer-command submission for GTA upload consumers 1e88efa/1e7ef21.
// Native COM/allocator/resource-state decoding and guest events remain boot-owned.
#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace tse {
struct RenderDevice;
class GpuBuffer;
struct GpuQueueDescription {uint32_t type;int32_t priority;uint32_t flags,nodeMask;};
class GpuCommandList {
public:
    virtual ~GpuCommandList()=default;
    virtual uint32_t type() const=0;
    // Actual submission completion, without resetting or changing recording state.
    virtual bool inFlight() const=0;
    // Native 1e88e31/1e88ec2 transition barriers: decoded buffer resource,
    // D3D12 before/after states, flags0 and all-subresources (or buffer subresource0).
    // Guest resource-state/lifetime tracking remains caller-owned.
    virtual void bufferBarrier(GpuBuffer&,uint32_t before,uint32_t after,
                               uint32_t subresource=UINT32_MAX,uint32_t flags=0)=0;
    virtual void copyBuffer(GpuBuffer& destination,uint64_t destinationOffset,
                            const GpuBuffer& source,uint64_t sourceOffset,uint64_t bytes)=0;
    //Physical32-bit clear for native ModelManager's zero UAV initialization.
    //Length must be nonzero; offset/length align to4. Caller owns view decoding.
    virtual void fillBuffer(GpuBuffer&,uint64_t offset,uint64_t bytes,uint32_t value)=0;
    virtual void close()=0;
    // Rejects reset while a submitted command buffer remains in use by the GPU.
    virtual void reset()=0;
};
class GpuFence {
public:
    virtual ~GpuFence()=default;
    virtual uint64_t completedValue() const=0;
    // Actual GPU completion; false on timeout. Does not execute guest callbacks.
    virtual bool wait(uint64_t value,uint64_t timeoutNs) const=0;
};
class GpuQueue {
public:
    virtual ~GpuQueue()=default;
    virtual void execute(std::span<GpuCommandList* const> lists)=0;
    // The native upload paths increment their counters. This service supports only
    // strictly increasing GPU signals; rewinds/CPU signals are explicitly unhosted.
    virtual void signal(GpuFence&,uint64_t value)=0;
    virtual void waitIdle()=0;
};
// Actual queue0 on the supplied device. Supports measured DIRECT/COMPUTE descriptors
// {0/2,0,0,1}. Device/resources outlive pending GPU work. All callers, including a
// Renderer borrowing this device, must serialize queue0 submissions externally.
std::unique_ptr<GpuQueue> createGpuQueue(const RenderDevice&,const GpuQueueDescription&);
std::unique_ptr<GpuCommandList> createGpuCommandList(const RenderDevice&,uint32_t type);
// Requires timelineSemaphore enabled (GraphicsDevice). flags0 only, like native init.
std::unique_ptr<GpuFence> createGpuFence(const RenderDevice&,uint64_t initialValue,uint32_t flags);
}
