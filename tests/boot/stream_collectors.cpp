// Native ac30e0/ac27b0 retain manager queues; allocator/task vtables are required oracle services.
#include "boot.h"
#include "../../engine/src/core/lifted/teb.h"
#include "../../engine/tests/gta_dump.h"
#include "../math/site.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <random>
#include <stdexcept>

namespace {
template<class T>T read(uint64_t pointer){T value;std::memcpy(&value,reinterpret_cast<void*>(pointer),sizeof value);return value;}
template<class T>void write(uint64_t pointer,T value){std::memcpy(reinterpret_cast<void*>(pointer),&value,sizeof value);}
template<class T>uint64_t address(T& value){return reinterpret_cast<uint64_t>(&value);}
alignas(16)std::array<uint8_t,65536> heap;
alignas(16)std::array<uint8_t,0xc0> manager;
std::array<std::array<uint8_t,128>,2> allocators;
size_t cursor;
struct Event {uint64_t kind,a,b,c;bool operator==(const Event&)const=default;};
std::vector<Event> events;
uint64_t allocations,executions,destructions,frees;
uint64_t job(unsigned index){return address(heap)+0x400+index*0xc0;}
uint64_t offset(uint64_t pointer){
    if(pointer<address(heap)||pointer>=address(heap)+heap.size())std::abort();
    return pointer-address(heap);
}
__attribute__((ms_abi)) uint64_t allocate(uint64_t owner,uint64_t size,uint64_t alignment,uint64_t flags){
    if((owner!=address(allocators[0])&&owner!=address(allocators[1]))||alignment!=8||flags||size>2048)std::abort();
    cursor=(cursor+7)&~size_t(7);
    if(size+32>heap.size()-cursor)std::abort();
    const auto result=address(heap)+cursor;cursor+=size+32;
    events.push_back({0,owner,size,alignment});++allocations;return result;
}
__attribute__((ms_abi)) void release(uint64_t owner,uint64_t pointer){
    if(owner!=address(allocators[0])&&owner!=address(allocators[1]))std::abort();
    events.push_back({1,owner,offset(pointer),0});++frees;
}
__attribute__((ms_abi)) void runTask(uint64_t object){
    const auto current=read<uint64_t>(address(manager)+0xa0);
    if(!current||read<uint64_t>(current+0x38)!=object)std::abort();
    events.push_back({2,offset(current),object,read<uint16_t>(address(manager)+0x98)});++executions;
    write(current+0xa2,uint16_t(read<uint16_t>(current+0xa2)+1));
    manager[0x56]^=8; // Retained callbacks may change the manager's allocator-selection flag.
}
__attribute__((ms_abi)) void runCallback(uint64_t object,uint64_t data,uint64_t parameter){
    const auto current=read<uint64_t>(address(manager)+0xa0);
    if(!current||read<uint64_t>(current+0x78)!=object)std::abort();
    events.push_back({3,offset(current),read<uint64_t>(data),read<uint64_t>(parameter)});++executions;
    write(data,read<uint64_t>(data)^0x754db601u);write(parameter,read<uint64_t>(parameter)+0x8f3791u);
    write(current+0xa2,uint16_t(read<uint16_t>(current+0xa2)+1));
}
__attribute__((ms_abi)) void destroy(uint64_t object,uint64_t allocated){
    const auto current=read<uint64_t>(address(manager)+0xa0);
    // Preserve the actual current-item value at the native destruction site.
    events.push_back({4,offset(object),allocated,current});++destructions;
    write(object+8,read<uint64_t>(object+8)^0x74cc701u);
}
struct LeafPatch {
    uint64_t target;std::array<uint8_t,14> saved;
    LeafPatch(uint64_t p,uint64_t function):target(p){
        std::memcpy(saved.data(),reinterpret_cast<void*>(p),saved.size());
        std::array<uint8_t,14> jump{0xff,0x25,0,0,0,0};std::memcpy(jump.data()+6,&function,8);
        std::memcpy(reinterpret_cast<void*>(p),jump.data(),jump.size());
    }
    ~LeafPatch(){std::memcpy(reinterpret_cast<void*>(target),saved.data(),saved.size());}
};
}

int main(int argc,char** argv)try {
    if(argc!=2)return 2;
    gd::load_images(argv[1]);const auto& image=gd::g_exe;
    uint64_t oldGs=0;if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return 2;
    struct RestoreGs{uint64_t value;~RestoreGs(){if(syscall(SYS_arch_prctl,ARCH_SET_GS,value))std::abort();}} restoreGs{oldGs};
    const uint32_t index=0;write(image.va(0x2e97518),index);useTls(address(gTlsBlock));gTlsBlock[0x638]=1;
    events.reserve(4096);
    const std::array<uint32_t,5> tokens{0x570f300,0x570f320,0x570f400,0x570f420,0x570f440};
    const std::array<uint64_t,5> functions{address(allocate),address(release),address(runTask),address(runCallback),address(destroy)};
    std::vector<LeafPatch> patches;patches.reserve(tokens.size());
    uint64_t serviceCalls=0;
    for(unsigned k=0;k<tokens.size();++k){
        patches.emplace_back(image.va(tokens[k]),functions[k]);
        tse::boot::setExternalCallback(image.va(tokens[k]),[&,k](auto& registers){
            site::Ctx input{},output{};
            std::memcpy(input.xmm,registers.xmm.data(),sizeof input.xmm);std::memcpy(input.gpr,registers.gpr.data(),sizeof input.gpr);
            const auto entry=input.gpr[site::RSP],continuation=read<uint64_t>(entry);
            if((entry&15)!=8||continuation<image.va(0xac27b0)||continuation>=image.va(0xac3400))std::abort();
            site::Patch returned(continuation);
            // Same controlled leaf on both sides; production supplies the actual allocator/task implementations.
            site::run(image.va(tokens[k]),input,output);
            if(output.gpr[site::RSP]!=entry+8)std::abort();output.gpr[site::RSP]-=8;
            std::memcpy(registers.xmm.data(),output.xmm,sizeof output.xmm);std::memcpy(registers.gpr.data(),output.gpr,sizeof output.gpr);
            ++serviceCalls;
        });
    }
    std::array<uint64_t,16> allocatorTable{};allocatorTable[8]=image.va(tokens[0]);allocatorTable[10]=image.va(tokens[1]);
    std::array<uint64_t,5> taskTable{},callbackTable{};
    taskTable[2]=image.va(tokens[2]);taskTable[4]=image.va(tokens[4]);
    callbackTable[2]=image.va(tokens[3]);callbackTable[4]=image.va(tokens[4]);
    alignas(16)std::array<uint8_t,16384> stack;
    const auto rsp=address(stack)+stack.size()-512+8,returned=image.va(0x570f200);
    site::Patch finish(returned);
    std::mt19937_64 random(0xac30e0);
    uint64_t roots=0,checks=0,nested=0,pending=0,early=0;
    for(uint32_t root:{0xac30e0u,0xac27b0u})for(unsigned trial=0;trial<10000;++trial){
        for(auto& byte:heap)byte=uint8_t(random());for(auto& byte:manager)byte=uint8_t(random());
        for(auto& allocator:allocators)for(auto& byte:allocator)byte=uint8_t(random());
        for(auto& allocator:allocators)write(address(allocator),address(allocatorTable));
        for(unsigned slot:{0x5c0u,0x5d0u})write(address(gTlsBlock)+slot,address(allocators[0]));
        write(address(gTlsBlock)+0x5c8,trial&1?address(allocators[1]):address(allocators[0]));
        write(address(gTlsBlock)+0x5dc,uint32_t(0));write(address(gTlsBlock)+0x5e0,uint64_t(0));write(address(gTlsBlock)+0x5e8,uint64_t(0));
        const unsigned count=trial%34;
        write(address(manager)+0x68,uint64_t(0)); // Native uninitialized-lock branch only; OS lock/wait composition stays required.
        write(address(manager)+0x90,trial%7||count?address(heap)+32:uint64_t(0));
        write(address(manager)+0x98,uint16_t(count));write(address(manager)+0x9a,uint16_t(count?count:trial%7?4:0));
        write(address(manager)+0xb0,uint32_t(0));write(address(manager)+0xa0,uint64_t(random()));
        std::array<uint8_t,32> globals;for(auto& byte:globals)byte=uint8_t(random());
        write(address(globals)+8,address(manager));globals[16]=trial%13?0:1;
        std::memcpy(reinterpret_cast<void*>(image.va(0x4152168)),globals.data(),globals.size());
        for(unsigned k=0;k<64;++k){
            const auto item=job(k);write(item,address(taskTable));write(item+0x40,address(callbackTable));
            write(item+0x38,k%3?item:uint64_t(0));write(item+0x78,k%4?item+0x40:uint64_t(0));
            const bool type=k&1;heap[item-address(heap)+0xa0]=type;
            if(type)write(item+0x38,item);else write(item+0x78,item+0x40);
            heap[item-address(heap)+0xa1]=root==0xac30e0||k>=count||trial%5?1:uint8_t(k%3==0);
            write(item+0x80,k%4?address(heap)+0x3c00+k*8:uint64_t(0));write(item+0x88,random());
            write(item+0x90,k%6?address(heap)+0x3400+k*24:uint64_t(0));
            write(item+0x98,uint16_t(0));write(item+0x9a,uint16_t(k%6?3:0));
            if(k<count)write(address(heap)+32+k*8,item);
        }
        // Actual recursive/nested queue insertion: two original parents share a child-array allocation.
        if(count>1&&trial%4){
            const unsigned children=1+trial%3;
            write(job(0)+0x90,address(heap)+0x3400);write(job(0)+0x98,uint16_t(children));
            write(job(0)+0x9a,uint16_t(children));nested+=children;
            for(unsigned k=0;k<children;++k)write(address(heap)+0x3400+k*8,job(48+k));
        }
        cursor=0x4000;
        for(unsigned retained=0;retained<3;++retained){
            if(retained==2&&root==0xac27b0){
                const auto list=read<uint64_t>(address(manager)+0x90);const auto length=read<uint16_t>(address(manager)+0x98);
                for(unsigned k=0;k<length;++k)write(read<uint64_t>(list+k*8)+0xa1,uint8_t(1));
            }
            pending+=read<uint16_t>(address(manager)+0x98);early+=read<uint8_t>(image.va(0x4152178))!=0;
            for(auto& byte:stack)byte=uint8_t(random());write(rsp,returned);
            site::Ctx input{},expected{};
            for(auto& x:input.xmm)for(auto& word:x)write(address(word),uint32_t(random()));
            for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;input.gpr[site::RCX]=address(manager);
            const auto beforeManager=manager;const auto beforeHeap=heap;const auto beforeStack=stack;
            std::array<uint8_t,sizeof gTlsBlock> beforeTls;std::memcpy(beforeTls.data(),gTlsBlock,beforeTls.size());
            std::memcpy(globals.data(),reinterpret_cast<void*>(image.va(0x4152168)),globals.size());
            const auto beforeGlobals=globals;const auto beforeCursor=cursor;
            events.clear();site::run(image.va(root),input,expected);expected.gpr[site::RSP]-=8;
            const auto wantedManager=manager;const auto wantedHeap=heap;const auto wantedStack=stack;const auto wantedEvents=events;
            std::array<uint8_t,sizeof gTlsBlock> wantedTls;std::memcpy(wantedTls.data(),gTlsBlock,wantedTls.size());
            std::memcpy(globals.data(),reinterpret_cast<void*>(image.va(0x4152168)),globals.size());
            const auto wantedGlobals=globals;const auto wantedCursor=cursor;
            manager=beforeManager;heap=beforeHeap;stack=beforeStack;cursor=beforeCursor;events.clear();
            std::memcpy(gTlsBlock,beforeTls.data(),beforeTls.size());std::memcpy(reinterpret_cast<void*>(image.va(0x4152168)),beforeGlobals.data(),beforeGlobals.size());
            tse::boot::CallbackRegisters actual;
            std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
            tse::boot::runCallback(rsp,image.va(root),actual);++roots;checks+=7;
            const bool sameCpu=!std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)&&!std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr);
            if(!sameCpu||manager!=wantedManager||heap!=wantedHeap||stack!=wantedStack||events!=wantedEvents||cursor!=wantedCursor||
               std::memcmp(gTlsBlock,wantedTls.data(),wantedTls.size())||std::memcmp(reinterpret_cast<void*>(image.va(0x4152168)),wantedGlobals.data(),wantedGlobals.size())){
                std::fprintf(stderr,"stream collector%x trial%u retained%u CPU%d manager%d heap%d stack%d events%d cursor%d TLS%d globals%d\n",root,trial,retained,
                    sameCpu,manager==wantedManager,heap==wantedHeap,stack==wantedStack,events==wantedEvents,cursor==wantedCursor,
                    !std::memcmp(gTlsBlock,wantedTls.data(),wantedTls.size()),!std::memcmp(reinterpret_cast<void*>(image.va(0x4152168)),wantedGlobals.data(),wantedGlobals.size()));return 1;
            }
        }
    }
    for(auto token:tokens)tse::boot::setExternalCallback(image.va(token),{});
    std::printf("startup stream collectors:%llu retained original roots/%llu wholeCPU-stack-manager-heap-TLS-order checks/0; %llu nested/%llu queued/%llu guarded; %llu allocator/%llu execution/%llu destruction/%llu free calls (both sides); lock/wait backends remain required\n",
        (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)nested,(unsigned long long)pending,(unsigned long long)early,
        (unsigned long long)allocations,(unsigned long long)executions,(unsigned long long)destructions,(unsigned long long)frees);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"stream collectors:%s\n",error.what());return 1;}
