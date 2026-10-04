// Original2960ce0 with original3094630/30954b0/312b720 and installed UCRT memset.
// Only the mandatory allocator is controlled; the complete records/backing/header are compared.
#include "msm2/actor.h"
#include "msm2/settings.h"
#include "pe.h"
#include <array>
#include <bit>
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
alignas(16) std::array<uint8_t,0x180> manager,savedManager,expectedManager;
std::vector<uint8_t> memory,savedMemory,expectedMemory,records,savedRecords,expectedRecords;
std::vector<uint8_t> events,expectedEvents;
uint64_t randomState=0x4163746f724d6772;
bool reject,mutate;
uint64_t allocationBytes;
unsigned allocationCalls;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
template<class T> void Log(T v) {const auto* b=reinterpret_cast<const uint8_t*>(&v);events.insert(events.end(),b,b+sizeof v);}
unsigned failureAt;
size_t used;
uint8_t* fallback;
bool permanentStorage,commitRejected;unsigned compositionCase;
msm2::settings::LinearHeap* permanentHeap;
msm2::settings::LinearHeapState* permanentState;
alignas(16) std::array<uint8_t,2048> permanentLog,savedPermanentLog,expectedPermanentLog;
bool SamePermanentLog() {
    auto actual=permanentLog,expected=expectedPermanentLog;
    // The two authored purpose strings live in PE .rdata versus C++ literals; compare their bytes, retaining every other log word.
    for(size_t offset=128;offset<128+2*24;offset+=24) {
        const auto* a=Read<const char*>(actual.data()+offset);const auto* e=Read<const char*>(expected.data()+offset);
        if(bool(a)!=bool(e) || (a && std::strcmp(a,e)))return false;
        Write<uint64_t>(actual.data()+offset,0);Write<uint64_t>(expected.data()+offset,0);
    }
    return actual==expected;
}
struct Env final : ActorAssetManagerServices,msm2::settings::LinearHeapEnv {
    [[noreturn]] void DivisionFault() override {std::abort();}
    void* Allocate(uint64_t bytes,uint32_t alignment,const char* purpose) {
        ++allocationCalls;allocationBytes=bytes;Log(bytes);Log(alignment);
        do{events.push_back(*purpose);}while(*purpose++);
        // Actual callbacks may change the registered class and fields before native publication.
        if(mutate) {
            manager[0x7a]^=0x35;Write<uint64_t>(manager.data()+0x40,0x12345678);Write<uint64_t>(manager.data()+0x48,0x87654321);
            Write<uint32_t>(manager.data()+0x13c,7+allocationCalls*3);
        }
        const uintptr_t base=uintptr_t(memory.data());
        const uint32_t a=alignment?alignment:1;
        const uintptr_t aligned=(base+used+a-1)&~uintptr_t(a-1);
        const size_t offset=aligned-base;
        if(reject || allocationCalls==failureAt || offset>memory.size() || bytes>memory.size()-offset)return nullptr;
        used=offset+bytes;
        return reinterpret_cast<void*>(aligned);
    }
    void* AllocateAssetStorage(uint64_t bytes,uint32_t alignment,const char* purpose) override {
        if(permanentStorage)return msm2::settings::AllocateLinearHeap(*permanentHeap,bytes,alignment,purpose,*permanentState,*this);
        return Allocate(bytes,alignment,purpose);
    }
    void* AllocateReplacement(uint64_t bytes,const char* purpose,uint32_t alignment) override {return Allocate(bytes,alignment,purpose);}
    void DeleteName(void* allocation) override {
        Log(uint64_t(allocation));Log(uint32_t(0xde1e7e));
        if(mutate) {fallback[3]^=0x80;Write<uint32_t>(manager.data()+0x13c,37);}
    }
    bool Commit(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name) override {
        Log(uint32_t(0xc01117));Log(uintptr_t(address));Log(pageSize);Log(pages);Log(flags);Log(uintptr_t(name));
        if(mutate) {
            Write<uint32_t>(permanentHeap->b+0x18,compositionCase%128);
            Write<uint32_t>(permanentHeap->b+0x1c,compositionCase%64);
            Write(permanentHeap->b+8,memory.data()+16);
            Write(permanentHeap->b+0x28,permanentLog.data()+128);
            manager[0x7a]^=0x35;
        }
        return !commitRejected;
    }
    void AllocationFailure(void* callback,msm2::settings::LinearHeap& heap,const char* name,uint64_t bytes) override {
        Log(uint32_t(0xfa11));Log(uintptr_t(callback));Log(uintptr_t(&heap));Log(bytes);
        do{events.push_back(*name);}while(*name++);
        if(mutate)heap.b[0x25]^=0x13;
    }
    void LogExhausted(const char* name) override {Log(uint32_t(0xe4a057));Log(uintptr_t(name));}
} env;
void* MSABI Allocate(uint64_t bytes,uint32_t alignment,const char* purpose) {return env.AllocateAssetStorage(bytes,alignment,purpose);}
void* MSABI Replacement(uint64_t bytes,const char* purpose,uint32_t alignment) {return env.AllocateReplacement(bytes,purpose,alignment);}
void MSABI DeleteName(void* allocation) {env.DeleteName(allocation);}
bool MSABI Commit(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name) {return env.Commit(address,pageSize,pages,flags,name);}
void MSABI StorageFailure(msm2::settings::LinearHeap* heap,const char* name,uint64_t bytes) {
    env.AllocationFailure(reinterpret_cast<void*>(&StorageFailure),*heap,name,bytes);
}
void MSABI StorageExhausted(const char*,const char* name) {env.LogExhausted(name);}
}

int main() {
    const std::string home=std::getenv("HOME");
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    std::array<uint8_t,12> originalAllocator;std::memcpy(originalAllocator.data(),exe.at(0x2af4460),originalAllocator.size());
    exe.patch_jump(0x2af4460,reinterpret_cast<void*>(&Allocate));
    exe.patch_jump(0x2af3e10,reinterpret_cast<void*>(&Replacement));
    exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&DeleteName));
    const auto original=reinterpret_cast<bool(MSABI*)(void*,void*,uint64_t,int32_t,uint16_t)>(exe.at(0x2960ce0));
    constexpr int32_t capacities[]{0,1,7,8,63,64,65,127,128,4095,4096,4097,262143,262144,262145,-1,INT32_MIN,INT32_MAX};
    constexpr uint64_t strides[]{0,1,3,4,16,0x90,0xc0};
    uint64_t checks=0,failures=0,successes=0,mutations=0,jobCases=0,large=0,overlap=0;
    for(unsigned c=0;c<30000;++c) {
        const int32_t capacity=c<std::size(capacities)?capacities[c]:int32_t(Random()%96);
        const uint64_t stride=strides[c%std::size(strides)];
        // Large capacities are boundary inputs, not a chosen runtime pool configuration.
        const bool largeCase=capacity>1000 && capacity<300000;
        memory.resize(largeCase?size_t(capacity)*320+4096:65536);
        records.resize(capacity>0 && capacity<300000?size_t(capacity)*stride+32:32);
        Dirty(manager.data(),manager.size());Dirty(memory.data(),memory.size());Dirty(records.data(),records.size());
        const uint16_t flags=c<4?uint16_t(c<<6):uint16_t(Random());
        reject=!largeCase && c%7==0;mutate=c%3==0;
        savedManager=manager;savedMemory=memory;savedRecords=records;events.clear();allocationCalls=0;allocationBytes=0;used=0;
        const bool expectedResult=original(manager.data(),records.data()+8,stride,capacity,flags);
        expectedManager=manager;expectedMemory=memory;expectedRecords=records;expectedEvents=events;
        const uint64_t expectedBytes=allocationBytes;const unsigned expectedCalls=allocationCalls;
        manager=savedManager;memory=savedMemory;records=savedRecords;events.clear();allocationCalls=0;allocationBytes=0;used=0;
        const bool result=InitializeAssetStorage(manager.data(),records.data()+8,stride,capacity,flags,env);
        checks+=6;
        if(result!=expectedResult || manager!=expectedManager || memory!=expectedMemory || records!=expectedRecords ||
           events!=expectedEvents || allocationBytes!=expectedBytes || allocationCalls!=expectedCalls) {
            std::printf("FAIL manager storage case%u capacity%d stride%llu flags%x result%d/%d header%d backing%d records%d events%d bytes%llu/%llu calls%u/%u\n",
                c,capacity,(unsigned long long)stride,flags,result,expectedResult,manager!=expectedManager,memory!=expectedMemory,records!=expectedRecords,
                events!=expectedEvents,(unsigned long long)allocationBytes,(unsigned long long)expectedBytes,allocationCalls,expectedCalls);
            for(size_t i=0;i<manager.size();++i)if(manager[i]!=expectedManager[i])std::printf("header+%zx:%02x/%02x\n",i,manager[i],expectedManager[i]);
            return 1;
        }
        failures+=!result;successes+=result;mutations+=mutate;jobCases+=result && (flags&0x80);large+=largeCase;overlap+=result && stride<3;
    }
    if(!failures || !successes || !mutations || !jobCases || !large || !overlap)return 1;
    std::printf("AssetManager storage original:30000 roots/%llu whole-state/result/order checks0;success%llu rejected%llu callbacks%llu jobs%llu large%llu overlapping-stride%llu\n",
        (unsigned long long)checks,(unsigned long long)successes,(unsigned long long)failures,(unsigned long long)mutations,
        (unsigned long long)jobCases,(unsigned long long)large,(unsigned long long)overlap);
    const auto initialize=reinterpret_cast<bool(MSABI*)(void*,int32_t)>(exe.at(0x28a7220));
    fallback=exe.at(0xba9c820);
    const ActorAssetConstants constants{reinterpret_cast<const char*>(exe.at(0x5d20f50)),exe.at(0xbae5410)};
    std::array<uint8_t,0x90> savedFallback,expectedFallback;
    uint64_t initChecks=0,initSuccess=0,initFailure=0,partial=0,nameReleases=0;
    memory.resize(65536);
    for(unsigned c=0;c<20000;++c) {
        const int32_t capacity=c<4?capacities[c]:c%31==0?-1:int32_t(Random()%96);
        Dirty(manager.data(),manager.size());Dirty(memory.data(),memory.size());Dirty(fallback,0x90);
        savedManager=manager;savedMemory=memory;std::memcpy(savedFallback.data(),fallback,0x90);
        reject=false;failureAt=c%7;mutate=c%3==0;events.clear();allocationCalls=0;allocationBytes=0;used=0;
        const bool expectedResult=initialize(manager.data(),capacity);
        expectedManager=manager;expectedMemory=memory;expectedEvents=events;std::memcpy(expectedFallback.data(),fallback,0x90);
        const size_t expectedUsed=used;const uint64_t expectedBytes=allocationBytes;const unsigned expectedCalls=allocationCalls;
        manager=savedManager;memory=savedMemory;std::memcpy(fallback,savedFallback.data(),0x90);
        events.clear();allocationCalls=0;allocationBytes=0;used=0;
        const bool result=InitializeActorAssetManager(manager.data(),capacity,fallback,constants,env);
        initChecks+=7;
        if(result!=expectedResult || manager!=expectedManager || memory!=expectedMemory || events!=expectedEvents ||
           used!=expectedUsed || allocationCalls!=expectedCalls || allocationBytes!=expectedBytes || std::memcmp(fallback,expectedFallback.data(),0x90)) {
            std::printf("FAIL Actor manager init%u capacity%d failAt%u result%d/%d header%d memory%d events%d default%d calls%u/%u\n",
                c,capacity,failureAt,result,expectedResult,manager!=expectedManager,memory!=expectedMemory,events!=expectedEvents,
                std::memcmp(fallback,expectedFallback.data(),0x90)!=0,allocationCalls,expectedCalls);return 1;
        }
        initSuccess+=result;initFailure+=!result;partial+=result && failureAt && failureAt<4;nameReleases+=(savedFallback[3]&2)!=0;
    }
    if(!initSuccess||!initFailure||!partial||!nameReleases)return 1;
    std::printf("ActorAssetManager original:20000 whole constructors/%llu state/order checks0;success%llu rejected%llu retained-null-replacements%llu owned-default-names%llu\n",
        (unsigned long long)initChecks,(unsigned long long)initSuccess,(unsigned long long)initFailure,(unsigned long long)partial,(unsigned long long)nameReleases);
    // New composition retains all50000 prior cases and their RNG; only platform commit/log/failure remain controlled below original permanent allocator.
    std::memcpy(exe.at(0x2af4460),originalAllocator.data(),originalAllocator.size());
    exe.patch_jump(0x3133f50,reinterpret_cast<void*>(&Commit));exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&StorageExhausted));
    permanentHeap=reinterpret_cast<msm2::settings::LinearHeap*>(exe.at(0x9f162e0));
    exe.ref<uint64_t>(0x837c948)=4096;exe.ref<uint64_t>(0x837c938)=65536;
    msm2::settings::LinearHeapState linearState{exe.ref<uint64_t>(0x837c948),exe.ref<uint64_t>(0x837c938),
        reinterpret_cast<const char*>(exe.at(0x5d29e38))};permanentState=&linearState;permanentStorage=true;
    uint64_t composeChecks=0,composeSuccess=0,composeFailure=0,commitCases=0;
    for(compositionCase=0;compositionCase<20000;++compositionCase) {
        const int32_t capacity=compositionCase%31==0?-1:int32_t(Random()%64);
        Dirty(manager.data(),manager.size());Dirty(memory.data(),memory.size());Dirty(fallback,0x90);
        Dirty(permanentHeap->b,sizeof permanentHeap->b);permanentLog.fill(0);
        Write(permanentHeap->b,"Actor permanent heap");Write(permanentHeap->b+8,memory.data());
        Write<uint32_t>(permanentHeap->b+0x10,256+uint32_t(Random()%16000));
        Write<uint32_t>(permanentHeap->b+0x14,512);Write<uint32_t>(permanentHeap->b+0x18,0);
        Write<uint32_t>(permanentHeap->b+0x1c,uint32_t(Random()%128));Write<uint32_t>(permanentHeap->b+0x20,8);
        permanentHeap->b[0x24]=uint8_t(compositionCase%4);
        Write(permanentHeap->b+0x28,permanentLog.data()+128);Write<uint32_t>(permanentHeap->b+0x30,0);
        Write<uint32_t>(permanentHeap->b+0x34,64);Write(permanentHeap->b+0x40,reinterpret_cast<void*>(&StorageFailure));
        const msm2::settings::LinearHeap savedHeap=*permanentHeap;
        savedManager=manager;savedMemory=memory;savedPermanentLog=permanentLog;std::memcpy(savedFallback.data(),fallback,0x90);
        reject=false;failureAt=compositionCase%7;mutate=compositionCase%3==0;commitRejected=compositionCase%5==0;
        events.clear();allocationCalls=0;allocationBytes=0;used=49152;
        const bool expectedResult=initialize(manager.data(),capacity);
        const msm2::settings::LinearHeap expectedHeap=*permanentHeap;expectedPermanentLog=permanentLog;
        expectedManager=manager;expectedMemory=memory;expectedEvents=events;std::memcpy(expectedFallback.data(),fallback,0x90);
        const size_t expectedUsed=used;const uint64_t expectedBytes=allocationBytes;const unsigned expectedCalls=allocationCalls;
        *permanentHeap=savedHeap;permanentLog=savedPermanentLog;manager=savedManager;memory=savedMemory;
        std::memcpy(fallback,savedFallback.data(),0x90);events.clear();allocationCalls=0;allocationBytes=0;used=49152;
        const bool result=InitializeActorAssetManager(manager.data(),capacity,fallback,constants,env);
        composeChecks+=9;
        if(result!=expectedResult || manager!=expectedManager || memory!=expectedMemory || events!=expectedEvents ||
           used!=expectedUsed || allocationCalls!=expectedCalls || allocationBytes!=expectedBytes ||
           std::memcmp(fallback,expectedFallback.data(),0x90) || !SamePermanentLog() ||
           std::memcmp(permanentHeap->b,expectedHeap.b,sizeof permanentHeap->b)) {
            std::printf("FAIL permanent manager case%u capacity%d result%d/%d header%d memory%d events%d default%d heap%d log%d\n",
                compositionCase,capacity,result,expectedResult,manager!=expectedManager,memory!=expectedMemory,events!=expectedEvents,
                std::memcmp(fallback,expectedFallback.data(),0x90)!=0,std::memcmp(permanentHeap->b,expectedHeap.b,sizeof permanentHeap->b)!=0,
                !SamePermanentLog());return 1;
        }
        composeSuccess+=result;composeFailure+=!result;commitCases+=bool(savedHeap.b[0x24]&1) && capacity>=0;
    }
    if(!composeSuccess || !composeFailure || !commitCases)return 1;
    std::printf("Actor manager original→permanent allocator:20000 whole constructors/%llu state/order/log checks0;success%llu rejected%llu commit-enabled%llu; prior50000 inputs unchanged\n",
        (unsigned long long)composeChecks,(unsigned long long)composeSuccess,(unsigned long long)composeFailure,(unsigned long long)commitCases);
}
