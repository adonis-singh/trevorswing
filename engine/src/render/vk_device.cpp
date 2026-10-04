#include "tse/render_device.h"
#include "vk.h"
namespace tse {
struct GraphicsDevice::Impl {
    vk::Context context;
    explicit Impl(const std::vector<const char*>& extensions):context(extensions,true){}
};
GraphicsDevice::GraphicsDevice(const std::vector<const char*>& extensions):impl_(std::make_unique<Impl>(extensions)){}
GraphicsDevice::~GraphicsDevice()=default;
RenderDevice GraphicsDevice::handle() const {
    const auto& c=impl_->context;return {c.instance,c.phys,c.dev,c.queueFamily,c.conservativeRasterization,c.nullDescriptor,c.customBorderColorWithoutFormat};
}
}
