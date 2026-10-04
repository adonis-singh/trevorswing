#include "tse/gpu_queue.h"
#include "tse/render_device.h"
#include "vk_gpu_buffer.h"
#include <vulkan/vulkan.h>
#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
void check(VkResult result,const char* operation) {
    if(result!=VK_SUCCESS)throw std::runtime_error(std::string(operation)+": "+std::to_string(result));
}
void require(bool condition,const char* message) {if(!condition)throw std::invalid_argument(message);}
VkAccessFlags2 bufferAccess(uint32_t state) {
    // D3D12_RESOURCE_STATES (installed d3d12.h); buffer creation supports these
    // same states. Buffers have no Vulkan image layout to transition.
    constexpr uint32_t reads=0xac3;
    require(state==0||state==8||state==0x400||(state&~reads)==0,"GPU barrier: unsupported buffer state");
    if(!state)return VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT;
    if(state==8)return VK_ACCESS_2_SHADER_STORAGE_READ_BIT|VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    if(state==0x400)return VK_ACCESS_2_TRANSFER_WRITE_BIT;
    VkAccessFlags2 access=0;
    if(state&1)access|=VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_2_UNIFORM_READ_BIT;
    if(state&2)access|=VK_ACCESS_2_INDEX_READ_BIT;
    if(state&0xc0)access|=VK_ACCESS_2_SHADER_READ_BIT;
    if(state&0x200)access|=VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
    if(state&0x800)access|=VK_ACCESS_2_TRANSFER_READ_BIT;
    return access;
}
struct Completion {
    VkDevice device;VkFence fence=VK_NULL_HANDLE;
    explicit Completion(VkDevice dev):device(dev) {
        VkFenceCreateInfo info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};check(vkCreateFence(device,&info,nullptr,&fence),"GPU command completion");
    }
    ~Completion(){vkDestroyFence(device,fence,nullptr);}
    bool ready() const {
        const auto result=vkGetFenceStatus(device,fence);if(result==VK_NOT_READY)return false;
        check(result,"GPU command status");return true;
    }
};
struct CommandStorage {
    VkDevice device;VkCommandPool pool=VK_NULL_HANDLE;VkCommandBuffer command=VK_NULL_HANDLE;
    uint32_t type;bool closed=false;
    std::shared_ptr<Completion> pending;
    CommandStorage(const RenderDevice& rd,uint32_t kind):device(static_cast<VkDevice>(rd.device)),type(kind) {
        require(device&&(kind==0||kind==2),"GPU command list: unsupported device/type");
        VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};info.queueFamilyIndex=rd.queueFamily;
        info.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        check(vkCreateCommandPool(device,&info,nullptr,&pool),"GPU command pool");
        try {
            VkCommandBufferAllocateInfo allocation{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};allocation.commandPool=pool;
            allocation.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;allocation.commandBufferCount=1;
            check(vkAllocateCommandBuffers(device,&allocation,&command),"GPU command allocation");
            begin();
        }catch(...){vkDestroyCommandPool(device,pool,nullptr);throw;}
    }
    ~CommandStorage(){vkDestroyCommandPool(device,pool,nullptr);}
    void begin() {
        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        check(vkBeginCommandBuffer(command,&info),"GPU command begin");closed=false;
    }
    void available() const {
        if(pending&&!pending->ready())throw std::logic_error("GPU command list still in use");
    }
};
class CommandList final:public GpuCommandList {
public:
    std::shared_ptr<CommandStorage> storage;
    CommandList(const RenderDevice& rd,uint32_t type):storage(std::make_shared<CommandStorage>(rd,type)){}
    uint32_t type() const override{return storage->type;}
    bool inFlight() const override{return storage->pending&&!storage->pending->ready();}
    void bufferBarrier(GpuBuffer& resource,uint32_t before,uint32_t after,uint32_t subresource,uint32_t flags) override {
        if(storage->closed)throw std::logic_error("GPU command list closed");
        require(flags==0&&(subresource==UINT32_MAX||subresource==0),"GPU barrier: unsupported flags/subresource");
        const auto view=vk::bufferView(resource);
        require(view.device==storage->device,"GPU barrier: another device");
        VkBufferMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        barrier.srcStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.srcAccessMask=bufferAccess(before)|VK_ACCESS_2_HOST_WRITE_BIT;
        barrier.dstAccessMask=bufferAccess(after)|VK_ACCESS_2_HOST_READ_BIT;
        barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer=view.buffer;barrier.offset=view.offset;barrier.size=view.size;
        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dependency.bufferMemoryBarrierCount=1;dependency.pBufferMemoryBarriers=&barrier;
        vkCmdPipelineBarrier2(storage->command,&dependency);
    }
    void copyBuffer(GpuBuffer& destination,uint64_t destinationOffset,const GpuBuffer& source,uint64_t sourceOffset,uint64_t bytes) override {
        if(storage->closed)throw std::logic_error("GPU command list closed");
        const auto dst=vk::bufferView(destination),src=vk::bufferView(source);
        require(dst.device==storage->device&&src.device==storage->device,"GPU copy: another device");
        require(bytes&&destinationOffset<=dst.size&&bytes<=dst.size-destinationOffset&&
                sourceOffset<=src.size&&bytes<=src.size-sourceOffset,"GPU copy: invalid buffer range");
        require(dst.buffer!=src.buffer||dst.offset+destinationOffset+bytes<=src.offset+sourceOffset||src.offset+sourceOffset+bytes<=dst.offset+destinationOffset,
                "GPU copy: overlapping ranges");
        // Buffer resources have no Vulkan image layout. Serialize preceding host,
        // shader and copy writes with this transfer, then expose its result to all consumers.
        VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.srcAccessMask=VK_ACCESS_2_MEMORY_WRITE_BIT|VK_ACCESS_2_HOST_WRITE_BIT;
        barrier.dstStageMask=VK_PIPELINE_STAGE_2_COPY_BIT;barrier.dstAccessMask=VK_ACCESS_2_TRANSFER_READ_BIT|VK_ACCESS_2_TRANSFER_WRITE_BIT;
        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dependency.memoryBarrierCount=1;dependency.pMemoryBarriers=&barrier;
        vkCmdPipelineBarrier2(storage->command,&dependency);
        const VkBufferCopy region{src.offset+sourceOffset,dst.offset+destinationOffset,bytes};
        vkCmdCopyBuffer(storage->command,src.buffer,dst.buffer,1,&region);
        barrier.srcStageMask=VK_PIPELINE_STAGE_2_COPY_BIT;barrier.srcAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask=VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT|VK_ACCESS_2_HOST_READ_BIT;
        vkCmdPipelineBarrier2(storage->command,&dependency);
    }
    void fillBuffer(GpuBuffer& resource,uint64_t offset,uint64_t bytes,uint32_t value) override {
        if(storage->closed)throw std::logic_error("GPU command list closed");
        const auto view=vk::bufferView(resource);
        require(view.device==storage->device,"GPU fill: another device");
        require(bytes&&!(offset&3)&&!(bytes&3)&&offset<=view.size&&bytes<=view.size-offset,
                "GPU fill: invalid buffer range");
        VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.srcAccessMask=VK_ACCESS_2_MEMORY_WRITE_BIT|VK_ACCESS_2_HOST_WRITE_BIT;
        barrier.dstStageMask=VK_PIPELINE_STAGE_2_CLEAR_BIT;barrier.dstAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dependency.memoryBarrierCount=1;dependency.pMemoryBarriers=&barrier;
        vkCmdPipelineBarrier2(storage->command,&dependency);
        vkCmdFillBuffer(storage->command,view.buffer,view.offset+offset,bytes,value);
        barrier.srcStageMask=VK_PIPELINE_STAGE_2_CLEAR_BIT;barrier.srcAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask=VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT|VK_ACCESS_2_HOST_READ_BIT;
        vkCmdPipelineBarrier2(storage->command,&dependency);
    }
    void close() override {
        if(storage->closed)throw std::logic_error("GPU command list already closed");
        check(vkEndCommandBuffer(storage->command),"GPU command close");storage->closed=true;
    }
    void reset() override {
        storage->available();check(vkResetCommandPool(storage->device,storage->pool,0),"GPU command reset");
        storage->pending.reset();storage->begin();
    }
};
struct FenceStorage {
    VkDevice device;VkSemaphore semaphore=VK_NULL_HANDLE;uint64_t lastQueued;
    std::mutex mutex;
    FenceStorage(const RenderDevice& rd,uint64_t initial):device(static_cast<VkDevice>(rd.device)),lastQueued(initial) {
        require(device,"GPU fence: missing device");
        VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};type.semaphoreType=VK_SEMAPHORE_TYPE_TIMELINE;type.initialValue=initial;
        VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,&type};
        check(vkCreateSemaphore(device,&info,nullptr,&semaphore),"GPU timeline fence");
    }
    ~FenceStorage(){vkDestroySemaphore(device,semaphore,nullptr);}
    uint64_t completed() const {
        uint64_t value;check(vkGetSemaphoreCounterValue(device,semaphore,&value),"GPU fence completed value");return value;
    }
};
class Fence final:public GpuFence {
public:
    std::shared_ptr<FenceStorage> storage;
    Fence(const RenderDevice& rd,uint64_t initial):storage(std::make_shared<FenceStorage>(rd,initial)){}
    uint64_t completedValue() const override{return storage->completed();}
    bool wait(uint64_t value,uint64_t timeoutNs) const override {
        VkSemaphoreWaitInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};info.semaphoreCount=1;
        info.pSemaphores=&storage->semaphore;info.pValues=&value;
        const auto result=vkWaitSemaphores(storage->device,&info,timeoutNs);
        if(result==VK_TIMEOUT)return false;check(result,"GPU fence wait");return true;
    }
};
class Queue final:public GpuQueue {
    struct Submission {std::shared_ptr<Completion> completion;std::vector<std::shared_ptr<CommandStorage>> lists;};
    struct Signal {std::shared_ptr<FenceStorage> fence;uint64_t value;};
    VkDevice device;VkQueue queue;uint32_t type;
    std::vector<Submission> submissions;
    std::vector<Signal> signals;
    void collect() {
        std::erase_if(submissions,[](const auto& s){return s.completion->ready();});
        std::erase_if(signals,[](const auto& s){return s.fence->completed()>=s.value;});
    }
public:
    Queue(const RenderDevice& rd,const GpuQueueDescription& description):device(static_cast<VkDevice>(rd.device)),type(description.type) {
        require(device&&rd.physicalDevice&&(type==0||type==2)&&description.priority==0&&description.flags==0&&description.nodeMask==1,
                "GPU queue: unsupported native descriptor");
        uint32_t count=0;vkGetPhysicalDeviceQueueFamilyProperties(static_cast<VkPhysicalDevice>(rd.physicalDevice),&count,nullptr);
        std::vector<VkQueueFamilyProperties> properties(count);
        vkGetPhysicalDeviceQueueFamilyProperties(static_cast<VkPhysicalDevice>(rd.physicalDevice),&count,properties.data());
        require(rd.queueFamily<count&&(properties[rd.queueFamily].queueFlags&(type==0?VK_QUEUE_GRAPHICS_BIT:VK_QUEUE_COMPUTE_BIT)),
                "GPU queue: family does not support native type");
        vkGetDeviceQueue(device,rd.queueFamily,0,&queue);
    }
    ~Queue(){vkQueueWaitIdle(queue);submissions.clear();signals.clear();}
    void execute(std::span<GpuCommandList* const> lists) override {
        require(!lists.empty(),"GPU execute: no command lists");collect();
        Submission submission{std::make_shared<Completion>(device),{}};
        std::vector<VkCommandBuffer> commands;
        for(auto* list:lists) {
            auto* native=dynamic_cast<CommandList*>(list);
            require(native&&native->storage->device==device&&native->type()==type,"GPU execute: another backend/device/type");
            const auto& storage=native->storage;storage->available();
            if(!storage->closed)throw std::logic_error("GPU execute: command list not closed");
            require(std::find(commands.begin(),commands.end(),storage->command)==commands.end(),"GPU execute: duplicate command list");
            commands.push_back(storage->command);submission.lists.push_back(storage);
        }
        // Allocate ownership before submission; even immediate client destruction
        // leaves command pools alive until the completion fence signals.
        submissions.push_back(std::move(submission));auto& retained=submissions.back();
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};info.commandBufferCount=uint32_t(commands.size());info.pCommandBuffers=commands.data();
        const auto result=vkQueueSubmit(queue,1,&info,retained.completion->fence);
        if(result!=VK_SUCCESS){submissions.pop_back();check(result,"GPU command execute");}
        for(auto& storage:retained.lists)storage->pending=retained.completion;
    }
    void signal(GpuFence& fence,uint64_t value) override {
        auto* native=dynamic_cast<Fence*>(&fence);
        require(native&&native->storage->device==device,"GPU signal: another backend/device");collect();
        const auto& storage=native->storage;std::lock_guard lock(storage->mutex);
        require(value>storage->lastQueued,"GPU signal: nonincreasing value is unhosted");
        signals.push_back({storage,value});
        VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
        timeline.signalSemaphoreValueCount=1;timeline.pSignalSemaphoreValues=&value;
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO,&timeline};info.signalSemaphoreCount=1;info.pSignalSemaphores=&storage->semaphore;
        const auto result=vkQueueSubmit(queue,1,&info,VK_NULL_HANDLE);
        if(result!=VK_SUCCESS){signals.pop_back();check(result,"GPU queue signal");}
        storage->lastQueued=value;
    }
    void waitIdle() override{check(vkQueueWaitIdle(queue),"GPU queue idle");collect();}
};
}
std::unique_ptr<GpuQueue> createGpuQueue(const RenderDevice& rd,const GpuQueueDescription& description){return std::make_unique<Queue>(rd,description);}
std::unique_ptr<GpuCommandList> createGpuCommandList(const RenderDevice& rd,uint32_t type){return std::make_unique<CommandList>(rd,type);}
std::unique_ptr<GpuFence> createGpuFence(const RenderDevice& rd,uint64_t initial,uint32_t flags) {
    require(flags==0,"GPU fence: unsupported flags");return std::make_unique<Fence>(rd,initial);
}
}
