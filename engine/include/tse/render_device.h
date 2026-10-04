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
