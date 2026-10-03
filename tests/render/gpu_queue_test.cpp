// Native DIRECT/COMPUTE upload sequence on real storage: record/copy/close/execute,
// increasing GPU signal, complete, CPU readback. No guest event or COM stand-in.
#include "tse/gpu_queue.h"
#include "tse/gpu_buffer.h"
#include "tse/render_device.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>
#include <vector>
#include <vulkan/vulkan.h>

using namespace tse;
namespace {
void demand(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F>void invalid(F&& operation) {
    bool rejected=false;try{operation();}catch(const std::invalid_argument&){rejected=true;}
    demand(rejected,"unsupported GPU contract accepted");
}
template<class F>void stateError(F&& operation) {
    bool rejected=false;try{operation();}catch(const std::logic_error&){rejected=true;}
    demand(rejected,"invalid command lifecycle accepted");
}
// Hold the real GPU queue at a host-signalled timeline gate. This makes in-use
// reset checks deterministic rather than racing a fast device. Release on errors.
struct Gate {
    VkDevice device;VkQueue queue;VkSemaphore semaphore=VK_NULL_HANDLE;bool released=false;
    explicit Gate(const RenderDevice& rd):device(static_cast<VkDevice>(rd.device)) {
        vkGetDeviceQueue(device,rd.queueFamily,0,&queue);
        VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};type.semaphoreType=VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo create{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,&type};
        demand(vkCreateSemaphore(device,&create,nullptr,&semaphore)==VK_SUCCESS,"GPU gate creation");
        const uint64_t value=1;const VkPipelineStageFlags stage=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
        timeline.waitSemaphoreValueCount=1;timeline.pWaitSemaphoreValues=&value;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO,&timeline};submit.waitSemaphoreCount=1;
        submit.pWaitSemaphores=&semaphore;submit.pWaitDstStageMask=&stage;
        const auto result=vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE);
        if(result!=VK_SUCCESS){vkDestroySemaphore(device,semaphore,nullptr);throw std::runtime_error("GPU gate submission");}
    }
    void release() {
        if(released)return;
        VkSemaphoreSignalInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO};signal.semaphore=semaphore;signal.value=1;
        demand(vkSignalSemaphore(device,&signal)==VK_SUCCESS,"GPU gate release");released=true;
    }
    ~Gate(){release();vkQueueWaitIdle(queue);vkDestroySemaphore(device,semaphore,nullptr);}
};
}
int main() try {
    GraphicsDevice owner;const auto device=owner.handle();
    constexpr size_t words=16384,byteCount=words*4;
    const GpuBufferDescription description{1,0,byteCount,1,1,1,0,1,0,1,0};
    auto upload=createGpuBuffer(device,{2,0,0,1,1},0,description,0xac3);
    auto storageDescription=description;storageDescription.flags=4;
    auto storage=createGpuBuffer(device,{1,0,0,1,1},0,storageDescription,0);
    auto readback=createGpuBuffer(device,{3,0,0,1,1},0,description,0x400);
    size_t checks=0,byteChecks=0;
    for(const uint32_t type:{0u,2u}) {
        auto queue=createGpuQueue(device,{type,0,0,1});
        auto fence=createGpuFence(device,5,0);
        demand(fence->completedValue()==5&&fence->wait(5,0)&&!fence->wait(6,0),"initial/completion timeout mismatch");
        auto first=createGpuCommandList(device,type),second=createGpuCommandList(device,type);
        demand(!first->inFlight(),"new list reports GPU use");
        stateError([&]{GpuCommandList* list=first.get();queue->execute({&list,1});});
        {
            Gate gate(device);
            first->copyBuffer(*storage,0,*upload,0,4);first->close();
            GpuCommandList* list=first.get();queue->execute({&list,1});queue->signal(*fence,6);
            demand(fence->completedValue()==5&&!fence->wait(6,0),"fence completed before held GPU commands");
            demand(first->inFlight()&&first->inFlight(),"pending query lost actual held GPU use");
            stateError([&]{first->reset();});stateError([&]{queue->execute({&list,1});});
            gate.release();demand(fence->wait(6,5'000'000'000ull),"held GPU did not complete");
            demand(!first->inFlight(),"completed list reports GPU use");first->reset();
        }
        for(uint64_t frame=0;frame<32;++frame) {
            const GpuRange noRead{0,0},whole{0,byteCount};
            auto* source=static_cast<uint32_t*>(upload->map(0,&noRead));
            std::vector<uint32_t> expected(words);
            for(size_t i=0;i<words;++i)source[i]=expected[i]=uint32_t(i*0x9e3779b9u)^uint32_t(frame*0x71f9427u+type);
            upload->unmap(0,&whole);
            // Native upload: transition original state -> COPY_DEST, copy,
            // restore original state before a subsequent command-list consumer.
            // Exercise every buffer state accepted by the backend, including
            // read combinations, COMMON and UNORDERED_ACCESS.
            constexpr std::array<uint32_t,9> states{0,1,2,8,0x40,0x80,0x200,0x800,0xac3};
            const uint32_t original=states[frame%states.size()];
            first->bufferBarrier(*storage,original,0x400);
            first->copyBuffer(*storage,0,*upload,0,byteCount);
            first->bufferBarrier(*storage,0x400,original);
            first->close();stateError([&]{first->close();});
            stateError([&]{first->copyBuffer(*storage,0,*upload,0,4);});
            stateError([&]{first->bufferBarrier(*storage,0,0x400);});
            // Multiple lists, actual interior offsets and dependency across copies.
            const uint64_t offset=(frame%7)*4;
            second->bufferBarrier(*storage,original,0x800,0);
            second->copyBuffer(*readback,offset,*storage,offset,byteCount-offset);
            second->bufferBarrier(*storage,0x800,original);
            second->close();
            std::array<GpuCommandList*,2> lists{first.get(),second.get()};queue->execute(lists);
            queue->signal(*fence,frame+7);
            demand(fence->wait(frame+7,5'000'000'000ull),"GPU upload completion timed out");
            demand(fence->completedValue()==frame+7,"signal not visible after wait");
            const auto* result=static_cast<const uint32_t*>(readback->map(0,&whole));
            for(size_t i=size_t(offset/4);i<words;++i){++checks;demand(result[i]==expected[i],"submitted buffer copy differs");}
            readback->unmap(0,&noRead);
            first->reset();second->reset();
        }
        invalid([&]{queue->signal(*fence,38);}); // equal/rewind explicitly unhosted
        invalid([&]{queue->signal(*fence,5);});
        // CopyBufferRegion is a byte operation; neither Vulkan nor the native
        // D3D buffer call requires four-byte offsets or lengths. Check odd index
        // lengths and independent source/destination offsets with surrounding guards.
        const GpuRange whole{0,byteCount},noRead{0,0};
        auto* uploadBytes=static_cast<uint8_t*>(upload->map(0,&noRead));
        auto* readbackBytes=static_cast<uint8_t*>(readback->map(0,&noRead));
        for(size_t i=0;i<byteCount;++i)uploadBytes[i]=uint8_t(i*73+type);
        std::fill_n(readbackBytes,byteCount,uint8_t(0xcd));
        upload->unmap(0,&whole);readback->unmap(0,&whole);
        std::vector<uint8_t> expected(byteCount,0xcd);
        for(size_t i=0;i<32;++i) {
            const size_t sourceOffset=i*67+1,destinationOffset=i*257+3,length=i*3+1;
            first->copyBuffer(*readback,destinationOffset,*upload,sourceOffset,length);
            for(size_t j=0;j<length;++j)expected[destinationOffset+j]=uint8_t((sourceOffset+j)*73+type);
        }
        first->close();GpuCommandList* odd=first.get();queue->execute({&odd,1});
        queue->signal(*fence,39);demand(fence->wait(39,5'000'000'000ull),"odd-byte copies timed out");
        const auto* actualBytes=static_cast<const uint8_t*>(readback->map(0,&whole));
        for(size_t i=0;i<byteCount;++i){++byteChecks;demand(actualBytes[i]==expected[i],"odd-byte copy/guard differs");}
        readback->unmap(0,&noRead);first->reset();
        invalid([&]{first->copyBuffer(*storage,0,*upload,0,0);});
        invalid([&]{first->copyBuffer(*storage,0,*upload,0,byteCount+4);});
        invalid([&]{first->copyBuffer(*storage,0,*storage,4,byteCount-4);});
        invalid([&]{first->bufferBarrier(*storage,4,0x400);});
        invalid([&]{first->bufferBarrier(*storage,0x400,0x408);});
        invalid([&]{first->bufferBarrier(*storage,0,0x400,1);});
        invalid([&]{first->bufferBarrier(*storage,0,0x400,UINT32_MAX,1);});
        invalid([&]{first->bufferBarrier(*storage,0,0x400,UINT32_MAX,2);});
        // Immediate client destruction cannot destroy an in-use VkCommandPool or
        // timeline semaphore: the queue owns their submission lifetimes.
        auto transient=createGpuCommandList(device,type);
        transient->copyBuffer(*storage,0,*upload,0,byteCount);transient->close();
        GpuCommandList* list=transient.get();queue->execute({&list,1});
        queue->signal(*fence,40);transient.reset();fence.reset();queue->waitIdle();
    }
    invalid([&]{createGpuQueue(device,{3,0,0,1});});
    invalid([&]{createGpuQueue(device,{0,1,0,1});});
    invalid([&]{createGpuQueue(device,{0,0,1,1});});
    invalid([&]{createGpuQueue(device,{0,0,0,2});});
    invalid([&]{createGpuCommandList(device,3);});
    invalid([&]{createGpuFence(device,0,1);});
    std::printf("gpu_queue_test: DIRECT/COMPUTE 64 uploads, %zu words/0; 64 odd-byte copies %zu bytes/0; 256 native buffer transitions, GPU timelines, reset/client-release lifecycle, unsupported contracts PASS\n",checks,byteChecks);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"gpu_queue_test: %s\n",e.what());return 1;}
