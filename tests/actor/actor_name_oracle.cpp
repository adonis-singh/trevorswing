//Original29673b0/308dd70/2af3e60/2af3ee0; actual catalogue fields borrowed, heap services controlled.
#include "msm2/actor.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t randomState=0x41737365744e616d;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
sigjmp_buf nativeFault;
void Division(int) {siglongjmp(nativeFault,1);}
struct Fault {};
alignas(8) std::array<uint8_t,4096> memory,savedMemory,expectedMemory;
char* source;void* heap;unsigned mutation;bool failed;
struct Event {
    unsigned kind;void* heap;uint64_t argument;std::string purpose;uint32_t alignment;
    std::array<uint8_t,4096> memory;
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Services final : UidMapServices,AssetNameAllocationServices {
    [[noreturn]] void DivisionFault() override {throw Fault{};}
    void* AllocateName(void* actualHeap,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        events.push_back({0,actualHeap,bytes,purpose?purpose:"<null>",alignment,memory});
        if(actualHeap!=heap || bytes>1024 || alignment)std::abort();
        if(mutation&1)source[0]='X';
        if(mutation&2)source[1]=0;  //native copy extent was captured before allocator call
        return failed?nullptr:memory.data()+2048;
    }
    void FreeName(void* actualHeap,void* allocation) override {
        events.push_back({1,actualHeap,uintptr_t(allocation),"",0,memory});
        if(actualHeap!=heap)std::abort();
        if(mutation&4)memory[3072]^=0x45;
    }
} services;
void* MSABI Allocate(void* actualHeap,uint64_t bytes,const char* purpose,uint32_t alignment) {return services.AllocateName(actualHeap,bytes,purpose,alignment);}
void MSABI ReleaseName(void* actualHeap,void* allocation) {services.FreeName(actualHeap,allocation);}
}
int main() {
    struct sigaction handler{};handler.sa_handler=Division;sigemptyset(&handler.sa_mask);
    if(sigaction(SIGFPE,&handler,nullptr))return 1;
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
    const auto search=reinterpret_cast<uint64_t(MSABI*)(const void*,uint32_t,uint32_t,uint64_t)>(exe.at(0x308dd70));
    const auto name=reinterpret_cast<const char*(MSABI*)(uint64_t)>(exe.at(0x29673b0));
    const auto copy=reinterpret_cast<char*(MSABI*)(const char*,const char*)>(exe.at(0x2af3e60));
    const auto release=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2af3ee0));
    exe.patch_jump(0x312bd60,reinterpret_cast<void*>(&Allocate));exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&ReleaseName));
    heap=exe.at(0xbd523b0);
    AssetCatalogue catalogue{exe.ref<uint32_t>(0xbadd160),exe.ref<const void*>(0xbadd168),
        exe.ref<const uint32_t*>(0xbadd190),exe.ref<const char*>(0xbadd198)};
    std::array<uint64_t,129> keys;std::array<uint32_t,129> offsets;
    uint64_t checks=0,faults=0,found=0,missing=0,allocations=0,releases=0;
    for(unsigned c=0;c<120000;++c) {
        const unsigned family=c%3;
        for(unsigned i=0;i<memory.size();++i)memory[i]=uint8_t(Random());
        for(auto& key:keys)key=Random();std::sort(keys.begin(),keys.end());
        for(auto& offset:offsets)offset=uint32_t(Random()%1024);
        const uint32_t count=c%130;const uint64_t key=c%5==0?Random():keys[c%keys.size()];
        const uint32_t stride=family==0&&c%17==0?0:8;
        const uint64_t searchKey=stride?key:keys[0];
        exe.ref<uint32_t>(0xbadd160)=count;exe.ref<const void*>(0xbadd168)=keys.data();
        exe.ref<const uint32_t*>(0xbadd190)=offsets.data();
        exe.ref<const char*>(0xbadd198)=c%7==0?nullptr:reinterpret_cast<const char*>(memory.data());
        source=reinterpret_cast<char*>(memory.data());const unsigned length=c%31;
        for(unsigned i=0;i<length;++i)source[i]=char('a'+i%26);source[length]=0;
        const char* text=c%13==0?nullptr:source;mutation=c%8;failed=c%11==0;
        savedMemory=memory;events.clear();
        volatile uintptr_t expected=0;volatile bool expectedFault=false;
        if(sigsetjmp(nativeFault,1))expectedFault=true;
        else if(family==0)expected=search(keys.data(),stride,count,searchKey);
        else if(family==1)expected=uintptr_t(name(key));
        else {expected=uintptr_t(copy(text,c%7==0?nullptr:"Asset Name String"));release(reinterpret_cast<void*>(expected));}
        expectedMemory=memory;const auto expectedEvents=events;
        memory=savedMemory;events.clear();uintptr_t actual=0;bool actualFault=false;
        try {
            if(family==0)actual=AssetNameIndex(keys.data(),stride,count,searchKey,services);
            else if(family==1)actual=uintptr_t(CatalogueAssetName(catalogue,key,services));
            else {actual=uintptr_t(CopyAssetName(text,c%7==0?nullptr:"Asset Name String",heap,services));DeleteAssetName(reinterpret_cast<void*>(actual),heap,services);}
        }catch(const Fault&) {actualFault=true;}
        checks+=4;
        if(actual!=expected || actualFault!=expectedFault || memory!=expectedMemory || events!=expectedEvents) {
            std::printf("FAIL asset name%u family%u count%u stride%u result%lx/%lx fault%d/%d memory%d events%zu/%zu\n",
                c,family,count,stride,actual,uintptr_t(expected),actualFault,bool(expectedFault),memory!=expectedMemory,events.size(),expectedEvents.size());return 1;
        }
        faults+=actualFault;
        if(family<2&&!actualFault) {const bool hit=family==0?actual!=UINT64_MAX:actual!=0;found+=hit;missing+=!hit;}
        for(const auto& event:events) {allocations+=event.kind==0;releases+=event.kind==1;}
    }
    if(!faults || !found || !missing || !allocations || !releases)return 1;
    std::printf("asset name original:120000 roots/%llu state-result-fault-order checks0;DIV%llu found%llu missing%llu alloc%llu release%llu\n",
        (unsigned long long)checks,(unsigned long long)faults,(unsigned long long)found,(unsigned long long)missing,(unsigned long long)allocations,(unsigned long long)releases);
}
