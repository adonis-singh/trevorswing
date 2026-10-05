// Original SettingsHeap parent and allocation roots through the runtime backend dispatcher.
#include "msm2_heap.h"
#include "pe.h"
#include "tse/platform_sync.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
void Require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
struct Diagnostics final : tse::Msm2MemoryDiagnostics {
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("unexpected page division fault");}
    void AllocationFailure(void*,LinearHeap&,const char*,uint64_t) override {throw std::runtime_error("unexpected permanent allocator callback");}
    void LogExhausted(const char*) override {throw std::runtime_error("unexpected permanent log exhaustion");}
    void ReserveFailure(uint32_t,const char*,uint32_t) override {throw std::runtime_error("unexpected reserve failure");}
    void DecommitFailure(void*,uint32_t,uint32_t) override {throw std::runtime_error("unexpected decommit failure");}
    void ReleaseFailure(void*,uint32_t) override {throw std::runtime_error("unexpected release failure");}
    void ArenaDiagnostic(const char*,uint64_t,uint64_t) override {throw std::runtime_error("unexpected arena diagnostic");}
};
struct Event {
    unsigned kind;uintptr_t pointer;uint32_t value;std::string name;
    bool operator==(const Event&) const=default;
};
struct Services final : tse::Msm2HeapServices {
    std::vector<Event> events;
    tse::PlatformSync sync;
    void CriticalSection(void* p,uint32_t spin,const char* name,bool tracked) override {
        Require(spin==0x50&&tracked,"first heap critical-section arguments changed");
        events.push_back({0,uintptr_t(p),spin,name});
        if(auto error=sync.initialize(p,spin))throw std::system_error(error,"heap critical section");
    }
    void DeleteCriticalSection(void* p) override {
        const auto* heap=static_cast<const uint8_t*>(p)-8;
        Require(Read<void*>(heap+0xd8)&&Read<void*>(heap+0xe0),"section deletion was reordered after backend destruction");
        Require(!Read<void*>(heap+0x98)&&!Read<void*>(heap+0xa0)&&!Read<void*>(heap+0xa8)&&!Read<void*>(heap+0x50),"section deletion preceded deferred/child cleanup");
        events.push_back({5,uintptr_t(p),0,{}});sync.destroy(p);
    }
    uint32_t ThreadId() override {events.push_back({1,0,0,{}});return tse::PlatformSync::threadId();}
    void Lock(void* p) override {events.push_back({2,uintptr_t(p),0,{}});sync.lock(p);}
    void Unlock(void* p) override {events.push_back({3,uintptr_t(p),0,{}});sync.unlock(p);}
    void* AllocateBookkeeping(void*,uint64_t,uint32_t,const char*) override {throw std::runtime_error("unexpected bookkeeping provider");}
    void InitializePool(void*,uint64_t,const uint16_t*,int64_t,uint32_t,const char*,uint32_t) override {throw std::runtime_error("unexpected pool initializer");}
    void* PoolAllocate(void*,uint64_t) override {throw std::runtime_error("unexpected pool allocation");}
    bool PoolFree(void*,void*) override {throw std::runtime_error("unexpected pool free");}
    uint64_t PoolSize(void*,void*) override {throw std::runtime_error("unexpected pool query");}
    uint32_t Random() override {throw std::runtime_error("unexpected random fill");}
    void Pattern(void*,uint64_t) override {throw std::runtime_error("unexpected pattern fill");}
    void Failure(Heap& h,uint32_t flags) override {events.push_back({4,uintptr_t(&h),flags,{}});}
} services;
void MSABI Critical(void* p,uint32_t spin,const char* name,bool tracked) {services.CriticalSection(p,spin,name,tracked);}
uint32_t MSABI ThreadId() {return services.ThreadId();}
void MSABI Lock(void* p) {services.Lock(p);}
void MSABI Unlock(void* p) {services.Unlock(p);}
void MSABI DeleteCritical(void* p) {services.DeleteCriticalSection(p);}
void MSABI Failure(Heap* h,uint32_t flags) {services.Failure(*h,flags);}
void SameHeap(const Heap& expected,const Heap& got,uint64_t& checks) {
    auto copy=expected;
    const auto* nativeType=Read<const uint8_t*>(copy.b);
    const auto* runtimeType=Read<const uint8_t*>(got.b);
    if(nativeType||runtimeType) {
        Require(nativeType&&runtimeType&&std::memcmp(nativeType,runtimeType,0x80)==0,"installed backend table differs");++checks;
        Write(copy.b,runtimeType); // Only the owned metadata table address changes.
    }
    Require(std::memcmp(copy.b,got.b,sizeof copy.b)==0,"whole heap state differs");++checks;
}
}
int main() {
    const std::string home=std::getenv("HOME");
    msm2::assets::InstalledImage source(home+"/Games/MSM2");
    const auto pageBytes=source.bytes(0x837c948,8),largeBytes=source.bytes(0x837c938,8);
    Diagnostics diagnostics;tse::Msm2Memory memory(Read<uint64_t>(pageBytes.data()),Read<uint64_t>(largeBytes.data()),diagnostics);
    uint32_t limitedMode=Read<uint32_t>(source.bytes(0xa019448,4).data());uint8_t failed=source.bytes(0xc1b1290,1)[0];
    tse::Msm2Heap runtime(source,limitedMode,failed,memory,services);
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
    exe.patch_jump(0x3083310,reinterpret_cast<void*>(&Critical));
    exe.patch_jump(0x30836f0,reinterpret_cast<void*>(&ThreadId));
    exe.patch_jump(0x312c060,reinterpret_cast<void*>(&Failure));
    unsigned imports=0;
    for(const auto& [name,slot]:exe.iat) {
        if(slot==exe.base+0x529a6c8) {exe.set_import(name,reinterpret_cast<void*>(&Lock));++imports;}
        if(slot==exe.base+0x529a6c0) {exe.set_import(name,reinterpret_cast<void*>(&Unlock));++imports;}
        if(slot==exe.base+0x529a6a0) {exe.set_import(name,reinterpret_cast<void*>(&DeleteCritical));++imports;}
    }
    Require(imports==3,"missing native critical-section imports");
    const auto construct=reinterpret_cast<Heap*(MSABI*)(Heap*)>(exe.at(0x312bc80));
    const auto destroy=reinterpret_cast<void(MSABI*)(Heap*)>(exe.at(0x312c1b0));
    const auto initialize=reinterpret_cast<bool(MSABI*)(Heap*,void*,uint64_t,const char*,uint32_t,uint64_t,void*,int32_t)>(exe.at(0x312cc30));
    const auto allocate=reinterpret_cast<void*(MSABI*)(Heap*,uint64_t,const char*,uint64_t)>(exe.at(0x312bd60));
    const auto reallocate=reinterpret_cast<void*(MSABI*)(Heap*,uint64_t,const char*,uint64_t,void*)>(exe.at(0x312d1a0));
    const auto release=reinterpret_cast<void(MSABI*)(Heap*,void*)>(exe.at(0x312c2f0));
    const auto size=reinterpret_cast<uint64_t(MSABI*)(Heap*,void*)>(exe.at(0x312c640));
    const auto contains=reinterpret_cast<bool(MSABI*)(Heap*,void*)>(exe.at(0x312ce60));
    const auto snapshot=reinterpret_cast<void(MSABI*)(Heap*,void*)>(exe.at(0x3131320));
    alignas(16) std::array<uint8_t,0x10000> arena;
    // Actual31543f0 static SettingsHeap input, not a selected dynamic budget.
    const auto initialArena=source.bytes(0xc1b3d60,arena.size());
    Heap heap;uint64_t checks=0,allocations=0,failures=0,reallocations=0,reallocationFailures=0;
    const auto state=runtime.heapState();auto allocationState=runtime.allocationState();
    Require(runtime.limitedMode()==exe.ref<uint32_t>(0xa019448)&&allocationState.failed==exe.ref<uint8_t>(0xc1b1290),"installed initial heap globals differ");checks+=2;
    Require(std::strcmp(allocationState.unknownName,reinterpret_cast<const char*>(exe.at(0x837c6d0)))==0,"installed failure text differs");++checks;
    for(unsigned trial=0;trial<32;++trial) {
        std::memset(heap.b,0x53+trial,sizeof heap.b);Heap saved=heap;
        construct(&heap);Heap expected=heap;heap=saved;runtime.construct(heap);SameHeap(expected,heap,checks);
        std::memcpy(arena.data(),initialArena.data(),arena.size());saved=heap;
        const uint32_t flags=trial%2?0x2040:0; // First tuple and native thread-id branch.
        services.events.clear();Require(initialize(&heap,arena.data(),arena.size(),"Settings Heap",flags,8,nullptr,1),"original SettingsHeap initialization failed");
        expected=heap;const auto arenaExpected=arena;const auto eventsExpected=services.events;
        if(flags&0x40)services.sync.destroy(heap.b+8);
        heap=saved;std::memcpy(arena.data(),initialArena.data(),arena.size());services.events.clear();
        Require(InitializeHeap(heap,arena.data(),arena.size(),"Settings Heap",flags,8,nullptr,1,state,runtime),"runtime SettingsHeap initialization failed");checks+=2;
        SameHeap(expected,heap,checks);Require(arena==arenaExpected&&services.events==eventsExpected,"original SettingsHeap memory/order differs");checks+=2;
        std::vector<void*> live;
        for(unsigned step=0;step<64;++step) {
            saved=heap;const auto arenaSaved=arena;const auto failedSaved=allocationState.failed;
            exe.ref<uint8_t>(0xc1b1290)=failedSaved;services.events.clear();
            const bool free=step>40||step%3==2;
            void* pointer=nullptr;const uint64_t bytes=step==40?arena.size():1+(trial*53+step*113)%768;
            const uint64_t alignment=uint64_t(1)<<(3+step%4);
            if(free) {if(!live.empty())pointer=live.back();release(&heap,pointer);}
            else pointer=allocate(&heap,bytes,"Actor settings allocation",alignment);
            expected=heap;const auto bytesExpected=arena;const auto orderExpected=services.events;
            const auto failureExpected=exe.ref<uint8_t>(0xc1b1290);
            heap=saved;arena=arenaSaved;allocationState.failed=failedSaved;services.events.clear();
            if(free)FreeHeap(heap,pointer,runtime);
            else {Require(AllocateHeap(heap,bytes,"Actor settings allocation",alignment,allocationState,runtime)==pointer,"runtime allocation offset differs");++checks;}
            SameHeap(expected,heap,checks);Require(arena==bytesExpected&&services.events==orderExpected&&allocationState.failed==failureExpected,"whole allocation memory/order/failure differs");checks+=3;
            if(free) {if(pointer)live.pop_back();}
            else if(pointer) {live.push_back(pointer);++allocations;}
            else ++failures;
            if(pointer&&!free) {
                Require(size(&heap,pointer)==HeapAllocationSize(heap,pointer,runtime),"runtime allocation size differs");++checks;
                Require(contains(&heap,pointer)==HeapContains(heap,pointer,runtime),"runtime allocation membership differs");++checks;
            }
        }
        Require(live.empty(),"retained allocation cleanup missing");
        std::array<uint8_t,72> nativeSnapshot,portSnapshot;nativeSnapshot.fill(0x67);portSnapshot=nativeSnapshot;
        snapshot(&heap,nativeSnapshot.data());runtime.Snapshot(Read<void*>(Read<const uint8_t*>(heap.b)+0x58),heap,portSnapshot);
        Require(nativeSnapshot==portSnapshot,"runtime partial snapshot differs");++checks;
        Require(Read<void*>(Read<const uint8_t*>(heap.b)+0x28)==nullptr,"mode1 reallocation callback is not NULL");++checks;
        void* previous=nullptr;
        // Actual30c1450 Limits reserve arguments, including alignment0; retain old proof inputs above.
        for(const uint64_t bytes:std::array<uint64_t,7>{128,512,48,4096,arena.size(),16,0}) {
            if(previous)std::memset(previous,0x30+trial,HeapAllocationSize(heap,previous,runtime));
            saved=heap;const auto arenaSaved=arena;const auto failedSaved=allocationState.failed;
            exe.ref<uint8_t>(0xc1b1290)=failedSaved;services.events.clear();
            void* expectedPointer=reallocate(&heap,bytes,"Dynamic Array Struct Reserve",0,previous);
            expected=heap;const auto arenaExpected=arena;const auto eventsExpected=services.events;
            const auto failureExpected=exe.ref<uint8_t>(0xc1b1290);
            heap=saved;arena=arenaSaved;allocationState.failed=failedSaved;services.events.clear();
            Require(ReallocateHeap(heap,bytes,"Dynamic Array Struct Reserve",0,previous,allocationState,runtime)==expectedPointer,"runtime reallocation offset differs");++checks;
            SameHeap(expected,heap,checks);
            Require(arena==arenaExpected&&services.events==eventsExpected&&allocationState.failed==failureExpected,"whole reallocation payload/state/order/failure differs");checks+=3;
            if(bytes&&!expectedPointer)++reallocationFailures;
            if(!bytes||expectedPointer)previous=expectedPointer;
            ++reallocations;
        }
        Require(!previous,"reallocation zero-size cleanup missing");
        saved=heap;const auto arenaSaved=arena;services.events.clear();
        destroy(&heap);expected=heap;const auto arenaDestroyed=arena;const auto destructionOrder=services.events;
        heap=saved;arena=arenaSaved;services.events.clear();
        if(flags&0x40)Require(!services.sync.initialize(heap.b+8,0x50),"runtime section restore failed");
        runtime.destroy(heap);SameHeap(expected,heap,checks);
        const Heap clear{};
        Require(arena==arenaDestroyed&&services.events==destructionOrder&&std::memcmp(heap.b,clear.b,sizeof heap.b)==0,"original parent heap teardown differs");checks+=3;
        heap=saved;arena=arenaSaved; // Retain the earlier backend-only destruction check.
        if(flags&0x40)Require(!services.sync.initialize(heap.b+8,0x50),"backend check section restore failed");
        runtime.destroyBackend(heap); // Static backing is borrowed and remains valid.
        if(flags&0x40)services.sync.destroy(heap.b+8);
    }
    bool rejected=false;try {runtime.Budget("DynamicHeap");}catch(const std::logic_error&) {rejected=true;}
    Require(rejected,"unbound configured budget returned a default");++checks;
    //Mode4's3131530 is now checked. Probe actual unported mode2 table+48 instead.
    void* unportedReserve=Read<void*>(runtime.heapState().types[2]+0x48);
    Require(unportedReserve,"installed mode2 reserve callback missing");
    rejected=false;try {runtime.Reserve(unportedReserve,nullptr);}catch(const std::logic_error&) {rejected=true;}
    Require(rejected,"unported backend reserve returned a default");++checks;
    rejected=false;try {runtime.BackendReallocate(reinterpret_cast<void*>(source.imageBase()+0x3131500),heap,nullptr,32,"Dynamic Array Struct Reserve",0);}catch(const std::logic_error&) {rejected=true;}
    Require(rejected,"unported backend reallocation returned a default");++checks;
    runtime.setBudgetProvider([](const char* name){Require(std::strcmp(name,"DDLHeap")==0,"budget name changed");return uint64_t(123456);});
    Require(runtime.Budget("DDLHeap")==123456,"bound budget provider was not consumed");++checks;
    Require(allocations&&failures&&reallocationFailures==32,"allocation/reallocation/failure coverage missing");
    std::printf("runtime SettingsHeap:32 original constructor/init/parent teardown +2048 allocation/free +%llu native reallocation operations/%llu whole-state/order/payload checks0; %llu allocations/%llu failures/%llu retained-old reallocation failures; actual platform locks/thread; diagnostic service controlled; no Game claim\n",(unsigned long long)reallocations,(unsigned long long)checks,(unsigned long long)allocations,(unsigned long long)failures,(unsigned long long)reallocationFailures);
}
