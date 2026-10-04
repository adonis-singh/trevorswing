#include "vk_gpu_buffer.h"
#include "tse/render_device.h"
#include <algorithm>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>

namespace tse {
namespace {
void check(VkResult result, const char* operation) {
    if(result != VK_SUCCESS) throw std::runtime_error(std::string(operation)+": "+std::to_string(result));
}
void require(bool condition,const char* message) {
    if(!condition)throw std::invalid_argument(message);
}
// D3D12: DEFAULT/UPLOAD/READBACK/CUSTOM, CPU NOT_AVAILABLE/WRITE_COMBINE/WRITE_BACK,
// pools UNKNOWN/L0/L1. Native 1e9f460 emits CUSTOM for its architecture-dependent heaps.
struct MemoryChoice { bool cpu; VkMemoryPropertyFlags required, preferred; int localPool; };
MemoryChoice memoryChoice(const GpuHeapProperties& h,uint32_t state) {
    require(h.creationNodeMask==1 && h.visibleNodeMask==1,"GPU buffer: multiple nodes unsupported");
    if(h.type!=4)require(h.cpuPageProperty==0 && h.memoryPoolPreference==0,"GPU buffer: noncustom heap properties");
    switch(h.type) {
    case 1: return {false,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,0,-1};
    case 2:
        require(state==0xac3,"GPU buffer: upload requires GENERIC_READ");
        return {true,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,-1};
    case 3:
        require(state==0x400,"GPU buffer: readback requires COPY_DEST");
        return {true,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_CACHED_BIT,VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,-1};
    case 4:
        require(h.cpuPageProperty>=1 && h.cpuPageProperty<=3 && h.memoryPoolPreference>=1 && h.memoryPoolPreference<=2,
                "GPU buffer: invalid custom heap");
        return {h.cpuPageProperty!=1,
                (h.cpuPageProperty==1?0u:VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)|
                (h.cpuPageProperty==3?VK_MEMORY_PROPERTY_HOST_CACHED_BIT:0u),
                h.cpuPageProperty==1?0u:VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,int(h.memoryPoolPreference==2)};
    default:throw std::invalid_argument("GPU buffer: unsupported heap type");
    }
}
void validateDescription(const GpuBufferDescription& desc,uint32_t state) {
    require(desc.dimension==1 && (desc.alignment==0 || desc.alignment==65536) && desc.width>0 &&
            desc.width<=std::numeric_limits<uint64_t>::max()-65535 && desc.height==1 &&
            desc.depthOrArraySize==1 && desc.mipLevels==1 && desc.format==0 && desc.sampleCount==1 &&
            desc.sampleQuality==0 && desc.layout==1 && (desc.flags&~4u)==0,
            "GPU buffer: unsupported resource descriptor");
    constexpr uint32_t reads=0xac3; // vertex/constant, index, shader, indirect, copy source
    require(state==0 || state==8 || state==0x400 || (state&~reads)==0,"GPU buffer: unsupported buffer state");
    require(state!=8 || (desc.flags&4),"GPU buffer: UAV state requires UAV flag");
}
class Buffer final : public GpuBuffer {
public:
    Buffer(const RenderDevice& rd,const GpuHeapProperties& heap,uint32_t heapFlags,
           const GpuBufferDescription& desc,uint32_t state) : dev(static_cast<VkDevice>(rd.device)), length(desc.width) {
        require(dev && rd.physicalDevice,"GPU buffer: missing device");
        //2cd17e0's upload uses DENY_RT_DS_TEXTURES|DENY_NON_RT_DS_TEXTURES.
        //These restrictions admit this buffer; no image allocation shares its memory.
        require((heapFlags&~0xc0u)==0,"GPU buffer: unsupported heap flags");
        validateDescription(desc,state);
        const auto choice=memoryChoice(heap,state);cpu=choice.cpu;
        VkPhysicalDeviceMemoryProperties properties;
        vkGetPhysicalDeviceMemoryProperties(static_cast<VkPhysicalDevice>(rd.physicalDevice),&properties);
        VkPhysicalDeviceProperties deviceProperties;
        vkGetPhysicalDeviceProperties(static_cast<VkPhysicalDevice>(rd.physicalDevice),&deviceProperties);
        atom=deviceProperties.limits.nonCoherentAtomSize;
        // Vulkan has no promise of D3D's 64KiB buffer GPU-VA alignment. Reserve padding,
        // then expose a real aligned interior address and the corresponding bind offset.
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size=length+65535;
        info.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|
                   VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT|
                   VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|
                   VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|
                   VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        try {
            check(vkCreateBuffer(dev,&info,nullptr,&buffer),"vkCreateBuffer");
            VkMemoryRequirements req;vkGetBufferMemoryRequirements(dev,buffer,&req);allocationSize=req.size;
            bool hasSystemHeap=false;
            for(uint32_t i=0;i<properties.memoryHeapCount;++i)
                hasSystemHeap |= !(properties.memoryHeaps[i].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT);
            uint32_t selected=UINT32_MAX;int best=-1;
            for(uint32_t i=0;i<properties.memoryTypeCount;++i) {
                const auto& type=properties.memoryTypes[i];
                const bool local=properties.memoryHeaps[type.heapIndex].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
                if(!(req.memoryTypeBits&(1u<<i)) || (type.propertyFlags&choice.required)!=choice.required)continue;
                // UMA exposes only L0 although its sole Vulkan heap is device-local.
                if(choice.localPool==1 && !local)continue;
                if(choice.localPool==0 && hasSystemHeap && local)continue;
                const int score=(type.propertyFlags&choice.preferred)==choice.preferred?1:0;
                if(score>best) {selected=i;best=score;}
            }
            if(selected==UINT32_MAX)throw std::runtime_error("GPU buffer: no memory type for native heap");
            coherent=properties.memoryTypes[selected].propertyFlags&VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            VkMemoryAllocateFlagsInfo flags{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
            flags.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
            VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,&flags};
            alloc.allocationSize=req.size;alloc.memoryTypeIndex=selected;
            check(vkAllocateMemory(dev,&alloc,nullptr,&memory),"vkAllocateMemory");
            check(vkBindBufferMemory(dev,buffer,memory,0),"vkBindBufferMemory");
            VkBufferDeviceAddressInfo addressInfo{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};addressInfo.buffer=buffer;
            const uint64_t base=vkGetBufferDeviceAddress(dev,&addressInfo);
            if(!base || base>std::numeric_limits<uint64_t>::max()-65535)throw std::runtime_error("GPU buffer: invalid device address");
            address=(base+65535)&~uint64_t(65535);offset=address-base;
        } catch(...) {release();throw;}
    }
    ~Buffer() override {release();}
    uint64_t size() const override {return length;}
    uint64_t gpuAddress() const override {return address;}
    void* map(uint32_t subresource,const GpuRange* range) override {
        std::lock_guard lock(mutex);validate(subresource,range);
        require(cpu,"GPU buffer: heap has no CPU access");
        if(!maps)check(vkMapMemory(dev,memory,0,VK_WHOLE_SIZE,0,&mapped),"vkMapMemory");
        try {visibility(range,false);}catch(...) {if(!maps){vkUnmapMemory(dev,memory);mapped=nullptr;}throw;}
        ++maps;
        return static_cast<char*>(mapped)+offset;
    }
    void unmap(uint32_t subresource,const GpuRange* range) override {
        std::lock_guard lock(mutex);validate(subresource,range);
        require(maps>0,"GPU buffer: unbalanced Unmap");
        visibility(range,true);
        if(!--maps){vkUnmapMemory(dev,memory);mapped=nullptr;}
    }
    vk::BufferView view() const {return {buffer,offset,length,dev};}
private:
    void validate(uint32_t subresource,const GpuRange* range) const {
        require(subresource==0,"GPU buffer: invalid subresource");
        require(!range || (range->begin<=length && range->end<=length),"GPU buffer: range outside resource");
    }
    void visibility(const GpuRange* range,bool flush) {
        if(coherent || (range && range->end<=range->begin))return;
        const uint64_t begin=offset+(range?range->begin:0),end=offset+(range?range->end:length);
        VkMappedMemoryRange access{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};access.memory=memory;
        access.offset=begin/atom*atom;
        const uint64_t rounded=end/atom*atom+(end%atom?atom:0);
        access.size=std::min(rounded,allocationSize)-access.offset;
        check(flush?vkFlushMappedMemoryRanges(dev,1,&access):vkInvalidateMappedMemoryRanges(dev,1,&access),
              flush?"vkFlushMappedMemoryRanges":"vkInvalidateMappedMemoryRanges");
    }
    void release() {
        if(mapped)vkUnmapMemory(dev,memory);
        if(buffer)vkDestroyBuffer(dev,buffer,nullptr);
        if(memory)vkFreeMemory(dev,memory,nullptr);
    }
    VkDevice dev;
    VkBuffer buffer=VK_NULL_HANDLE;
    VkDeviceMemory memory=VK_NULL_HANDLE;
    uint64_t length,address=0,offset=0,allocationSize=0,atom=1;
    bool cpu=false,coherent=false;
    void* mapped=nullptr;
    uint64_t maps=0;
    std::mutex mutex;
};
class PlacedBuffer final : public GpuBuffer {
public:
    PlacedBuffer(std::shared_ptr<Buffer> backing,uint64_t heapOffset,uint64_t bytes)
        : storage(std::move(backing)),offset(heapOffset),length(bytes) {}
    ~PlacedBuffer()override {while(maps){const GpuRange range{offset,offset+length};storage->unmap(0,&range);--maps;}}
    uint64_t size()const override{return length;}
    uint64_t gpuAddress()const override{return storage->gpuAddress()+offset;}
    void* map(uint32_t subresource,const GpuRange* range)override {
        std::lock_guard lock(mutex);validate(subresource,range);
        const GpuRange actual{offset+(range?range->begin:0),offset+(range?range->end:length)};
        void* base=storage->map(0,&actual);++maps;return static_cast<char*>(base)+offset;
    }
    void unmap(uint32_t subresource,const GpuRange* range)override {
        std::lock_guard lock(mutex);validate(subresource,range);require(maps>0,"GPU buffer: unbalanced Unmap");
        const GpuRange actual{offset+(range?range->begin:0),offset+(range?range->end:length)};
        storage->unmap(0,&actual);--maps;
    }
    vk::BufferView view()const {auto v=storage->view();v.offset+=offset;v.size=length;return v;}
private:
    void validate(uint32_t subresource,const GpuRange* range)const {
        require(subresource==0,"GPU buffer: invalid subresource");
        require(!range||(range->begin<=length&&range->end<=length),"GPU buffer: range outside resource");
    }
    std::shared_ptr<Buffer> storage;uint64_t offset,length,maps=0;std::mutex mutex;
};
class BufferHeap final : public GpuHeap {
public:
    BufferHeap(const RenderDevice& device,const GpuHeapProperties& properties,uint32_t flags,uint64_t bytes,uint64_t alignment)
        : heap(properties) {
        require(bytes&&!(bytes&65535)&&(alignment==0||alignment==65536),"GPU heap: unsupported size/alignment");
        const GpuBufferDescription description{1,0,bytes,1,1,1,0,1,0,1,0};
        const uint32_t state=heap.type==2?0xac3:heap.type==3?0x400:0;
        storage=std::make_shared<Buffer>(device,heap,flags,description,state);
    }
    uint64_t size()const override{return storage->size();}
    std::unique_ptr<GpuBuffer> place(uint64_t offset,const GpuBufferDescription& desc,uint32_t state) {
        validateDescription(desc,state);(void)memoryChoice(heap,state);
        const uint64_t allocationBytes=(desc.width+65535)&~uint64_t(65535);
        require(!(offset&65535)&&offset<=size()&&allocationBytes<=size()-offset,"GPU heap: placed buffer outside heap/alignment");
        return std::make_unique<PlacedBuffer>(storage,offset,desc.width);
    }
private:
    GpuHeapProperties heap;std::shared_ptr<Buffer> storage;
};
}
std::unique_ptr<GpuBuffer> createGpuBuffer(const RenderDevice& device,const GpuHeapProperties& heap,
                                         uint32_t heapFlags,const GpuBufferDescription& desc,uint32_t state) {
    return std::make_unique<Buffer>(device,heap,heapFlags,desc,state);
}
std::unique_ptr<GpuHeap> createGpuBufferHeap(const RenderDevice& device,const GpuHeapProperties& heap,
                                           uint32_t flags,uint64_t bytes,uint64_t alignment) {
    return std::make_unique<BufferHeap>(device,heap,flags,bytes,alignment);
}
std::unique_ptr<GpuBuffer> createPlacedGpuBuffer(GpuHeap& heap,uint64_t offset,const GpuBufferDescription& description,uint32_t state) {
    auto* storage=dynamic_cast<BufferHeap*>(&heap);
    require(storage,"GPU heap: another backend");return storage->place(offset,description,state);
}
namespace vk {
BufferView bufferView(const GpuBuffer& resource) {
    const auto* buffer=dynamic_cast<const Buffer*>(&resource);
    if(buffer)return buffer->view();
    const auto* placed=dynamic_cast<const PlacedBuffer*>(&resource);
    if(placed)return placed->view();
    throw std::invalid_argument("GPU buffer: resource belongs to another backend");
}
}
}
