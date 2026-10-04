// Native3030's phase78e0, after actualCRT metadata initializeraa2f70 and phase-table constructor1561f0.
#include "boot.h"
#include "../../engine/src/core/lifted/teb.h"
#include "../math/pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <vector>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
struct Call {uint64_t kind,size,alignment,flags;bool operator==(const Call&)const=default;};
alignas(16) std::array<uint8_t,1<<20> heap;
size_t cursor=0;
uint64_t allocatorOwner=0;
std::vector<Call> calls;
template<class T> T read(uint64_t p){T v;std::memcpy(&v,reinterpret_cast<void*>(p),sizeof v);return v;}
void writePhaseSchema(std::ostream& out,uint64_t base,uint8_t feature){
    const auto owner=base+0x29c7b10,entries=read<uint64_t>(owner+0x18);
    const auto count=read<uint16_t>(owner+0x20);
    out<<"{\"registration_calls\":1,\"feature29cb211\":"<<unsigned(feature)<<",\"entry_count\":"<<count<<",\"entries\":[";
    for(unsigned k=0;k<count;++k){
        if(k)out<<',';
        out<<"{\"index\":"<<k<<",\"init_rva\":"<<read<uint64_t>(entries+k*40)-base<<'}';
    }
    out<<"],\"phases\":[";unsigned phases=0;
    // Field sources are the actual156e00 traversal, not guessed registration order.
    for(auto node=read<uint64_t>(owner+0x130);node;node=read<uint64_t>(node+0x10)){
        if(phases++)out<<',';
        out<<"{\"phase\":"<<read<uint32_t>(node)<<",\"groups\":[";unsigned groups=0;
        for(auto group=read<uint64_t>(node+8);group;group=read<uint64_t>(group+0x18)){
            if(groups++)out<<',';
            const auto indices=read<uint64_t>(group+8);const auto length=read<uint16_t>(group+0x10);
            out<<'[';
            for(unsigned k=0;k<length;++k){if(k)out<<',';out<<read<uint32_t>(indices+k*4);}
            out<<']';
        }
        out<<"]}";
    }
    out<<"]}";
}
__attribute__((ms_abi)) uint64_t allocate(uint64_t owner,uint64_t size,uint64_t alignment,uint64_t flags){
    if(owner!=allocatorOwner||alignment>4096||(alignment&&(alignment&(alignment-1))))std::abort();
    const auto align=alignment?alignment:16;
    cursor=(cursor+align-1)&~(align-1);
    if(size>heap.size()-cursor)std::abort();
    const auto result=reinterpret_cast<uint64_t>(heap.data()+cursor);cursor+=size;
    calls.push_back({0,size,alignment,flags});return result;
}
__attribute__((ms_abi)) void release(uint64_t owner,uint64_t pointer){
    if(owner!=allocatorOwner||pointer<reinterpret_cast<uint64_t>(heap.data())||pointer>=reinterpret_cast<uint64_t>(heap.data()+heap.size()))std::abort();
    calls.push_back({1,pointer-reinterpret_cast<uint64_t>(heap.data()),0,0});
}
__attribute__((ms_abi)) uint64_t allocatorGroup(uint64_t owner,uint32_t group){
    if(owner!=allocatorOwner||(group!=0&&group!=4))std::abort();
    calls.push_back({2,group,0,0});return allocatorOwner;
}
}

int main(int argc,char** argv){
    if(argc!=3&&argc!=4)return 2;
    std::ofstream schema;
    if(argc==4){schema.open(argv[3]);if(!schema)return 2;schema<<"{\"source\":\"native aa2f70,1561f0,78e0; traversal156e00\",\"samples\":[";}
    auto image=pe::map(argv[1]);
    auto library=pe::map(argv[2],0x5e0000000000);
    const auto memsetImport=library.export_va("memset");
    std::memcpy(reinterpret_cast<void*>(image.va(0x51223cc)),&memsetImport,8);
    using Native=void(__attribute__((ms_abi))*)();
    const auto registration=reinterpret_cast<Native>(image.va(0x78e0));
    const auto initializeMetadata=reinterpret_cast<Native>(image.va(0xaa2f70));
    using Constructor=uint64_t(__attribute__((ms_abi))*)(uint64_t);
    const auto construct=reinterpret_cast<Constructor>(image.va(0x1561f0));
    uint64_t oldGs=0;
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return 2;
    useTls(reinterpret_cast<uint64_t>(gTlsBlock));gTlsBlock[0x638]=1;
    const uint32_t index=0;std::memcpy(reinterpret_cast<void*>(image.va(0x2e97518)),&index,4);
    std::array<uint64_t,16> vtable{};vtable[8]=reinterpret_cast<uint64_t>(&allocate);vtable[10]=reinterpret_cast<uint64_t>(&release);vtable[12]=reinterpret_cast<uint64_t>(&allocatorGroup);
    const uint64_t table=reinterpret_cast<uint64_t>(vtable.data());
    alignas(16) std::array<uint8_t,128> allocator{};std::memcpy(allocator.data(),&table,8);
    allocatorOwner=reinterpret_cast<uint64_t>(allocator.data());
    for(unsigned offset:{0x5c0u,0x5c8u,0x5d0u})std::memcpy(gTlsBlock+offset,&allocatorOwner,8);
    const auto allocateToken=image.va(0x8002000),releaseToken=image.va(0x8002010),groupToken=image.va(0x8002020);
    tse::boot::setExternalCallback(allocateToken,[](auto& cpu){cpu.gpr[0]=allocate(cpu.gpr[1],cpu.gpr[2],cpu.gpr[8],cpu.gpr[9]);});
    tse::boot::setExternalCallback(releaseToken,[](auto& cpu){release(cpu.gpr[1],cpu.gpr[2]);});
    tse::boot::setExternalCallback(groupToken,[](auto& cpu){cpu.gpr[0]=allocatorGroup(cpu.gpr[1],cpu.gpr[2]);});
    std::mt19937 random(0x78e0);
    alignas(16) std::array<uint8_t,16384> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-128)+8;
    unsigned checks=0;uint64_t allocatorCalls=0;
    for(unsigned trial=0;trial<1000;++trial){
        std::array<uint8_t,0x188> state{};
        for(auto& byte:state)byte=uint8_t(random());
        // Static-storage state before CRT36e70 invokes the actual1561f0 constructor.
        std::memset(state.data()+0x20,0,0x148);
        const uint8_t feature=trial&1;
        // aa2f70 owns41518b0's callbacks and4152138's hash buckets; copied dump pointers are not initializers.
        std::array<uint8_t,0x8e0> metadata{};
        std::array<uint8_t,8> metadataGuard{};
        for(auto& byte:metadataGuard)byte=uint8_t(random());metadataGuard[1]=0;
        for(auto& byte:heap)byte=uint8_t(random());
        const auto initialHeap=heap;
        std::memcpy(reinterpret_cast<void*>(image.va(0x29c7af0)),state.data(),state.size());
        std::memcpy(reinterpret_cast<void*>(image.va(0x29cb211)),&feature,1);
        std::memcpy(reinterpret_cast<void*>(image.va(0x41518b0)),metadata.data(),metadata.size());
        std::memcpy(reinterpret_cast<void*>(image.va(0x3fd17f0)),metadataGuard.data(),metadataGuard.size());
        vtable[8]=reinterpret_cast<uint64_t>(&allocate);vtable[10]=reinterpret_cast<uint64_t>(&release);vtable[12]=reinterpret_cast<uint64_t>(&allocatorGroup);
        cursor=0;calls.clear();initializeMetadata();initializeMetadata();construct(image.va(0x29c7b10));registration();
        if(schema.is_open()&&trial<2){if(trial)schema<<',';writePhaseSchema(schema,image.base,feature);if(trial==1)schema<<"]}\n";}
        registration();
        std::array<uint8_t,0x188> expected{};
        std::memcpy(expected.data(),reinterpret_cast<void*>(image.va(0x29c7af0)),expected.size());
        auto expectedMetadata=metadata;auto expectedMetadataGuard=metadataGuard;
        std::memcpy(expectedMetadata.data(),reinterpret_cast<void*>(image.va(0x41518b0)),metadata.size());
        std::memcpy(expectedMetadataGuard.data(),reinterpret_cast<void*>(image.va(0x3fd17f0)),metadataGuard.size());
        const auto expectedHeap=heap;const auto expectedCalls=calls;const auto expectedCursor=cursor;
        heap=initialHeap;cursor=0;calls.clear();
        vtable[8]=allocateToken;vtable[10]=releaseToken;vtable[12]=groupToken;
        std::memcpy(reinterpret_cast<void*>(image.va(0x29c7af0)),state.data(),state.size());
        std::memcpy(reinterpret_cast<void*>(image.va(0x41518b0)),metadata.data(),metadata.size());
        std::memcpy(reinterpret_cast<void*>(image.va(0x3fd17f0)),metadataGuard.data(),metadataGuard.size());
        for(auto& byte:stack)byte=uint8_t(random());const auto initialStack=stack;
        tse::boot::runCallback(rsp,image.va(0xaa2f70),0);tse::boot::runCallback(rsp,image.va(0xaa2f70),0);
        tse::boot::runCallback(rsp,image.va(0x1561f0),image.va(0x29c7b10));
        tse::boot::runCallback(rsp,image.va(0x78e0),0);tse::boot::runCallback(rsp,image.va(0x78e0),0);
        std::array<uint8_t,0x188> actual{};std::memcpy(actual.data(),reinterpret_cast<void*>(image.va(0x29c7af0)),actual.size());
        auto actualMetadata=metadata;auto actualMetadataGuard=metadataGuard;
        std::memcpy(actualMetadata.data(),reinterpret_cast<void*>(image.va(0x41518b0)),metadata.size());
        std::memcpy(actualMetadataGuard.data(),reinterpret_cast<void*>(image.va(0x3fd17f0)),metadataGuard.size());
        checks+=7;allocatorCalls+=calls.size();
        if(actual!=expected||heap!=expectedHeap||calls!=expectedCalls||cursor!=expectedCursor||
           actualMetadata!=expectedMetadata||actualMetadataGuard!=expectedMetadataGuard||
           std::memcmp(stack.data()+stack.size()-120,initialStack.data()+initialStack.size()-120,120)){
            std::fprintf(stderr,"startup registration trial%u cursor%zu/%zu calls%zu/%zu\n",trial,cursor,expectedCursor,calls.size(),expectedCalls.size());return 1;
        }
    }
    if(syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs))return 2;
    std::printf("boot_startup_registration_test:1000 initialized cold/warm pairs/5000 original roots %u metadata+state+heap+order+caller checks/0; %llu allocator calls\n",checks,(unsigned long long)allocatorCalls);
}
