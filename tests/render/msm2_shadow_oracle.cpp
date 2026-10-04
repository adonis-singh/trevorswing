// Whole native material-shadow selection 2ae8830: original pass clamp, resource bits, stage packet,
// debug pixel-state override and displacement return. Only terminal device bindings are adapted.
#include "msm2_hero.h"
#include "../math/pe.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <stdexcept>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
tse::Msm2ShadowPassGpu actual;
std::vector<uint32_t> calls;
uint64_t context,device,resource32,resource33;
MSABI void pipeline(void* source,const void* packet) {
    if(reinterpret_cast<uint64_t>(source)!=context)std::abort();
    std::memcpy(actual.pipeline.data(),packet,40);calls.push_back(0);
}
MSABI void resource(void* source,uint32_t slot,uint32_t count,const void* view,uint32_t bytes) {
    if(reinterpret_cast<uint64_t>(source)!=context||count!=1||bytes!=16||
       (slot!=32&&slot!=33)||reinterpret_cast<uint64_t>(view)!=(slot==32?resource32:resource33))std::abort();
    actual.resourceMask|=1u<<(slot-32);calls.push_back(slot);
}
MSABI void pixel(void* source,uint64_t state,uint32_t a,uint32_t b) {
    if(reinterpret_cast<uint64_t>(source)!=device||a||b)std::abort();
    actual.pixelState=state;calls.push_back(1);
}
void jump(const pe::Image& image,uint32_t rva,void* target) {
    auto* p=reinterpret_cast<uint8_t*>(image.va(rva));p[0]=0x48;p[1]=0xb8;
    const auto address=reinterpret_cast<uint64_t>(target);std::memcpy(p+2,&address,8);p[10]=0xff;p[11]=0xe0;
}
template<class T> void put(void* p,size_t offset,T value) {std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof(value));}
}
int main() {
    const auto image=pe::map(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    jump(image,0x2c64e90,reinterpret_cast<void*>(&pipeline));
    jump(image,0x2c654d0,reinterpret_cast<void*>(&resource));
    std::array<uint64_t,10> vtable{};vtable[9]=reinterpret_cast<uint64_t>(&pixel);
    const uint64_t object=reinterpret_cast<uint64_t>(vtable.data());device=reinterpret_cast<uint64_t>(&object);
    context=image.va(0xc0bc770);resource32=image.va(0x9f92dd0);resource33=image.va(0x9f938d0);
    put(reinterpret_cast<void*>(context),0,device);put(reinterpret_cast<void*>(image.va(0xc0bcd40)),0,uint8_t(0));
    using Run=float(MSABI*)(uint32_t,uint32_t,const void*,uint32_t);
    const auto run=reinterpret_cast<Run>(image.va(0x2ae8830));
    std::array<uint8_t,0xb0> graph{};
    std::array<std::array<uint32_t,0x280/4>,8> passes{};
    put(graph.data(),0x40,reinterpret_cast<uint64_t>(passes.data()));
    std::mt19937 rng(0x2ae8830);size_t checks=0,differences=0,bindings=0,clamped=0,debug=0,displaced=0;
    for(uint32_t n=0;n<200000;++n) {
        for(auto& pass:passes)for(auto& word:pass)word=rng();
        const uint8_t count=uint8_t(1+rng()%passes.size());put(graph.data(),0xa6,count);
        const uint32_t index=n%5==0?UINT32_MAX:rng()%12,mode=n%7==0?27:rng()%50;
        put(reinterpret_cast<void*>(image.va(0xc0b177c)),0,mode);
        actual={};calls.clear();actual.displacementBits=std::bit_cast<uint32_t>(run(rng(),4,graph.data(),index));
        const std::span<const uint8_t> source(reinterpret_cast<const uint8_t*>(passes.data()),size_t(count)*0x280);
        const auto expected=tse::msm2ShadowPassGpu(source,index,mode);
        const auto* a=reinterpret_cast<const uint8_t*>(&actual);const auto* e=reinterpret_cast<const uint8_t*>(&expected);
        static_assert(sizeof(actual)==56);
        for(size_t off=0;off<sizeof(actual);off+=4) {
            uint32_t aw,ew;std::memcpy(&aw,a+off,4);std::memcpy(&ew,e+off,4);++checks;
            if(aw==ew)continue;
            if(differences++<12)std::printf("shadow pass%u index%u mode%u +%zx: %08x/%08x\n",count,index,mode,off,aw,ew);
        }
        std::vector<uint32_t> expectedCalls;
        if(expected.resourceMask&1)expectedCalls.push_back(32);
        if(expected.resourceMask&2)expectedCalls.push_back(33);
        expectedCalls.push_back(0);expectedCalls.push_back(1);
        ++checks;differences+=calls!=expectedCalls;bindings+=calls.size();
        clamped+=index>=count;debug+=mode==27;displaced+=expected.pipeline[4]!=(uint64_t(4)<<32);
    }
    size_t rejected=0;
    for(const size_t bytes:{size_t(0),size_t(0x27f),size_t(0x280*256)}) {
        std::vector<uint8_t> invalid(bytes);
        try {tse::msm2ShadowPassGpu(invalid,0,0);}catch(const std::invalid_argument&) {++rejected;}
    }
    differences+=rejected!=3;
    std::printf("native material shadow:200000 cases/%zu checks/%zu differences,%zu ordered bindings,%zu clamped,%zu debug,%zu displaced,guards%zu/3\n%s\n",
                checks,differences,bindings,clamped,debug,displaced,rejected,differences?"FAIL":"PASS");
    return differences?1:0;
}
