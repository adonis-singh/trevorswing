#include "tse/render_device.h"
#include "vk.h"
#include <algorithm>
#include <stdexcept>
#include <string_view>
namespace tse {
namespace {
VkPhysicalDevice Physical(const RenderDevice& device,uint32_t node){
    if(!device.device||!device.physicalDevice||node)throw std::invalid_argument("GPU memory query requires actual single-node device");
    return static_cast<VkPhysicalDevice>(device.physicalDevice);
}
}
GpuArchitecture queryGpuArchitecture(const RenderDevice& device,uint32_t node){
    VkPhysicalDeviceMemoryProperties properties;vkGetPhysicalDeviceMemoryProperties(Physical(device,node),&properties);
    //vkd3d-proton device.c:d3d12_device_is_uma/CheckFeatureSupport(ARCHITECTURE).
    //Its API reports no tile rendering; UMA/coherency consume every usable actual memory type.
    bool uma=true,coherent=true;
    for(uint32_t i=0;i<properties.memoryTypeCount;++i){
        const auto flags=properties.memoryTypes[i].propertyFlags;
        if(flags&VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT)continue;
        if(!(flags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)){uma=false;break;}
        if(!(flags&VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))coherent=false;
    }
    return {node,0,uint32_t(uma),uint32_t(uma&&coherent)};
}
GpuMemoryBudget queryGpuMemoryBudget(const RenderDevice& device,uint32_t node,uint32_t segment){
    const auto physical=Physical(device,node);
    if(segment>1)throw std::invalid_argument("GPU memory query requires LOCAL/NON_LOCAL segment");
    uint32_t count=0;VK(vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,nullptr));
    std::vector<VkExtensionProperties> extensions(count);VK(vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,extensions.data()));
    if(std::none_of(extensions.begin(),extensions.end(),[](const auto& e){return std::string_view(e.extensionName)==VK_EXT_MEMORY_BUDGET_EXTENSION_NAME;}))
        throw std::runtime_error("actual GPU memory budget extension unavailable");
    VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
    VkPhysicalDeviceMemoryProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,&budget};
    vkGetPhysicalDeviceMemoryProperties2(physical,&properties);
    GpuMemoryBudget result{};
    //Wine win32u/d3dkmt.c:NtGdiDdDDIQueryVideoMemoryInfo. No native reservation
    //is held by this adapter service; SetVideoMemoryReservation is not implemented.
    for(uint32_t i=0;i<properties.memoryProperties.memoryHeapCount;++i){
        const bool local=properties.memoryProperties.memoryHeaps[i].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
        if(local==(segment==0)){
            result.budget+=budget.heapBudget[i];result.currentUsage+=std::min(budget.heapBudget[i],budget.heapUsage[i]);
        }
    }
    result.availableForReservation=result.budget/2;return result;
}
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
