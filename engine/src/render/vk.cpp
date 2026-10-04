#include "vk.h"
#include "tse/render_device.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace tse::vk {

Context::Context(const std::vector<const char*>& instanceExtensions, bool msm2Programs,const RenderDevice* sharedDevice) {
    if(sharedDevice) {
        instance=static_cast<VkInstance>(sharedDevice->instance);
        phys=static_cast<VkPhysicalDevice>(sharedDevice->physicalDevice);
        dev=static_cast<VkDevice>(sharedDevice->device);
        queueFamily=sharedDevice->queueFamily;
        conservativeRasterization=sharedDevice->conservativeRasterization;
        nullDescriptor=sharedDevice->nullDescriptor;
        customBorderColorWithoutFormat=sharedDevice->customBorderColorWithoutFormat;
        if(!instance||!phys||!dev)fatal("missing shared render device");
        ownsDevice_=false;
        vkGetPhysicalDeviceMemoryProperties(phys,&memProps);
        vkGetDeviceQueue(dev,queueFamily,0,&queue);
        createPool();
        return;
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "trevorswing";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = static_cast<uint32_t>(instanceExtensions.size());
    ici.ppEnabledExtensionNames = instanceExtensions.data();
    const char* layer = "VK_LAYER_KHRONOS_validation";
    if (std::getenv("TSE_VALIDATION")) {
        ici.enabledLayerCount = 1;
        ici.ppEnabledLayerNames = &layer;
    }
    VK(vkCreateInstance(&ici, nullptr, &instance));
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(instance, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(instance, &n, devs.data());
    // The discrete GPU with the most device-local memory (the RTX 5090 on this machine).
    VkDeviceSize best = 0;
    for (auto d : devs) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(d, &p);
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(d, &mp);
        VkDeviceSize local = 0;
        for (uint32_t i = 0; i < mp.memoryHeapCount; i++)
            if (mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) local = std::max(local, mp.memoryHeaps[i].size);
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && local > best) {
            best = local;
            phys = d;
        }
    }
    if (!phys) fatal("no discrete Vulkan GPU");
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(phys, &props);
    std::printf("renderer: %s\n", props.deviceName);
    vkGetPhysicalDeviceMemoryProperties(phys, &memProps);

    vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, nullptr);
    std::vector<VkQueueFamilyProperties> qf(n);
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, qf.data());
    queueFamily = UINT32_MAX;
    for (uint32_t i = 0; i < n; i++)
        if (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            queueFamily = i;
            break;
        }
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;

    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE;
    f13.synchronization2 = VK_TRUE;
    f13.shaderDemoteToHelperInvocation = VK_TRUE;
    VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    f12.pNext = &f13;
    f12.descriptorIndexing = VK_TRUE;
    f12.timelineSemaphore = VK_TRUE;
    f12.runtimeDescriptorArray = VK_TRUE;
    f12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    f12.descriptorBindingPartiallyBound = VK_TRUE;
    f12.descriptorBindingVariableDescriptorCount = VK_TRUE;
    f12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
    f12.descriptorBindingUpdateUnusedWhilePending = VK_TRUE;
    VkPhysicalDeviceVulkan11Features f11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    f11.pNext = &f12;
    f11.shaderDrawParameters = VK_TRUE;
    // MSM2's SM6.6 heaps: the same feature chain as vkd3d-proton uses in the frame captures.
    VkPhysicalDeviceRobustness2FeaturesEXT robust{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT, &f11};
    robust.robustBufferAccess2 = robust.robustImageAccess2 = robust.nullDescriptor = VK_TRUE;
    VkPhysicalDeviceImageViewMinLodFeaturesEXT minLod{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_VIEW_MIN_LOD_FEATURES_EXT, &robust};
    minLod.minLod = VK_TRUE;
    VkPhysicalDeviceDescriptorBufferFeaturesEXT descriptors{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_FEATURES_EXT, &minLod};
    descriptors.descriptorBuffer = VK_TRUE;
    VkPhysicalDeviceMutableDescriptorTypeFeaturesEXT mutableTypes{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MUTABLE_DESCRIPTOR_TYPE_FEATURES_EXT, &descriptors};
    mutableTypes.mutableDescriptorType = VK_TRUE;
    if (msm2Programs) {
        // VS_DefaultMaterialForward writes SV_RenderTargetArrayIndex, even when
        // GS_DefaultMaterialVoxel subsequently consumes its packed vertex outputs.
        VkPhysicalDeviceVulkan12Features available{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&available};
        vkGetPhysicalDeviceFeatures2(phys,&query);
        if(!available.shaderOutputLayer)fatal("native MSM2 vertex-layer output is unavailable");
        f12.shaderOutputLayer=VK_TRUE;
        f12.shaderOutputViewportIndex=available.shaderOutputViewportIndex;
        f12.bufferDeviceAddress = VK_TRUE;
        // Original CS_GenerateUberBrdfWorkQueues indexes its eight append UAV/counter texel buffers.
        f12.shaderStorageTexelBufferArrayDynamicIndexing = VK_TRUE;
        f12.shaderUniformTexelBufferArrayNonUniformIndexing = VK_TRUE;
        f12.shaderStorageBufferArrayNonUniformIndexing = VK_TRUE;
        f12.shaderUniformBufferArrayNonUniformIndexing = VK_TRUE;
        f12.shaderStorageImageArrayNonUniformIndexing = VK_TRUE;
    }
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    f2.pNext = msm2Programs ? static_cast<void*>(&mutableTypes) : static_cast<void*>(&f11);
    f2.features.multiDrawIndirect = VK_TRUE;
    f2.features.drawIndirectFirstInstance = VK_TRUE;
    f2.features.textureCompressionBC = VK_TRUE;
    f2.features.samplerAnisotropy = VK_TRUE;
    f2.features.depthClamp = VK_TRUE;
    f2.features.independentBlend = VK_TRUE;
    f2.features.robustBufferAccess = msm2Programs;
    f2.features.shaderStorageImageReadWithoutFormat = msm2Programs;
    f2.features.shaderStorageImageWriteWithoutFormat = msm2Programs;
    f2.features.imageCubeArray = msm2Programs;
    // Native graphless voxel and layered caster programs emit a geometry stage.
    f2.features.geometryShader = msm2Programs;
    f2.features.fragmentStoresAndAtomics = msm2Programs; // native voxel PS writes six volume UAVs
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &f2;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    std::vector<const char*> extensions;
    VkPhysicalDeviceCustomBorderColorFeaturesEXT custom{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CUSTOM_BORDER_COLOR_FEATURES_EXT};
    if (!instanceExtensions.empty()) extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    if (msm2Programs) {
        extensions.insert(extensions.end(), {VK_EXT_MUTABLE_DESCRIPTOR_TYPE_EXTENSION_NAME, VK_EXT_ROBUSTNESS_2_EXTENSION_NAME,
                                           VK_EXT_DESCRIPTOR_BUFFER_EXTENSION_NAME, VK_EXT_IMAGE_VIEW_MIN_LOD_EXTENSION_NAME});
        uint32_t count=0;VK(vkEnumerateDeviceExtensionProperties(phys,nullptr,&count,nullptr));
        std::vector<VkExtensionProperties> supported(count);
        VK(vkEnumerateDeviceExtensionProperties(phys,nullptr,&count,supported.data()));
        conservativeRasterization=std::any_of(supported.begin(),supported.end(),[](const auto& extension) {
            return std::string_view(extension.extensionName)==VK_EXT_CONSERVATIVE_RASTERIZATION_EXTENSION_NAME;
        });
        if(conservativeRasterization)extensions.push_back(VK_EXT_CONSERVATIVE_RASTERIZATION_EXTENSION_NAME);
        if(std::any_of(supported.begin(),supported.end(),[](const auto& extension) {
            return std::string_view(extension.extensionName)==VK_EXT_CUSTOM_BORDER_COLOR_EXTENSION_NAME;
        })) {
            VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&custom};
            vkGetPhysicalDeviceFeatures2(phys,&features);
            if(custom.customBorderColors&&custom.customBorderColorWithoutFormat) {
                custom.pNext=f2.pNext;f2.pNext=&custom;
                extensions.push_back(VK_EXT_CUSTOM_BORDER_COLOR_EXTENSION_NAME);
                customBorderColorWithoutFormat=true;
            }
        }
    }
    dci.enabledExtensionCount = uint32_t(extensions.size());
    dci.ppEnabledExtensionNames = extensions.data();
    VK(vkCreateDevice(phys, &dci, nullptr, &dev));
    nullDescriptor=msm2Programs && robust.nullDescriptor;
    vkGetDeviceQueue(dev, queueFamily, 0, &queue);
    createPool();
}

void Context::createPool() {
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = queueFamily;
    VK(vkCreateCommandPool(dev, &pci, nullptr, &pool));
}

Context::~Context() {
    vkDeviceWaitIdle(dev);
    vkDestroyCommandPool(dev, pool, nullptr);
    if(ownsDevice_) {vkDestroyDevice(dev, nullptr);vkDestroyInstance(instance, nullptr);}
}

uint32_t Context::memType(uint32_t bits, VkMemoryPropertyFlags want) const {
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (memProps.memoryTypes[i].propertyFlags & want) == want) return i;
    fatal("no suitable memory type");
}

Buffer Context::buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props) {
    Buffer b;
    b.size = size;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = size;
    bci.usage = usage;
    VK(vkCreateBuffer(dev, &bci, nullptr, &b.buf));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(dev, b.buf, &req);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = memType(req.memoryTypeBits, props);
    VK(vkAllocateMemory(dev, &mai, nullptr, &b.mem));
    VK(vkBindBufferMemory(dev, b.buf, b.mem, 0));
    if (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) VK(vkMapMemory(dev, b.mem, 0, VK_WHOLE_SIZE, 0, &b.mapped));
    if (props & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) b.deviceLocalBytes = req.size;
    deviceLocalUsed_ += b.deviceLocalBytes;
    return b;
}

void Context::destroy(Buffer& b) {
    if (!b.buf) return;
    if (b.mapped) vkUnmapMemory(dev, b.mem);
    vkDestroyBuffer(dev, b.buf, nullptr);
    vkFreeMemory(dev, b.mem, nullptr);
    deviceLocalUsed_ -= b.deviceLocalBytes;
    b = {};
}

Image Context::image(VkFormat format, uint32_t w, uint32_t h, uint32_t mips, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                     VkComponentMapping swizzle, uint32_t layers, VkImageViewType viewType) {
    Image im;
    im.format = format;
    im.width = w;
    im.height = h;
    im.mips = mips;
    if(viewType==VK_IMAGE_VIEW_TYPE_MAX_ENUM)
        viewType=layers==6?VK_IMAGE_VIEW_TYPE_CUBE:layers>1?VK_IMAGE_VIEW_TYPE_2D_ARRAY:VK_IMAGE_VIEW_TYPE_2D;
    VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    if(viewType==VK_IMAGE_VIEW_TYPE_CUBE||viewType==VK_IMAGE_VIEW_TYPE_CUBE_ARRAY)ic.flags=VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    ic.imageType = VK_IMAGE_TYPE_2D;
    ic.format = format;
    ic.extent = {w, h, 1};
    ic.mipLevels = mips;
    ic.arrayLayers = layers;
    ic.samples = VK_SAMPLE_COUNT_1_BIT;
    ic.tiling = VK_IMAGE_TILING_OPTIMAL;
    ic.usage = usage;
    VK(vkCreateImage(dev, &ic, nullptr, &im.img));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(dev, im.img, &req);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = memType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK(vkAllocateMemory(dev, &mai, nullptr, &im.mem));
    VK(vkBindImageMemory(dev, im.img, im.mem, 0));
    im.bytes = req.size;
    deviceLocalUsed_ += req.size;
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = im.img;
    vci.viewType = viewType;
    vci.format = format;
    vci.components = swizzle;
    vci.subresourceRange = {aspect, 0, mips, 0, layers};
    VK(vkCreateImageView(dev, &vci, nullptr, &im.view));
    return im;
}

VkImageView Context::view(const Image& i, uint32_t mip, uint32_t layer) {
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = i.img;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = i.format;
    vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, layer, 1};
    VkImageView v;
    VK(vkCreateImageView(dev, &vci, nullptr, &v));
    return v;
}

void Context::destroy(Image& i) {
    if (!i.img) return;
    vkDestroyImageView(dev, i.view, nullptr);
    vkDestroyImage(dev, i.img, nullptr);
    vkFreeMemory(dev, i.mem, nullptr);
    deviceLocalUsed_ -= i.bytes;
    i = {};
}

VkCommandBuffer Context::begin() {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cb;
    VK(vkAllocateCommandBuffers(dev, &ai, &cb));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK(vkBeginCommandBuffer(cb, &bi));
    return cb;
}

void Context::submitWait(VkCommandBuffer cb) {
    VK(vkEndCommandBuffer(cb));
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    VK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
    VK(vkQueueWaitIdle(queue));
    vkFreeCommandBuffers(dev, pool, 1, &cb);
}

VkShaderModule Context::shader(const uint32_t* code, size_t bytes) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m;
    VK(vkCreateShaderModule(dev, &ci, nullptr, &m));
    return m;
}

void transition(VkCommandBuffer cb, VkImage img, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
                VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage;
    b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.image = img;
    b.subresourceRange = {aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
    VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    di.imageMemoryBarrierCount = 1;
    di.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &di);
}

}  // namespace tse::vk
