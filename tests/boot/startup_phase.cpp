// Native3030 calls156e00 with the retained registry; stream/debug/poll and domain init services remain required.
#include "boot.h"
#include "host.h"
#include "tse/simd.h"
#include "../../engine/src/core/lifted/teb.h"
#include "../math/pe.h"
#include "../math/site.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <stdexcept>
#include <vector>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <csignal>
#include <sys/wait.h>

// Controlled native QPC service preserves the ABI represented by the existing
// boot import. It writes the sampled counter and returns BOOL1, no guest spills.
extern "C" {
uint64_t bootPollCounter=0,bootPollCounterCalls=0;
void nativePollCounter();
uint64_t bootDebugReleases=0,bootDebugReleaseHandle=0,bootDebugReleaseCount=0;
void nativeDebugRelease();
}
__asm__(R"(
.text
.globl nativePollCounter
.type nativePollCounter,@function
nativePollCounter:
    movq bootPollCounter(%rip),%rax
    movq %rax,(%rcx)
    incq bootPollCounter(%rip)
    incq bootPollCounterCalls(%rip)
    movl $1,%eax
    ret
.globl nativeDebugRelease
.type nativeDebugRelease,@function
nativeDebugRelease:
    incq bootDebugReleases(%rip)
    movq %rcx,bootDebugReleaseHandle(%rip)
    movq %rdx,bootDebugReleaseCount(%rip)
    movl $1,%eax
    ret
)");

namespace {
template<class T> T read(uint64_t p) { T v;std::memcpy(&v,reinterpret_cast<void*>(p),sizeof v);return v; }
template<class T> void write(uint64_t p,T v) { std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v); }
template<class T> uint64_t address(T& v) { return reinterpret_cast<uint64_t>(&v); }
uint64_t base;
unsigned mode;
struct State {
    alignas(16) std::array<uint8_t,0x170> owner;
    std::array<std::array<uint8_t,0xc0>,2> managers;
    std::array<std::array<uint8_t,0x20>,3> phases;
    std::array<std::array<uint8_t,0x30>,4> groups;
    std::array<std::array<uint32_t,6>,4> indices;
    std::array<std::array<uint8_t,40>,8> entries;
    uint64_t manager;
    bool operator==(const State&) const=default;
} state;
struct Event {
    uint32_t kind,count0,count1,entries;
    uint64_t argument,manager;
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;

State snapshot() { state.manager=read<uint64_t>(base+0x4152170);return state; }
void restore(const State& value) { state=value;write(base+0x4152170,value.manager);events.clear(); }
uint64_t service(uint32_t kind,uint64_t argument) {
    const auto first=address(state.managers[0]),second=address(state.managers[1]);
    const auto manager=read<uint64_t>(base+0x4152170);
    events.push_back({kind,read<uint32_t>(first+0xac),read<uint32_t>(second+0xac),
                     read<uint16_t>(address(state.owner)+0x20),argument,manager});
    if(kind==0xac30e0||kind==0xac27b0) {
        if(argument!=first&&argument!=second)std::abort();
        // Controlled services deliberately change counters; native cached counts must win at the same sites.
        write(argument+0xac,read<uint32_t>(argument+0xac)^0xa57b31u);
        state.managers[argument==second][0x80]^=uint8_t(kind);
    }else if(kind==0x12f8e0) {
        if(argument!=base+0x2e1d398)std::abort();
        // The current group's count was already read; subsequent retained calls see this mutation.
        if(mode&1)write(address(state.groups[0])+0x10,uint16_t(mode%7));
        if(mode&2)write(address(state.owner)+0x20,uint16_t(mode%9));
    }else if(kind==0xce16b0) {
        if(argument!=base+0x42fa028)std::abort(); // Native156efb LEA target.
        state.owner[0x24]^=uint8_t(events.size());
    }else {
        if(kind<0x570f000||kind>=0x570f080||argument>UINT32_MAX)std::abort();
        const auto next=(mode&4)?(manager==first?second:first):manager;
        write(base+0x4152170,next);
        if(mode&8)write(next+0xac,mode%3==0?uint32_t(0):mode%3==1?uint32_t(1):UINT32_MAX);
        state.owner[0x25]^=uint8_t(kind>>5);
        if(mode&16)write(address(state.owner)+0x20,uint16_t((mode+events.size())%9));
    }
    return (argument^kind)+0x123456789ull;
}
#define SERVICE(N) uint64_t __attribute__((ms_abi)) f##N(uint64_t a) { return service(0x##N,a); }
SERVICE(ac30e0) SERVICE(ac27b0) SERVICE(12f8e0) SERVICE(ce16b0)
SERVICE(570f000) SERVICE(570f020) SERVICE(570f040) SERVICE(570f060)
#undef SERVICE
struct LeafPatch {
    uint64_t target;std::array<uint8_t,14> saved;
    LeafPatch(uint64_t p,uint64_t function):target(p) {
        std::memcpy(saved.data(),reinterpret_cast<void*>(p),saved.size());
        std::array<uint8_t,14> jump{0xff,0x25,0,0,0,0};std::memcpy(jump.data()+6,&function,8);
        std::memcpy(reinterpret_cast<void*>(p),jump.data(),jump.size());
    }
    ~LeafPatch(){std::memcpy(reinterpret_cast<void*>(target),saved.data(),saved.size());}
};

alignas(16)std::array<uint8_t,0x30c70> pollObject;
unsigned pollCallbackCalls;
__attribute__((ms_abi)) void pollCallback(){
    write(address(pollObject)+8,read<uint64_t>(address(pollObject)+8)+1);
    bootPollCounter+=read<uint32_t>(address(pollObject)+16);
    ++pollCallbackCalls;
}
bool checkPoll(const pe::Image& image,uint64_t returned){
    struct Counter final:tse::timer::TimerHost{
        uint64_t counter()override{++bootPollCounterCalls;return bootPollCounter++;}
    } counter;
    tse::boot::host::init("data/scratch/engine-ambient/boot/startup-poll-cache","",counter,10000000);
    const auto slot=image.va(0x512162c),savedSlot=read<uint64_t>(slot);
    write(slot,address(nativePollCounter));
    struct RestoreSlot{uint64_t slot,value;~RestoreSlot(){write(slot,value);}} restoreSlot{slot,savedSlot};
    constexpr uint32_t token=0x570f500;
    LeafPatch callback(image.va(token),address(pollCallback));
    uint64_t serviceCalls=0;
    tse::boot::setExternalCallback(image.va(token),[&](auto& registers){
        site::Ctx input{},output{};
        std::memcpy(input.xmm,registers.xmm.data(),sizeof input.xmm);std::memcpy(input.gpr,registers.gpr.data(),sizeof input.gpr);
        const auto entry=input.gpr[site::RSP];
        if((entry&15)!=8||read<uint64_t>(entry)!=image.va(0xce16eb))std::abort();
        site::Patch finish(image.va(0xce16eb));site::run(image.va(token),input,output);
        if(output.gpr[site::RSP]!=entry+8)std::abort();output.gpr[site::RSP]-=8;
        std::memcpy(registers.xmm.data(),output.xmm,sizeof output.xmm);std::memcpy(registers.gpr.data(),output.gpr,sizeof output.gpr);++serviceCalls;
    });
    std::mt19937_64 random(0xce16b0);
    alignas(16)std::array<uint8_t,2048> stack;
    std::array<uint8_t,32> lastCounter;
    const auto region=image.va(0x432ad88),rsp=address(stack)+stack.size()-128+8;
    uint64_t roots=0,checks=0,queries=0,callbacks=0;
    pollObject.fill(0x73);
    for(unsigned trial=0;trial<50000;++trial){
        tse::simd::setcsr(0x1f80|((trial&1)?0x40:0)|((trial&2)?0x8000:0));
        for(auto& byte:lastCounter)byte=uint8_t(random());
        // The original multiplier/threshold are installed constants; retain them.
        const uint64_t now=trial%7==0?UINT64_MAX:trial%7==1?uint64_t(0):random();
        const uint64_t before=trial%3?now-uint64_t(trial%7000000):random();
        write(address(lastCounter)+16,before);std::memcpy(reinterpret_cast<void*>(region),lastCounter.data(),lastCounter.size());
        write(address(pollObject)+8,random());write(address(pollObject)+16,uint32_t(random()%10000000));
        write(address(pollObject)+0x30c38,trial%5?image.va(token):uint64_t(0));
        bootPollCounter=now;
        for(unsigned retained=0;retained<3;++retained){
            for(auto& byte:stack)byte=uint8_t(random());write(rsp,returned);
            site::Ctx input{},expected{};
            for(auto& x:input.xmm)for(auto& word:x)write(address(word),uint32_t(random()));
            for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;input.gpr[site::RCX]=address(pollObject);
            const auto beforeStack=stack;const auto beforeObject=pollObject;const auto beforeNow=bootPollCounter;
            std::memcpy(lastCounter.data(),reinterpret_cast<void*>(region),lastCounter.size());const auto beforeLast=lastCounter;
            bootPollCounterCalls=0;pollCallbackCalls=0;site::run(image.va(0xce16b0),input,expected);expected.gpr[site::RSP]-=8;
            const auto wantedStack=stack;const auto wantedObject=pollObject;const auto wantedNow=bootPollCounter;
            const auto wantedQueries=bootPollCounterCalls,wantedCallbacks=uint64_t(pollCallbackCalls);
            std::memcpy(lastCounter.data(),reinterpret_cast<void*>(region),lastCounter.size());const auto wantedLast=lastCounter;
            stack=beforeStack;pollObject=beforeObject;bootPollCounter=beforeNow;bootPollCounterCalls=0;pollCallbackCalls=0;
            std::memcpy(reinterpret_cast<void*>(region),beforeLast.data(),beforeLast.size());
            tse::boot::CallbackRegisters actual;
            std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
            tse::boot::runCallback(rsp,image.va(0xce16b0),actual);++roots;checks+=5;queries+=wantedQueries;callbacks+=wantedCallbacks;
            const bool sameCpu=!std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)&&!std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr);
            if(!sameCpu||stack!=wantedStack||pollObject!=wantedObject||bootPollCounter!=wantedNow||bootPollCounterCalls!=wantedQueries||pollCallbackCalls!=wantedCallbacks||
               std::memcmp(reinterpret_cast<void*>(region),wantedLast.data(),wantedLast.size())){
                std::fprintf(stderr,"startup poll trial%u retained%u CPU%d stack%d object%d clock%d queries%llu/%llu callbacks%u/%llu last%d\n",trial,retained,sameCpu,
                    stack==wantedStack,pollObject==wantedObject,bootPollCounter==wantedNow,(unsigned long long)bootPollCounterCalls,(unsigned long long)wantedQueries,
                    pollCallbackCalls,(unsigned long long)wantedCallbacks,!std::memcmp(reinterpret_cast<void*>(region),wantedLast.data(),wantedLast.size()));return false;
            }
        }
    }
    tse::boot::setExternalCallback(image.va(token),{});tse::simd::setcsr(0x1f80);
    if(!callbacks||queries<=roots||serviceCalls!=callbacks)return false;
    std::printf("startup poll:%llu retained original roots/%llu wholeCPU-stack-object-clock-guard checks/0; %llu actual QPC queries/%llu registered callbacks; production counter required\n",
        (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)queries,(unsigned long long)callbacks);return true;
}

alignas(16) std::array<uint8_t,16384> arrayHeap;
size_t arrayCursor;
uint64_t arrayAllocator;
struct ArrayCall {uint64_t kind,size,align;bool operator==(const ArrayCall&)const=default;};
std::vector<ArrayCall> arrayCalls;
__attribute__((ms_abi)) uint64_t allocateArray(uint64_t owner,uint64_t size,uint64_t align,uint64_t flags) {
    if(owner!=arrayAllocator||align!=8||flags||size>2048)std::abort();
    arrayCursor=(arrayCursor+7)&~size_t(7);
    if(size+32>arrayHeap.size()-arrayCursor)std::abort();
    const auto result=address(arrayHeap)+arrayCursor;arrayCursor+=size+32;
    arrayCalls.push_back({0,size,align});return result;
}
__attribute__((ms_abi)) void releaseArray(uint64_t owner,uint64_t pointer) {
    if(owner!=arrayAllocator||pointer<address(arrayHeap)||pointer>=address(arrayHeap)+arrayHeap.size())std::abort();
    arrayCalls.push_back({1,pointer-address(arrayHeap),0});
}
bool checkArrayInsert(const pe::Image& image,uint64_t returned) {
    uint64_t oldGs=0;if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return false;
    struct RestoreGs {
        uint64_t value,base;uint32_t index;
        std::array<uint8_t,sizeof gTeb> teb;
        std::array<uint64_t,1024> slots;
        std::array<uint8_t,sizeof gTlsBlock> block;
        ~RestoreGs(){
            write(base+0x2e97518,index);std::memcpy(gTeb,teb.data(),teb.size());
            std::memcpy(gTlsSlots,slots.data(),sizeof gTlsSlots);std::memcpy(gTlsBlock,block.data(),block.size());
            if(syscall(SYS_arch_prctl,ARCH_SET_GS,value))std::abort();
        }
    } restoreGs{oldGs,image.base,read<uint32_t>(image.va(0x2e97518)),{},{},{}};
    std::memcpy(restoreGs.teb.data(),gTeb,sizeof gTeb);std::memcpy(restoreGs.slots.data(),gTlsSlots,sizeof gTlsSlots);
    std::memcpy(restoreGs.block.data(),gTlsBlock,sizeof gTlsBlock);
    const uint32_t tlsIndex=0;write(image.va(0x2e97518),tlsIndex);
    useTls(address(gTlsBlock));gTlsBlock[0x638]=1;
    alignas(16)std::array<uint8_t,128> allocator{};
    std::array<uint64_t,16> vtable{};
    arrayAllocator=address(allocator);write(arrayAllocator,address(vtable));
    for(unsigned offset:{0x5c0u,0x5c8u,0x5d0u})write(address(gTlsBlock)+offset,arrayAllocator);
    constexpr std::array<uint32_t,2> tokens{0x570f300,0x570f320};
    const std::array<uint64_t,2> functions{address(allocateArray),address(releaseArray)};
    std::vector<LeafPatch> patches;patches.reserve(2);
    vtable[8]=image.va(tokens[0]);vtable[10]=image.va(tokens[1]);arrayCalls.reserve(16);
    uint64_t serviceCalls=0;
    for(unsigned k=0;k<2;++k){
        patches.emplace_back(image.va(tokens[k]),functions[k]);
        tse::boot::setExternalCallback(image.va(tokens[k]),[&,k](auto& registers){
            site::Ctx input{},output{};
            std::memcpy(input.xmm,registers.xmm.data(),sizeof input.xmm);std::memcpy(input.gpr,registers.gpr.data(),sizeof input.gpr);
            const auto entry=input.gpr[site::RSP],continuation=read<uint64_t>(entry);
            if((entry&15)!=8||(continuation!=image.va(0xac2daf)&&continuation!=image.va(0xac2fe2)))std::abort();
            site::Patch leafReturned(continuation);
            // Same controlled native allocator leaf on both sides; production supplies a translated allocator.
            site::run(image.va(tokens[k]),input,output);
            if(output.gpr[site::RSP]!=entry+8)std::abort();output.gpr[site::RSP]-=8;
            std::memcpy(registers.xmm.data(),output.xmm,sizeof output.xmm);std::memcpy(registers.gpr.data(),output.gpr,sizeof output.gpr);
            ++serviceCalls;
        });
    }
    alignas(16)std::array<uint8_t,64> object;
    alignas(16)std::array<uint8_t,8192> stack;
    const auto rsp=address(stack)+stack.size()-512+8;
    std::mt19937_64 random(0xac2d70);
    uint64_t roots=0,comparisons=0,grows=0,aliases=0;
    for(unsigned trial=0;trial<20000;++trial){
        for(auto& byte:arrayHeap)byte=uint8_t(random());for(auto& byte:object)byte=uint8_t(random());
        const uint16_t count=uint16_t(trial%65),capacity=uint16_t(count+(trial%3?4:0));
        write(address(object)+8,trial%7||capacity?address(arrayHeap)+32:uint64_t(0));
        write(address(object)+16,count);write(address(object)+18,capacity);arrayCursor=1024;arrayCalls.clear();
        for(unsigned retained=0;retained<3;++retained){
            const auto header=address(object)+8;
            const auto length=read<uint16_t>(header+8);
            for(auto& byte:stack)byte=uint8_t(random());write(rsp,returned);
            site::Ctx input{},expected{};
            for(auto& x:input.xmm)for(auto& word:x)write(address(word),uint32_t(random()));
            for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;input.gpr[site::RCX]=header;
            input.gpr[site::RDX]=(random()&0xffffffff00000000ull)|uint32_t(random()%(length+1));
            const auto source=read<uint64_t>(header);
            input.gpr[site::R8]=trial%4==0?header+8:trial%4==1&&source&&length?source+8*(trial%length):
                                trial%4==2?rsp+0x28:address(object)+32;
            aliases+=trial%4<2;
            input.gpr[site::R9]=(random()&~uint64_t(0xffff))|uint64_t(trial%5?16:1);
            const auto beforeObject=object;const auto beforeHeap=arrayHeap;const auto beforeStack=stack;const auto beforeCursor=arrayCursor;
            arrayCalls.clear();site::run(image.va(0xac2d70),input,expected);expected.gpr[site::RSP]-=8;
            const auto wantedObject=object;const auto wantedHeap=arrayHeap;const auto wantedStack=stack;const auto wantedCalls=arrayCalls;const auto wantedCursor=arrayCursor;
            grows+=!arrayCalls.empty();object=beforeObject;arrayHeap=beforeHeap;stack=beforeStack;arrayCursor=beforeCursor;arrayCalls.clear();
            tse::boot::CallbackRegisters actual;
            std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
            tse::boot::runCallback(rsp,image.va(0xac2d70),actual);++roots;comparisons+=5;
            const bool sameCpu=!std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)&&!std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr);
            if(!sameCpu||object!=wantedObject||arrayHeap!=wantedHeap||stack!=wantedStack||arrayCalls!=wantedCalls||arrayCursor!=wantedCursor){
                std::fprintf(stderr,"array insert trial%u retained%u CPU%d object%d heap%d stack%d calls%d cursor%d\n",trial,retained,sameCpu,
                    object==wantedObject,arrayHeap==wantedHeap,stack==wantedStack,arrayCalls==wantedCalls,arrayCursor==wantedCursor);return false;
            }
        }
    }
    for(auto token:tokens)tse::boot::setExternalCallback(image.va(token),{});
    std::printf("startup stream insertion:%llu retained original roots/%llu CPU-stack-header-heap-order checks/0; %llu grows/%llu source aliases/%llu required allocator calls\n",
        (unsigned long long)roots,(unsigned long long)comparisons,(unsigned long long)grows,(unsigned long long)aliases,(unsigned long long)serviceCalls);
    return true;
}

bool checkCoreLeaves(const pe::Image& image,uint64_t returned) {
    constexpr std::array<uint32_t,5> roots{0x6ebec0,0x4d9a80,0xfe60f0,0xff0080,0xff0040};
    // Native RIP-relative field regions, including guards around each write and the complete list header.
    constexpr std::array<uint32_t,5> regions{0x3e0dbc0,0x3e0dd20,0x432ac50,0x444a4c0,0x44545e0};
    alignas(16)std::array<std::array<uint8_t,48>,5> fields;
    alignas(16)std::array<std::array<uint8_t,40>,6> nodes;
    alignas(16)std::array<uint8_t,48> object;
    alignas(16)std::array<uint8_t,1024> stack;
    const auto rsp=address(stack)+stack.size()-128+8;
    std::mt19937_64 random(0x3030);
    uint64_t comparisons=0,calls=0;
    const auto load=[&](){for(unsigned k=0;k<regions.size();++k)std::memcpy(reinterpret_cast<void*>(image.va(regions[k])),fields[k].data(),fields[k].size());};
    const auto save=[&](){auto value=fields;for(unsigned k=0;k<regions.size();++k)std::memcpy(value[k].data(),reinterpret_cast<void*>(image.va(regions[k])),value[k].size());return value;};
    for(auto root:roots)for(unsigned trial=0;trial<50000;++trial) {
        for(auto& field:fields)for(auto& byte:field)byte=uint8_t(random());
        for(auto& node:nodes)for(auto& byte:node)byte=uint8_t(random());
        for(auto& byte:object)byte=uint8_t(random());
        const bool existing=trial&1;
        write(address(fields[0])+0x10,existing?address(nodes[0]):uint64_t(0));
        write(address(fields[0])+0x18,existing?address(nodes[0]):uint64_t(0));
        write(address(fields[0])+0x20,trial%3?uint64_t(random()):UINT64_MAX);
        fields[1][0x10]=uint8_t(trial%3);
        for(unsigned k=0;k<nodes.size();++k)write(address(nodes[k])+0x20,k==0&&existing?image.va(0x3e0dbd0):uint64_t(trial%4==0?random()|1:0));
        load();
        // Link attempts retain the actual list across three calls, including repeated ownership and null inputs.
        const unsigned retainedCount=root==0x6ebec0?3:1;
        for(unsigned retained=0;retained<retainedCount;++retained) {
            const auto beforeFields=save();const auto beforeNodes=nodes;const auto beforeObject=object;
            for(auto& byte:stack)byte=uint8_t(random());write(rsp,returned);const auto beforeStack=stack;
            site::Ctx input{},expected{};
            for(auto& x:input.xmm)for(auto& word:x)write(address(word),uint32_t(random()));
            for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;
            input.gpr[site::RCX]=root==0x6ebec0?(trial%7?address(nodes[1+retained%2]):0):
                root==0xff0080?(trial%5?address(object)+8:rsp+0x28):uint64_t(random());
            site::run(image.va(root),input,expected);expected.gpr[site::RSP]-=8;
            const auto wantedFields=save();const auto wantedNodes=nodes;const auto wantedObject=object;const auto wantedStack=stack;
            fields=beforeFields;load();nodes=beforeNodes;object=beforeObject;stack=beforeStack;
            tse::boot::CallbackRegisters actual;
            std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
            tse::boot::runCallback(rsp,image.va(root),actual);
            const bool sameCpu=!std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)&&
                               !std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr);
            ++calls;comparisons+=4;
            if(!sameCpu||save()!=wantedFields||nodes!=wantedNodes||object!=wantedObject||stack!=wantedStack) {
                std::fprintf(stderr,"startup leaf%x trial%u retained%u CPU%d fields%d nodes%d object%d stack%d\n",
                    root,trial,retained,sameCpu,save()==wantedFields,nodes==wantedNodes,object==wantedObject,stack==wantedStack);return false;
            }
        }
    }
    std::printf("startup ordinary leaves:%llu original roots/%llu wholeCPU-stack-fields-object checks/0; atomic retained links+guards, poll registration, reset/constructor/singleton\n",
        (unsigned long long)calls,(unsigned long long)comparisons);
    return true;
}

// Actual50-instruction debug enqueue12f620. Native semaphore API is controlled
// here; the production path uses a real registered boot semaphore. Lock/wait
// composition and debug worker initialization need their separate proof.
bool checkDebugEnqueue(const pe::Image& image,uint64_t returned) {
    struct Counter final:tse::timer::TimerHost{uint64_t counter()override{return 0;}} counter;
    tse::boot::host::init("data/scratch/engine-ambient/boot/startup-debug-cache","",counter,10000000);
    const auto slot=image.va(0x5121654),beforeSlot=read<uint64_t>(slot);
    write(slot,address(nativeDebugRelease));
    struct RestoreSlot{uint64_t slot,value;~RestoreSlot(){write(slot,value);}} restoreSlot{slot,beforeSlot};
    alignas(16)std::array<uint8_t,0x280> owner;
    alignas(16)std::array<uint8_t,32> message;
    alignas(16)std::array<uint8_t,8192> stack;
    const auto rsp=address(stack)+stack.size()-512+8;
    std::mt19937_64 random(0x12f620);
    uint64_t calls=0,checks=0,appends=0,full=0,wraps=0,aliases=0;
    for(unsigned trial=0;trial<10000;++trial) {
        for(auto& byte:owner)byte=uint8_t(random());for(auto& byte:message)byte=uint8_t(random());
        const auto initialHead=trial%32,initialCount=trial%3==0?32u:trial%3==1?31u:0u;
        write(address(owner)+0x200,uint64_t(0)); // Explicit native no-lock branch.
        write(address(owner)+0x228,uint32_t(initialHead));write(address(owner)+0x230,uint32_t(initialCount));
        const auto semaphore=tse::boot::host::hostCreateSemaphore(0,65535,0);
        write(address(owner)+0x238,semaphore);
        for(unsigned retained=0;retained<3;++retained) {
            for(auto& byte:stack)byte=uint8_t(random());write(rsp,returned);
            const std::array<uint64_t,5> sources{address(message),address(owner)+16*(trial%32),
                                               address(owner)+0x220,address(owner)+0x228,rsp+0x30};
            const auto source=sources[(trial+retained)%sources.size()];aliases+=source!=address(message);
            site::Ctx input{},expected{};
            for(auto& x:input.xmm)for(auto& word:x)write(address(word),uint32_t(random()));
            for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;
            input.gpr[site::RCX]=address(owner);input.gpr[site::RDX]=source;
            const auto beforeOwner=owner;const auto beforeMessage=message;const auto beforeStack=stack;
            bootDebugReleases=0;bootDebugReleaseHandle=0;bootDebugReleaseCount=0;
            site::run(image.va(0x12f620),input,expected);expected.gpr[site::RSP]-=8;
            const auto wantedOwner=owner;const auto wantedMessage=message;const auto wantedStack=stack;
            const auto releases=bootDebugReleases;
            if(releases>1||(releases&&(bootDebugReleaseHandle!=semaphore||bootDebugReleaseCount!=1)))return false;
            appends+=releases;full+=!releases;wraps+=releases&&read<uint32_t>(address(owner)+0x228)==0;
            owner=beforeOwner;message=beforeMessage;stack=beforeStack;
            tse::boot::CallbackRegisters actual;
            std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
            tse::boot::runCallback(rsp,image.va(0x12f620),actual);++calls;checks+=5;
            if(std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)||std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr)||
               owner!=wantedOwner||message!=wantedMessage||stack!=wantedStack||
               tse::boot::host::hostWaitForSingleObject(semaphore,0)!=(releases?0u:0x102u)||
               tse::boot::host::hostWaitForSingleObject(semaphore,0)!=0x102u) {
                std::fprintf(stderr,"debug enqueue trial%u retained%u release%llu CPU%d owner%d message%d stack%d\n",trial,retained,
                    (unsigned long long)releases,!std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr),
                    owner==wantedOwner,message==wantedMessage,stack==wantedStack);return false;
            }
        }
        tse::boot::host::hostCloseHandle(semaphore);
    }
    std::printf("startup debug enqueue:%llu retained original roots/%llu wholeCPU-stack-owner-message-semaphore checks/0; %llu appends/%llu full/%llu wraps/%llu source aliases; native semaphore boundary controlled, production real registered handle\n",
        (unsigned long long)calls,(unsigned long long)checks,(unsigned long long)appends,(unsigned long long)full,
        (unsigned long long)wraps,(unsigned long long)aliases);
    return calls&&appends&&full&&wraps&&aliases;
}
}

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1]);base=image.base;
    events.reserve(128); // Equal leaf paths in original/ported calls; event storage never grows on a guest stack.
    constexpr std::array<uint32_t,8> targets{0xac30e0,0xac27b0,0x12f8e0,0xce16b0,
                                           0x570f000,0x570f020,0x570f040,0x570f060};
    const std::array<uint64_t,8> functions{address(fac30e0),address(fac27b0),address(f12f8e0),address(fce16b0),
                                          address(f570f000),address(f570f020),address(f570f040),address(f570f060)};
    const auto returned=image.va(0x570f200);
    site::Patch finish(returned); // Return outside the91-instruction body; its156e95 RET overlaps a live branch.
    if(!checkCoreLeaves(image,returned)||!checkArrayInsert(image,returned)||!checkPoll(image,returned)||!checkDebugEnqueue(image,returned))return 1;
    std::vector<LeafPatch> patches;patches.reserve(targets.size());
    for(unsigned k=0;k<targets.size();++k)patches.emplace_back(image.va(targets[k]),functions[k]);
    uint64_t serviceCalls=0,stackChecks=0;
    for(auto target:targets)tse::boot::setExternalCallback(image.va(target),[&,target](auto& registers) {
        site::Ctx input{},output{};
        std::memcpy(input.xmm,registers.xmm.data(),sizeof input.xmm);
        std::memcpy(input.gpr,registers.gpr.data(),sizeof input.gpr);
        const auto entry=input.gpr[site::RSP],continuation=read<uint64_t>(entry);
        constexpr std::array<uint32_t,8> continuations{0x156e2f,0x156e73,0x156e7f,0x156eba,
                                                     0x156edc,0x156ef1,0x156f07,0x156f44};
        bool found=false;for(auto rva:continuations)found|=continuation==image.va(rva);
        found|=continuation==image.va(0x156f4e);
        if((entry&15)!=8||!found)std::abort();
        ++stackChecks;
        site::Patch leafReturned(continuation);
        // Original controlled oracle leaf only. Production providers must supply translated CPU effects.
        site::run(image.va(target),input,output);
        if(output.gpr[site::RSP]!=entry+8)std::abort();output.gpr[site::RSP]-=8;
        std::memcpy(registers.xmm.data(),output.xmm,sizeof output.xmm);
        std::memcpy(registers.gpr.data(),output.gpr,sizeof output.gpr);++serviceCalls;
    });
    std::mt19937_64 random(0x156e00);
    alignas(16)std::array<uint8_t,0x10000> stack{};
    const uint64_t rsp=address(stack)+stack.size()-0x1000+8;
    uint64_t roots=0,checks=0,domainCalls=0,flushCalls=0,managerChanges=0;
    for(unsigned trial=0;trial<20000;++trial) {
        mode=trial;
        for(auto& byte:state.owner)byte=uint8_t(random());
        for(auto& object:state.managers)for(auto& byte:object)byte=uint8_t(random());
        for(auto& object:state.phases)for(auto& byte:object)byte=uint8_t(random());
        for(auto& object:state.groups)for(auto& byte:object)byte=uint8_t(random());
        for(auto& object:state.entries)for(auto& byte:object)byte=uint8_t(random());
        write(address(state.owner)+0x18,address(state.entries));
        write(address(state.owner)+0x20,uint16_t(trial%9));
        write(address(state.owner)+0x130,trial%5?address(state.phases):uint64_t(0));
        for(unsigned p=0;p<state.phases.size();++p) {
            write(address(state.phases[p]),uint32_t(1+p*4));
            write(address(state.phases[p])+8,trial%6?address(state.groups[p]):uint64_t(0));
            write(address(state.phases[p])+0x10,p+1<state.phases.size()?address(state.phases[p+1]):uint64_t(0));
        }
        for(unsigned g=0;g<state.groups.size();++g) {
            write(address(state.groups[g])+8,address(state.indices[g]));
            write(address(state.groups[g])+0x10,uint16_t((trial+g)%7));
            write(address(state.groups[g])+0x18,g+1<state.groups.size()?address(state.groups[g+1]):uint64_t(0));
            for(unsigned k=0;k<state.indices[g].size();++k)
                state.indices[g][k]=k%3==0?UINT32_MAX:uint32_t((trial+g+k)%10);
        }
        for(unsigned k=0;k<state.entries.size();++k)write(address(state.entries[k]),image.va(targets[4+k%4]));
        constexpr std::array<uint32_t,6> counters{0,UINT32_MAX,1,2,0xfffffffe,0x12345678};
        for(unsigned k=0;k<state.managers.size();++k)write(address(state.managers[k])+0xac,counters[(trial+k)%counters.size()]);
        state.manager=address(state.managers[trial&1]);restore(state);
        for(unsigned retained=0;retained<3;++retained) {
            const auto before=snapshot();
            for(auto& byte:stack)byte=uint8_t(random());write(rsp,returned);
            const auto beforeStack=stack;
            site::Ctx input{},expected{};
            for(auto& x:input.xmm)for(auto& word:x)write(address(word),uint32_t(random()));
            for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;input.gpr[site::RCX]=address(state.owner);
            input.gpr[site::RDX]=(trial+retained)%4==3?13:uint32_t(1+((trial+retained)%3)*4);
            events.clear();site::run(image.va(0x156e00),input,expected);expected.gpr[site::RSP]-=8;
            const auto wanted=snapshot();const auto wantedStack=stack;const auto wantedEvents=events;
            restore(before);stack=beforeStack;
            tse::boot::CallbackRegisters actual;
            std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
            tse::boot::runCallback(rsp,image.va(0x156e00),actual);++roots;checks+=4;
            const bool cpuEqual=!std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)&&
                                !std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr);
            if(!cpuEqual||snapshot()!=wanted||stack!=wantedStack||events!=wantedEvents) {
                std::fprintf(stderr,"phase trial%u retained%u CPU%d state%d stack%d order%d sizes%zu/%zu\n",
                    trial,retained,cpuEqual,snapshot()==wanted,stack==wantedStack,events==wantedEvents,events.size(),wantedEvents.size());
                for(unsigned k=0;k<16;++k)if(actual.gpr[k]!=expected.gpr[k])std::fprintf(stderr," GPR%u %llx/%llx\n",k,(unsigned long long)actual.gpr[k],(unsigned long long)expected.gpr[k]);
                return 1;
            }
            for(const auto& event:events){domainCalls+=event.kind>=0x570f000;flushCalls+=event.kind==0xac30e0;}
            managerChanges+=before.manager!=wanted.manager;
        }
    }
    // Collectors/poll/debug now have actual default bodies. Keep the controlled
    // phase boundaries and require an absent dynamic domain callback instead.
    tse::boot::setExternalCallback(image.va(0x570f000),{});mode=0;
    write(address(state.owner)+0x130,address(state.phases[0]));
    write(address(state.owner)+0x18,address(state.entries));write(address(state.owner)+0x20,uint16_t(1));
    write(address(state.phases[0]),uint32_t(1));
    write(address(state.phases[0])+8,address(state.groups[0]));
    write(address(state.groups[0])+8,address(state.indices[0]));write(address(state.groups[0])+0x10,uint16_t(1));
    write(address(state.groups[0])+0x18,uint64_t(0));state.indices[0][0]=0;
    write(address(state.entries[0]),image.va(0x570f000));
    const auto child=fork();if(child<0)return 1;
    if(child==0){
        std::signal(SIGABRT,[](int){_exit(123);}); // Required target rejects; avoid a game-image-sized core dump.
        tse::boot::runCallback(rsp,image.va(0x156e00),address(state.owner),1);_exit(0);
    }
    int status=0;if(waitpid(child,&status,0)!=child)return 1;
    const bool rejected=WIFEXITED(status)&&WEXITSTATUS(status)==123;
    ++checks;if(!rejected)return 1;
    for(auto target:targets)if(target!=0x570f000)tse::boot::setExternalCallback(image.va(target),{});
    std::printf("boot_startup_phase_test:%llu retained original roots/%llu wholeCPU-stack-state-order checks/0; %llu service calls/%llu native return slots/%llu domain callbacks/%llu flushes/%llu manager changes; unbound rejected\n",
        (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)serviceCalls,(unsigned long long)stackChecks,
        (unsigned long long)domainCalls,(unsigned long long)flushCalls,(unsigned long long)managerChanges);
}
