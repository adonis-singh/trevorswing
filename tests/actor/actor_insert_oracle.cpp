//Original3093e00/3093650 with native setup and UCRT copies; only actual heap allocation/free are controlled.
#include "msm2/actor.h"
#include "pe.h"
#include <array>
#include <bit>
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
uint64_t randomState=0x4173736574496e73;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
sigjmp_buf nativeFault;
void Division(int) {siglongjmp(nativeFault,1);}
struct Fault {};
alignas(8) std::array<uint8_t,64> header,savedHeader,expectedHeader;
alignas(8) std::array<uint8_t,32768> memory,savedMemory,expectedMemory;
unsigned mutation,allocations;
bool allocateFails;
struct Event {
    unsigned kind;void* heap;uint64_t argument;std::string purpose;uint32_t alignment;
    std::array<uint8_t,64> header;std::array<uint8_t,32768> memory;
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Services final : UidInsertServices {
    [[noreturn]] void DivisionFault() override {throw Fault{};}
    void* AllocateUid(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        events.push_back({0,heap,bytes,purpose?purpose:"<null>",alignment,header,memory});
        ++allocations;
        if(allocateFails)return nullptr;
        if(mutation&1)Write<uint32_t>(header.data()+0x20,4);
        if(mutation&2)Write(header.data()+8,memory.data()+2048);
        if(mutation&4)Write<uint64_t>(header.data()+0x30,0x567800+allocations);
        if(bytes>8192 || allocations>2)std::abort();
        return memory.data()+8192*allocations;
    }
    void FreeUid(void* heap,void* allocation) override {
        events.push_back({1,heap,uintptr_t(allocation),"",0,header,memory});
        if(mutation&8)Write<uint32_t>(header.data()+0x10,Read<uint32_t>(header.data()+0x10)+1);
        if(mutation&16)Write<uint64_t>(header.data()+0x30,0);
    }
} services;
void* MSABI Allocate(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) {return services.AllocateUid(heap,bytes,purpose,alignment);}
void MSABI FreeAllocation(void* heap,void* allocation) {services.FreeUid(heap,allocation);}
}
int main() {
    struct sigaction handler{};handler.sa_handler=Division;sigemptyset(&handler.sa_mask);
    if(sigaction(SIGFPE,&handler,nullptr))return 1;
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
    const auto slot=reinterpret_cast<int32_t(MSABI*)(const void*,uint64_t)>(exe.at(0x3093e00));
    const auto insert=reinterpret_cast<void*(MSABI*)(void*,uint64_t)>(exe.at(0x3093650));
    const auto initialize=reinterpret_cast<bool(MSABI*)(void*,void*,uint64_t,uint64_t)>(exe.at(0x3095570));
    exe.patch_jump(0x312bd60,reinterpret_cast<void*>(&Allocate));exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&FreeAllocation));
    uint64_t checks=0,faults=0,growth=0,releases=0,found=0,missing=0,rejected=0,retained=0;
    for(unsigned c=0;c<90000;++c) {
        const unsigned family=c%3;
        Dirty(header.data(),header.size());Dirty(memory.data(),memory.size());
        const uint32_t capacity=8+2*(c%25),entry=4*(1+c%4);
        initialize(header.data(),memory.data(),uint64_t(capacity)*(entry+8),entry);
        mutation=c%32;allocations=0;allocateFails=c%7==0;
        auto* keys=reinterpret_cast<uint64_t*>(memory.data());
        const unsigned filled=c%5==0?capacity:family==0?capacity/2:capacity-2;
        for(unsigned i=0;i<filled;++i) {
            const uint64_t key=(Random()|1);const uint64_t product=key*0x9e3779b1;
            unsigned at=(uint32_t(product)^uint32_t(product>>32))%capacity;
            while(keys[at])at=(at+1)%capacity;
            keys[at]=key;
        }
        Write<uint32_t>(header.data()+0x10,filled);
        Write(header.data()+0x28,"Actor UID storage");
        Write<uint64_t>(header.data()+0x30,family==0||c%11==0?0:0x123400+c);
        const uint64_t key=c%13==0?0:c%9==0?keys[(c/9)%capacity]:Random()|1;
        if(family==0&&c%17==0)Write<uint32_t>(header.data()+0x14,0);
        if(family&&c%19==0)Write<void*>(header.data(),nullptr);
        if(family&&c%23==0) {Write<uint32_t>(header.data()+0x10,0xffffffff);Write<uint64_t>(header.data()+0x30,0);}
        savedHeader=header;savedMemory=memory;events.clear();
        volatile uintptr_t expected=0;volatile bool expectedFault=false;
        std::array<uintptr_t,4> expectedChain{};
        if(sigsetjmp(nativeFault,1))expectedFault=true;
        else if(family==0)expected=uint32_t(slot(header.data(),key));
        else if(family==1)expected=uintptr_t(insert(header.data(),key));
        else {
            for(unsigned j=0;j<4;++j) {
                void* row=insert(header.data(),key+j);
                expectedChain[j]=uintptr_t(row);
                if(row)Write<uint32_t>(row,0xa1100000+c+j);
            }
        }
        expectedHeader=header;expectedMemory=memory;const auto expectedEvents=events;const unsigned expectedAllocations=allocations;
        header=savedHeader;memory=savedMemory;events.clear();allocations=0;
        uintptr_t actual=0;bool actualFault=false;std::array<uintptr_t,4> actualChain{};
        try {
            if(family==0)actual=uint32_t(UidInsertSlot(header.data(),key,services));
            else if(family==1)actual=uintptr_t(InsertUidMap(header.data(),key,services));
            else for(unsigned j=0;j<4;++j) {
                void* row=InsertUidMap(header.data(),key+j,services);
                actualChain[j]=uintptr_t(row);
                if(row)Write<uint32_t>(row,0xa1100000+c+j);
            }
        }catch(const Fault&) {actualFault=true;}
        checks+=7;
        if(actual!=expected||actualFault!=expectedFault||header!=expectedHeader||memory!=expectedMemory||actualChain!=expectedChain||events!=expectedEvents||allocations!=expectedAllocations) {
            std::printf("FAIL UID insertion%u family%u result%lx/%lx fault%d/%d header%d memory%d chain%d events%zu/%zu allocations%u/%u\n",
                c,family,actual,uintptr_t(expected),actualFault,bool(expectedFault),header!=expectedHeader,memory!=expectedMemory,actualChain!=expectedChain,events.size(),expectedEvents.size(),allocations,expectedAllocations);
            for(unsigned i=0;i<header.size();++i)if(header[i]!=expectedHeader[i])std::printf(" header+%x=%02x/%02x",i,header[i],expectedHeader[i]);
            std::puts("");return 1;
        }
        faults+=actualFault;retained+=family==2;
        if(family==0&&!actualFault) {found+=int32_t(actual)>=0;missing+=int32_t(actual)<0;}
        if(family==1)rejected+=!actual;
        for(const auto& event:events) {growth+=event.kind==0;releases+=event.kind==1;}
    }
    if(!faults||!growth||!releases||!missing||!found||!rejected||!retained)return 1;
    std::printf("actor UID insertion original:90000 roots/%llu state-result-fault-chain-order checks0;DIV%llu grow%llu free%llu found%llu missing%llu rejected%llu retained%llu\n",
        (unsigned long long)checks,(unsigned long long)faults,(unsigned long long)growth,(unsigned long long)releases,(unsigned long long)found,
        (unsigned long long)missing,(unsigned long long)rejected,(unsigned long long)retained);
}
