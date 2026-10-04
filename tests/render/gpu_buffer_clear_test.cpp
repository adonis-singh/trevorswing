// Real zero/pattern clears needed by ModelManager's2c6af70 UAV initialization.
// Native resource/view decoding and GPU allocation/cache state remain caller-owned.
#include "tse/gpu_queue.h"
#include "tse/gpu_buffer.h"
#include "tse/render_device.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>
using namespace tse;
namespace {
void Require(bool condition,const char* why){if(!condition)throw std::runtime_error(why);}
template<class F>void Invalid(F&& f){bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}Require(rejected,"invalid clear accepted");}
template<class F>void Closed(F&& f){bool rejected=false;try{f();}catch(const std::logic_error&){rejected=true;}Require(rejected,"closed command clear accepted");}
}
int main()try{
    GraphicsDevice owner;const auto device=owner.handle();
    constexpr uint64_t words=4096,bytes=words*4;
    const GpuBufferDescription description{1,0,bytes,1,1,1,0,1,0,1,4};
    auto storage=createGpuBuffer(device,{1,0,0,1,1},0,description,8);
    auto readbackDescription=description;readbackDescription.flags=0;
    auto readback=createGpuBuffer(device,{3,0,0,1,1},0,readbackDescription,0x400);
    uint64_t checks=0,guards=0;
    for(uint32_t type:{0u,2u}){
        auto queue=createGpuQueue(device,{type,0,0,1});auto fence=createGpuFence(device,0,0);
        auto commands=createGpuCommandList(device,type);
        const std::array<uint32_t,8> values{0,0xffffffff,0x80000000,1,0x7fc00000,0x11223344,0x000000ff,0};
        std::vector<uint32_t> expected(words);
        for(uint64_t trial=0;trial<24;++trial){
            const uint32_t background=uint32_t(trial)*0x1234567u+0xa5a5a5a5u,value=values[trial%values.size()];
            const uint64_t offset=(trial%7)*4,extent=bytes-offset-(trial%5)*4;
            commands->fillBuffer(*storage,0,bytes,background);
            commands->fillBuffer(*storage,offset,extent,value);
            commands->copyBuffer(*readback,0,*storage,0,bytes);commands->close();
            Closed([&]{commands->fillBuffer(*storage,0,4,0);});
            GpuCommandList* list=commands.get();queue->execute({&list,1});queue->signal(*fence,trial+1);
            Require(fence->wait(trial+1,5'000'000'000ull),"clear GPU completion timed out");
            const GpuRange whole{0,bytes},noRead{0,0};
            const auto* output=static_cast<const uint32_t*>(readback->map(0,&whole));
            for(uint64_t i=0;i<words;++i){const auto wanted=i>=offset/4&&i<(offset+extent)/4?value:background;Require(output[i]==wanted,"clear payload/guard differs");++checks;}
            readback->unmap(0,&noRead);commands->reset();
        }
        Invalid([&]{commands->fillBuffer(*storage,0,0,0);});++guards;
        Invalid([&]{commands->fillBuffer(*storage,1,4,0);});++guards;
        Invalid([&]{commands->fillBuffer(*storage,0,3,0);});++guards;
        Invalid([&]{commands->fillBuffer(*storage,bytes,4,0);});++guards;
        Invalid([&]{commands->fillBuffer(*storage,4,bytes,0);});++guards;
        //Mix copies and clears in one real list; clear must serialize/expose
        //the preceding copy rather than relying on CPU-visible allocation zeros.
        commands->copyBuffer(*storage,0,*readback,0,bytes);
        commands->fillBuffer(*storage,0,bytes,0);
        commands->copyBuffer(*readback,0,*storage,0,bytes);commands->close();
        GpuCommandList* list=commands.get();queue->execute({&list,1});queue->signal(*fence,25);
        Require(fence->wait(25,5'000'000'000ull),"mixed clear completion timed out");
        const GpuRange whole{0,bytes},noRead{0,0};const auto* output=static_cast<const uint32_t*>(readback->map(0,&whole));
        for(uint64_t i=0;i<words;++i){Require(output[i]==0,"mixed GPU clear differs");++checks;}
        readback->unmap(0,&noRead);queue->waitIdle();
    }
    std::printf("GPU buffer clear:50 actual DIRECT/COMPUTE sequences/%llu words0;10 range guards+48 closed-list guardsPASS;zero/pattern/copy ordering; no native resource/view/Game claim\n",(unsigned long long)checks);
    Require(guards==10,"clear guard coverage absent");return 0;
}catch(const std::exception& error){std::fprintf(stderr,"gpu_buffer_clear_test: %s\n",error.what());return 1;}
