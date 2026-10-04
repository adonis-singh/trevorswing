//Native31d1c90 physical buffer heaps; original allocation/cache policy stays caller-owned.
#include "tse/gpu_buffer.h"
#include "tse/gpu_queue.h"
#include "tse/render_device.h"
#include <array>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include <vector>
using namespace tse;
namespace {
void Require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
template<class F>void Invalid(F&& fn){bool rejected=false;try{fn();}catch(const std::invalid_argument&){rejected=true;}Require(rejected,"invalid placed-buffer operation accepted");}
}
int main()try{
    GraphicsDevice owner;const auto device=owner.handle();
    constexpr uint64_t page=65536,capacity=4*page;
    auto queue=createGpuQueue(device,{0,0,0,1});auto fence=createGpuFence(device,0,0);auto commands=createGpuCommandList(device,0);
    const std::array<GpuHeapProperties,3> sources{{{2,0,0,1,1},{4,2,1,1,1},{4,3,1,1,1}}};
    const std::array<GpuHeapProperties,3> destinations{{{1,0,0,1,1},{4,1,1,1,1},{4,1,2,1,1}}};
    uint64_t checks=0,frames=0,guards=0;
    const GpuRange empty{0,0};
    for(const auto& sourceProperties:sources)for(const auto& destinationProperties:destinations)for(uint32_t count:{17u,1500u,4096u}){
        const uint64_t bytes=uint64_t(count)*4;
        auto sourceHeap=createGpuBufferHeap(device,sourceProperties,0xc0,capacity,0);
        auto destinationHeap=createGpuBufferHeap(device,destinationProperties,0xc0,capacity,page);
        auto readHeap=createGpuBufferHeap(device,{3,0,0,1,1},0xc0,capacity,0);
        const GpuBufferDescription desc{1,0,bytes,1,1,1,0,1,0,1,0};
        const uint32_t sourceState=sourceProperties.type==2?0xac3:0;
        auto source=createPlacedGpuBuffer(*sourceHeap,page,desc,sourceState);
        auto sourceAlias=createPlacedGpuBuffer(*sourceHeap,page,desc,sourceState);
        auto destinationDesc=desc;destinationDesc.flags=4;
        auto first=createPlacedGpuBuffer(*destinationHeap,0,destinationDesc,8);
        auto firstAlias=createPlacedGpuBuffer(*destinationHeap,0,destinationDesc,8);
        auto second=createPlacedGpuBuffer(*destinationHeap,page,destinationDesc,8);
        auto readFirst=createPlacedGpuBuffer(*readHeap,0,desc,0x400);
        auto readSecond=createPlacedGpuBuffer(*readHeap,page,desc,0x400);
        Require(sourceHeap->size()==capacity&&destinationHeap->size()==capacity,"native heap capacity");
        Require(source->gpuAddress()==sourceAlias->gpuAddress()&&first->gpuAddress()==firstAlias->gpuAddress()&&second->gpuAddress()==first->gpuAddress()+page,"actual placed GPU address alias/offset");
        Require(!(first->gpuAddress()&(page-1))&&first->size()==bytes&&second->size()==bytes,"placed logical size/alignment");
        //An alias spanning a second placement must reject overlapping absolute
        //ranges even when their per-view offsets appear disjoint.
        auto largeDesc=destinationDesc;largeDesc.width=2*page;
        auto large=createPlacedGpuBuffer(*destinationHeap,0,largeDesc,8);
        Invalid([&]{commands->copyBuffer(*second,0,*large,page-4,8);});++guards;
        Invalid([&]{commands->copyBuffer(*firstAlias,4,*first,0,bytes-4);});++guards;
        Invalid([&]{createPlacedGpuBuffer(*destinationHeap,1,desc,0);});++guards;
        Invalid([&]{createPlacedGpuBuffer(*destinationHeap,capacity,desc,0);});++guards;
        auto bad=desc;bad.width=capacity+1;Invalid([&]{createPlacedGpuBuffer(*destinationHeap,0,bad,0);});++guards;
        large.reset();sourceHeap.reset();destinationHeap.reset();readHeap.reset();
        auto* input=static_cast<uint32_t*>(source->map(0,&empty));
        std::vector<uint32_t> expected(count);
        for(uint32_t i=0;i<count;++i)input[i]=expected[i]=i*2654435761u+uint32_t(frames);
        auto* alias=static_cast<uint32_t*>(sourceAlias->map(0,&empty));Require(alias==input,"CPU alias pointer differs");
        std::array<void*,8> pointers{};std::vector<std::thread> threads;
        for(size_t i=0;i<pointers.size();++i)threads.emplace_back([&,i]{pointers[i]=sourceAlias->map(0,&empty);sourceAlias->unmap(0,&empty);});
        for(auto& thread:threads)thread.join();
        for(auto pointer:pointers)Require(pointer==input,"concurrent alias map moved");
        sourceAlias->unmap(0,&empty);source->unmap(0,nullptr);
        Invalid([&]{first->map(0,nullptr);});++guards;
        Invalid([&]{sourceAlias->unmap(0,nullptr);});++guards;
        const GpuRange outOfBounds{0,bytes+1};Invalid([&]{source->map(0,&outOfBounds);});++guards;
        Invalid([&]{source->map(1,nullptr);});++guards;
        commands->copyBuffer(*first,0,*source,0,bytes);
        //Both views use the same VkBuffer with distinct physical offsets.
        commands->copyBuffer(*second,0,*first,0,bytes);
        commands->fillBuffer(*firstAlias,4,bytes-8,0xa5b67128);
        commands->copyBuffer(*readFirst,0,*first,0,bytes);commands->copyBuffer(*readSecond,0,*second,0,bytes);
        commands->close();GpuCommandList* list=commands.get();queue->execute({&list,1});queue->signal(*fence,++frames);
        Require(fence->wait(frames,5'000'000'000ull),"placed copy completion timed out");
        const auto* firstWords=static_cast<const uint32_t*>(readFirst->map(0,nullptr));
        const auto* secondWords=static_cast<const uint32_t*>(readSecond->map(0,nullptr));
        for(uint32_t i=0;i<count;++i){Require(firstWords[i]==(i&&i+1<count?0xa5b67128:expected[i]),"shared-heap clear alias differs");Require(secondWords[i]==expected[i],"same-heap disjoint copy differs");checks+=2;}
        readFirst->unmap(0,&empty);readSecond->unmap(0,&empty);commands->reset();
    }
    const GpuHeapProperties upload{2,0,0,1,1};
    auto heap=createGpuBufferHeap(device,upload,0xc0,capacity,0);
    const GpuBufferDescription desc{1,0,4096,1,1,1,0,1,0,1,0};
    Invalid([&]{createPlacedGpuBuffer(*heap,0,desc,0);});++guards;
    Invalid([&]{createGpuBufferHeap(device,upload,4,capacity,0);});++guards;
    Invalid([&]{createGpuBufferHeap(device,upload,0xc0,capacity-1,0);});++guards;
    Invalid([&]{createGpuBufferHeap(device,upload,0xc0,capacity,4096);});++guards;
    auto mapped=createPlacedGpuBuffer(*heap,0,desc,0xac3),retained=createPlacedGpuBuffer(*heap,0,desc,0xac3);
    auto* p=static_cast<uint32_t*>(mapped->map(0,&empty));p[0]=0x849db527;heap.reset();mapped.reset();
    Require(*static_cast<const uint32_t*>(retained->map(0,nullptr))==0x849db527,"mapped placed teardown lost retained storage");++checks;
    retained->unmap(0,&empty);queue->waitIdle();
    std::printf("GPU heaps:27 actual placed copy/clear frames/%llu words0;CPU/GPU aliases+disjoint physical offsets+heap-wrapper teardown+concurrent maps; %llu guardsPASS; native pool/cache policy remains external\n",(unsigned long long)checks,(unsigned long long)guards);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"gpu_heap_test: %s\n",error.what());return 1;}
