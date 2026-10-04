// Execute against real allocations using physical-storage-buffer addresses, not CPU mirrors.
#include "vk.h"
#include "vk_gpu_buffer.h"
#include "tse/renderer.h"
#include <array>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include <vector>
using namespace tse;
namespace {
void demand(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F&& f) {
    bool rejected=false;try {f();}catch(const std::invalid_argument&){rejected=true;}
    demand(rejected,"unsupported GPU operation was accepted");
}
void barrier(VkCommandBuffer cb,VkPipelineStageFlags2 src,VkAccessFlags2 srcAccess,
             VkPipelineStageFlags2 dst,VkAccessFlags2 dstAccess) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask=src;b.srcAccessMask=srcAccess;b.dstStageMask=dst;b.dstAccessMask=dstAccess;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dep.memoryBarrierCount=1;dep.pMemoryBarriers=&b;
    vkCmdPipelineBarrier2(cb,&dep);
}
}
int main() try {
    GraphicsDevice owner;
    const auto device=owner.handle();
    vk::Context context({},true,&device);
    demand(context.dev==device.device,"borrowed context changed device");
    {vk::Context sibling({},true,&device);} // destroying one consumer must leave device/other pools alive
    static const uint32_t shader[]={
#include "gpu_buffer_test.comp.inc"
    };
    const auto module=context.shader(shader,sizeof(shader));
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,24};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.pushConstantRangeCount=1;layoutInfo.pPushConstantRanges=&range;
    VkPipelineLayout layout;VK(vkCreatePipelineLayout(context.dev,&layoutInfo,nullptr,&layout));
    VkComputePipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pipelineInfo.layout=layout;pipelineInfo.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pipelineInfo.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;pipelineInfo.stage.module=module;pipelineInfo.stage.pName="main";
    VkPipeline pipeline;VK(vkCreateComputePipelines(context.dev,VK_NULL_HANDLE,1,&pipelineInfo,nullptr,&pipeline));
    const std::array<GpuHeapProperties,3> sources{{{2,0,0,1,1},{4,2,1,1,1},{4,3,1,1,1}}};
    const std::array<GpuHeapProperties,3> destinations{{{1,0,0,1,1},{4,1,1,1,1},{4,1,2,1,1}}};
    GpuBufferDescription desc{1,0,0,1,1,1,0,1,0,1,0};
    uint64_t checked=0;uint32_t cases=0;
    const GpuRange empty{0,0};
    for(uint32_t heapFlags:{0u,0x40u,0x80u,0xc0u})for(uint32_t count:{17u,1500u,1048576u})for(const auto& sourceHeap:sources)for(const auto& destHeap:destinations) {
        // Interior shader pointers exercise actual GPU-VA arithmetic as well as resource base alignment.
        desc.width=(uint64_t(count)+14)*4;
        auto source=createGpuBuffer(device,sourceHeap,heapFlags,desc,sourceHeap.type==2?0xac3:0);
        desc.flags=4;auto destination=createGpuBuffer(device,destHeap,heapFlags,desc,8);desc.flags=0;
        auto readback=createGpuBuffer(device,{3,0,0,1,1},heapFlags,desc,0x400);
        demand(source->size()==desc.width && !(source->gpuAddress()%65536) && !(destination->gpuAddress()%65536),"GPU resource size/alignment");
        auto* words=static_cast<uint32_t*>(source->map(0,&empty));
        std::vector<uint32_t> expected(count);
        for(uint32_t i=0;i<count;++i){words[i+7]=i*2654435761u+cases;expected[i]=(words[i+7]*1664525u+1013904223u)^0xcafe9631u;}
        const GpuRange written{28,28+uint64_t(count)*4};
        auto* nested=source->map(0,&empty);
        demand(nested==words,"nested Map moved resource pointer");
        // Each temporary nested map has an independent thread; the outer mapping retains the pointer.
        std::array<void*,8> addresses{};std::vector<std::thread> workers;
        for(size_t i=0;i<addresses.size();++i)workers.emplace_back([&,i]{addresses[i]=source->map(0,&empty);source->unmap(0,&empty);});
        for(auto& worker:workers)worker.join();
        for(auto p:addresses)demand(p==words,"concurrent nested Map changed pointer");
        source->unmap(0,&written); // visibility even while the outer map is retained
        source->unmap(0,&empty);
        rejects([&]{destination->map(0,nullptr);});
        rejects([&]{source->unmap(0,nullptr);});
        rejects([&]{source->map(1,nullptr);});
        const GpuRange badRange{0,desc.width+1};rejects([&]{source->map(0,&badRange);});
        const auto cb=context.begin();
        barrier(cb,VK_PIPELINE_STAGE_2_HOST_BIT,VK_ACCESS_2_HOST_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_READ_BIT);
        vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
        const struct {uint64_t source,destination;uint32_t count,salt;} params{source->gpuAddress()+28,destination->gpuAddress()+28,count,0xcafe9631u};
        vkCmdPushConstants(cb,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),&params);
        vkCmdDispatch(cb,(count+63)/64,1,1);
        barrier(cb,VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,VK_ACCESS_2_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
        const auto src=vk::bufferView(*destination),dst=vk::bufferView(*readback);
        VkBufferCopy copy{src.offset+28,dst.offset+28,uint64_t(count)*4};
        vkCmdCopyBuffer(cb,src.buffer,dst.buffer,1,&copy);
        barrier(cb,VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_HOST_BIT,VK_ACCESS_2_HOST_READ_BIT);
        context.submitWait(cb);
        const auto* actual=static_cast<const uint32_t*>(readback->map(0,&written));
        for(uint32_t i=0;i<count;++i)demand(actual[i+7]==expected[i],"GPU address compute/readback mismatch");
        checked+=count;++cases;
        readback->unmap(0,&empty);
        // A new map after final Unmap must see the same storage (address need not stay the same).
        actual=static_cast<const uint32_t*>(readback->map(0,nullptr));
        demand(actual[7]==expected[0] && actual[count+6]==expected.back(),"remapped storage lost contents");
        readback->unmap(0,&empty);
    }
    desc.width=6000;
    const GpuHeapProperties standard{1,0,0,1,1};
    rejects([&]{createGpuBuffer(device,standard,1,desc,0);});
    rejects([&]{createGpuBuffer(device,standard,0x20,desc,0);});  //DENY_BUFFERS
    rejects([&]{createGpuBuffer(device,standard,0xe0,desc,0);});
    rejects([&]{createGpuBuffer(device,{4,0,0,1,1},0,desc,0);});
    rejects([&]{createGpuBuffer(device,{2,0,0,1,1},0,desc,0);});
    rejects([&]{createGpuBuffer(device,{3,0,0,1,1},0,desc,0);});
    rejects([&]{createGpuBuffer(device,{1,0,0,2,2},0,desc,0);});
    rejects([&]{createGpuBuffer(device,standard,0,desc,8);});
    rejects([&]{createGpuBuffer(device,standard,0,desc,4);});
    for(unsigned field=0;field<5;++field) {
        auto bad=desc;
        if(field==0)bad.width=0;
        if(field==1)bad.dimension=3;
        if(field==2)bad.alignment=4096;
        if(field==3)bad.format=28;
        if(field==4)bad.flags=8;
        rejects([&]{createGpuBuffer(device,standard,0,bad,0);});
    }
    // Native first request descriptor is4MiB/stateCOMMON; this fixture selects custom L1 explicitly.
    // The startup's final heap tuple still depends on native adapter/config values.
    desc.width=4*1024*1024;
    auto first=createGpuBuffer(device,{4,1,2,1,1},0,desc,0);
    demand(first->size()==4*1024*1024 && first->gpuAddress()!=0,"native first committed buffer");
    auto mappedAtDestruction=createGpuBuffer(device,{2,0,0,1,1},0,desc,0xac3);
    mappedAtDestruction->map(0,&empty);mappedAtDestruction.reset();
    vkDestroyPipeline(context.dev,pipeline,nullptr);vkDestroyPipelineLayout(context.dev,layout,nullptr);vkDestroyShaderModule(context.dev,module,nullptr);
    std::printf("gpu_buffer_test: %u real GPU address cases, %llu words, 0 mismatches; native0/40/80/c0 heap restrictions, nested/concurrent Map, remap, native4MiB and invalid contracts PASS\n",cases,static_cast<unsigned long long>(checked));
    return 0;
} catch(const std::exception& e) {std::fprintf(stderr,"gpu_buffer_test: %s\n",e.what());return 1;}
