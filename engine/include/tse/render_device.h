#pragma once
#include <cstdint>
#include <memory>
#include <vector>

namespace tse {
// Borrowed instance, physical device, device and graphics queue family (queue0).
// Only vk* backend code interprets these opaque handles.
struct RenderDevice {
    void* instance;
    void* physicalDevice;
    void* device;
    uint32_t queueFamily;
    bool conservativeRasterization=false; // capability actually enabled on this device
    bool nullDescriptor=false; // actual enabled robustness2 feature, not physical-device support alone
    bool customBorderColorWithoutFormat=false; // both custom-border features actually enabled
};
// The architecture/query layouts consumed by native31dcbe0/31dba20.
struct GpuArchitecture {uint32_t nodeIndex,tileBasedRenderer,uma,cacheCoherentUma;};
struct GpuMemoryBudget {uint64_t budget,currentUsage,availableForReservation,currentReservation;};
GpuArchitecture queryGpuArchitecture(const RenderDevice&,uint32_t nodeIndex);
// Actual VK_EXT_memory_budget heaps. LOCAL/NON_LOCAL segments0/1, node0 only;
// unavailable budget extension is an explicit error, never a fixed VRAM budget.
GpuMemoryBudget queryGpuMemoryBudget(const RenderDevice&,uint32_t nodeIndex,uint32_t segment);
// Actual device lifetime, independent of scene loading. Enables the native shader
// features including buffer device addresses and timeline semaphores. Pass window-required instance
// extensions before creation if this device will present to a window later.
class GraphicsDevice {
public:
    explicit GraphicsDevice(const std::vector<const char*>& instanceExtensions = {});
    ~GraphicsDevice();
    GraphicsDevice(const GraphicsDevice&)=delete;
    GraphicsDevice& operator=(const GraphicsDevice&)=delete;
    RenderDevice handle() const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
