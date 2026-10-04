// Original3131670/3131a10 and permanent wrapper2af4460 stay intact; platform commit/failure/log are required services.
#include "msm2/settings.h"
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

using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t randomState=0x4c696e6561724865;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
sigjmp_buf nativeFault;
void Division(int) {siglongjmp(nativeFault,1);}
struct Fault {};
LinearHeap* heap;uint64_t* smallPage;uint64_t* largePage;const char* diagnostic;
alignas(16) std::array<uint8_t,4096> logMemory,savedLog,expectedLog;
alignas(16) std::array<uint8_t,8192> memory;
const char* names[]{"Permanent Actor storage","Allocation purpose","Changed heap name"};
unsigned trial;bool mutate,lifecycle;uint64_t commitCalls,failedCalls,exhaustedCalls,reserveCalls,decommitCalls,releaseCalls;
PageMemoryEnv* platformPages;
std::vector<uint64_t> events,expectedEvents;
void Mutate() {
    if(!mutate)return;
    Write(heap->b,names[2]);Write(heap->b+8,memory.data()+((trial&1)?16:0));
    Write<uint32_t>(heap->b+0x18,trial%256);Write<uint32_t>(heap->b+0x1c,trial%64);
    Write(heap->b+0x28,logMemory.data()+((trial&1)?192:96));
    Write<int32_t>(heap->b+0x30,int32_t(trial%8)-2);Write<int32_t>(heap->b+0x34,int32_t(trial%10)-3);
    heap->b[0x24]^=3;*smallPage=1+trial%64;*largePage=64+trial%4096;
    if(lifecycle && trial%17==0)*smallPage=*largePage=0;
}
struct Env final : LinearHeapBackingEnv {
    [[noreturn]] void DivisionFault() override {throw Fault{};}
    bool Commit(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name) override {
        if(platformPages)return CommitMemoryPages(address,pageSize,pages,flags,*platformPages);
        events.insert(events.end(),{0,uintptr_t(address),pageSize,pages,flags,uintptr_t(name)});++commitCalls;
        Mutate();return trial%7!=0;
    }
    void AllocationFailure(void* callback,LinearHeap& actual,const char* name,uint64_t bytes) override {
        events.insert(events.end(),{1,uintptr_t(callback),uintptr_t(&actual),uintptr_t(name),bytes});++failedCalls;Mutate();
    }
    void LogExhausted(const char* name) override {
        events.insert(events.end(),{2,uintptr_t(diagnostic),uintptr_t(name)});++exhaustedCalls;Mutate();
    }
    void* Reserve(uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name) override {
        if(platformPages)return ReserveMemoryPages(pageSize,pages,flags,name,*platformPages);
        events.insert(events.end(),{3,pageSize,pages,flags,uintptr_t(name)});++reserveCalls;
        Mutate();return trial%11==0?nullptr:memory.data()+((trial&1)?16:0);
    }
    bool Decommit(void* address,uint64_t pageSize,uint64_t pages,const char* name) override {
        if(platformPages)return DecommitMemoryPages(address,pageSize,pages,*platformPages);
        events.insert(events.end(),{4,uintptr_t(address),pageSize,pages});for(const char* p=name;;++p){events.push_back(uint8_t(*p));if(!*p)break;}
        ++decommitCalls;Mutate();return trial%7!=0;
    }
    void Release(void* address,uint64_t pageSize,const char* name) override {
        if(platformPages) {ReleaseMemoryPages(address,*platformPages);return;}
        events.insert(events.end(),{5,uintptr_t(address),pageSize});for(const char* p=name;;++p){events.push_back(uint8_t(*p));if(!*p)break;}
        ++releaseCalls;Mutate();
    }
} env;
bool MSABI Commit(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name) {
    return env.Commit(address,pageSize,pages,flags,name);
}
void MSABI Failure(LinearHeap* actual,const char* name,uint64_t bytes) {
    env.AllocationFailure(reinterpret_cast<void*>(&Failure),*actual,name,bytes);
}
void MSABI Exhausted(const char* format,const char* name) {
    if(format!=diagnostic)std::abort();env.LogExhausted(name);
}
void* MSABI Reserve(uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name) {return env.Reserve(pageSize,pages,flags,name);}
bool MSABI Decommit(void* address,uint64_t pageSize,uint64_t pages,const char* name) {return env.Decommit(address,pageSize,pages,name);}
void MSABI Release(void* address,uint64_t pageSize,const char* name) {env.Release(address,pageSize,name);}
uint32_t pageError;std::array<char,64> pageName;uint64_t pageActions;
struct PageCall {
    unsigned kind;void* address;uint64_t bytes;uint32_t type,protection,error;std::string name;
    bool operator==(const PageCall&) const=default;
};
std::vector<PageCall> pageCalls;
struct Pages final : PageMemoryEnv {
    void* AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) override {
        pageCalls.push_back({0,address,bytes,type,protection,0,""});++pageActions;
        pageError^=trial*13+7;if(trial%3==0)pageName[0]^=8;
        switch((trial/4)%4) {case 0:return nullptr;case 1:return address;case 2:return memory.data()+128;default:return reinterpret_cast<void*>(uintptr_t(address)+16);}
    }
    int32_t FreeVirtual(void* address,uint64_t bytes,uint32_t type) override {
        pageCalls.push_back({1,address,bytes,type,0,0,""});++pageActions;pageError^=trial*7+13;
        constexpr int32_t results[]{0,1,-1,INT32_MIN,0x1234};return results[(trial/4)%std::size(results)];
    }
    uint32_t LastError() override {pageCalls.push_back({2,nullptr,0,0,0,pageError,""});++pageActions;return pageError;}
    void ReserveFailure(uint32_t bytes,const char* name,uint32_t error) override {pageCalls.push_back({3,nullptr,bytes,0,0,error,name});++pageActions;pageName[1]^=4;}
    void DecommitFailure(void* address,uint32_t bytes,uint32_t error) override {pageCalls.push_back({4,address,bytes,0,0,error,""});++pageActions;}
    void ReleaseFailure(void* address,uint32_t error) override {pageCalls.push_back({5,address,0,0,0,error,""});++pageActions;}
} pagesEnv;
void* MSABI VirtualAllocate(void* address,uint64_t bytes,uint32_t type,uint32_t protection) {return pagesEnv.AllocateVirtual(address,bytes,type,protection);}
int32_t MSABI VirtualRelease(void* address,uint64_t bytes,uint32_t type) {return pagesEnv.FreeVirtual(address,bytes,type);}
uint32_t MSABI LastError() {return pagesEnv.LastError();}
uint64_t pageImageBase;
void MSABI PageFailure(const char* format,uint64_t first,uint64_t second,uint64_t third) {
    const uintptr_t rva=uintptr_t(format)-pageImageBase;
    if(rva==0x837c950)pagesEnv.ReserveFailure(uint32_t(first),reinterpret_cast<const char*>(second),uint32_t(third));
    else if(rva==0x837c9d8)pagesEnv.DecommitFailure(reinterpret_cast<void*>(first),uint32_t(second),uint32_t(third));
    else if(rva==0x837c998)pagesEnv.ReleaseFailure(reinterpret_cast<void*>(first),uint32_t(second));
    else std::abort();
}
}

int main() {
    struct sigaction handler{};handler.sa_handler=Division;sigemptyset(&handler.sa_mask);
    if(sigaction(SIGFPE,&handler,nullptr))return 1;
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    constexpr uint32_t platformRoots[]{0x31341e0,0x3133f50,0x3134020,0x3134190};
    std::array<std::array<uint8_t,12>,4> originalPlatform;
    for(unsigned i=0;i<std::size(platformRoots);++i)std::memcpy(originalPlatform[i].data(),exe.at(platformRoots[i]),12);
    exe.patch_jump(0x3133f50,reinterpret_cast<void*>(&Commit));exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Exhausted));
    const auto allocate=reinterpret_cast<void*(MSABI*)(LinearHeap*,uint64_t,uint64_t,const char*)>(exe.at(0x3131670));
    const auto commit=reinterpret_cast<bool(MSABI*)(LinearHeap*,uint64_t)>(exe.at(0x3131a10));
    const auto permanent=reinterpret_cast<void*(MSABI*)(uint64_t,uint32_t,const char*)>(exe.at(0x2af4460));
    heap=reinterpret_cast<LinearHeap*>(exe.at(0x9f162e0));smallPage=&exe.ref<uint64_t>(0x837c948);largePage=&exe.ref<uint64_t>(0x837c938);
    diagnostic=reinterpret_cast<const char*>(exe.at(0x837c7a8));
    const LinearHeapState state{*smallPage,*largePage,reinterpret_cast<const char*>(exe.at(0x5d29e38))};
    constexpr uint64_t alignments[]{0,1,2,3,7,8,16,64,0x100000001,0x7fffffffffffffff,0x8000000000000000,UINT64_MAX};
    constexpr uint64_t pageSizes[]{0,1,3,16,4096,65536,0x7fffffffffffffff,0x8000000000000000,UINT64_MAX};
    uint64_t checks=0,operations=0,faults=0,success=0,rejected=0,negativeIndex=0,chains=0;
    for(trial=0;trial<120000;++trial) {
        Dirty(heap->b,sizeof heap->b);Dirty(logMemory.data(),logMemory.size());
        Write(heap->b,names[0]);Write(heap->b+8,memory.data());
        Write<uint32_t>(heap->b+0x10,trial%19==0?uint32_t(Random()):uint32_t(Random()%4096));
        Write<uint32_t>(heap->b+0x14,uint32_t(Random()%512));Write<uint32_t>(heap->b+0x18,uint32_t(Random()%4096));
        Write<uint32_t>(heap->b+0x1c,uint32_t(Random()%2048));Write<uint32_t>(heap->b+0x20,uint32_t(alignments[trial%9]));
        heap->b[0x24]=uint8_t(trial%4);
        Write(heap->b+0x28,trial%11==0?nullptr:logMemory.data()+96);
        Write<int32_t>(heap->b+0x30,int32_t(trial%11)-3);Write<int32_t>(heap->b+0x34,int32_t(trial%10)-3);
        Write(heap->b+0x40,trial%13==0?nullptr:reinterpret_cast<void*>(&Failure));
        *smallPage=pageSizes[trial%std::size(pageSizes)];*largePage=pageSizes[(trial/9)%std::size(pageSizes)];
        mutate=trial%3==0;
        const unsigned steps=trial%5==0?4:1;chains+=steps>1;
        for(unsigned step=0;step<steps;++step) {
            const unsigned family=(trial+step)%3;
            const uint64_t bytes=trial%23==0?Random():Random()%2048;
            const uint64_t alignment=alignments[(trial+step)%std::size(alignments)];
            const char* name=trial%5==0?nullptr:names[1];
            const LinearHeap saved=*heap;savedLog=logMemory;const uint64_t savedSmall=*smallPage,savedLarge=*largePage;
            negativeIndex+=Read<int32_t>(heap->b+0x30)<0;events.clear();
            volatile uintptr_t expected=0;volatile bool expectedFault=false;
            if(sigsetjmp(nativeFault,1))expectedFault=true;
            else if(family==0)expected=commit(heap,bytes);
            else if(family==1)expected=uintptr_t(allocate(heap,bytes,alignment,name));
            else expected=uintptr_t(permanent(bytes,uint32_t(alignment),name));
            const LinearHeap expectedHeap=*heap;expectedLog=logMemory;expectedEvents=events;
            const uint64_t expectedSmall=*smallPage,expectedLarge=*largePage;
            *heap=saved;logMemory=savedLog;*smallPage=savedSmall;*largePage=savedLarge;events.clear();
            uintptr_t result=0;bool fault=false;
            try {
                if(family==0)result=CommitLinearHeap(*heap,bytes,state,env);
                else result=uintptr_t(AllocateLinearHeap(*heap,bytes,family==1?alignment:uint32_t(alignment),name,state,env));
            } catch(const Fault&) {fault=true;}
            checks+=7;++operations;
            if(result!=expected || fault!=expectedFault || std::memcmp(heap->b,expectedHeap.b,sizeof heap->b) ||
               logMemory!=expectedLog || events!=expectedEvents || *smallPage!=expectedSmall || *largePage!=expectedLarge) {
                std::printf("FAIL linear trial%u step%u family%u bytes%llx align%llx result%llx/%llx fault%d/%d heap%d log%d events%d pages%d\n",
                    trial,step,family,(unsigned long long)bytes,(unsigned long long)alignment,(unsigned long long)result,
                    (unsigned long long)expected,fault,bool(expectedFault),std::memcmp(heap->b,expectedHeap.b,sizeof heap->b)!=0,
                    logMemory!=expectedLog,events!=expectedEvents,*smallPage!=expectedSmall || *largePage!=expectedLarge);
                return 1;
            }
            faults+=fault;success+=!fault && result!=0;rejected+=!fault && !result;
        }
    }
    if(!faults || !success || !rejected || !commitCalls || !failedCalls || !exhaustedCalls || !negativeIndex || !chains)return 1;
    std::printf("Linear permanent heap original:120000 roots/%llu retained operations/%llu whole-state/order/fault checks0;success%llu rejected%llu division%llu commit%llu failure%llu exhausted%llu negative-index%llu chains%llu\n",
        (unsigned long long)operations,(unsigned long long)checks,(unsigned long long)success,(unsigned long long)rejected,
        (unsigned long long)faults,(unsigned long long)(commitCalls/2),(unsigned long long)(failedCalls/2),
        (unsigned long long)(exhaustedCalls/2),(unsigned long long)negativeIndex,(unsigned long long)chains);
    // Append new lifecycle inputs after the unchanged120k allocation roots/RNG; preserve full native parents, including failed-reserve→Destroy.
    exe.patch_jump(0x31341e0,reinterpret_cast<void*>(&Reserve));exe.patch_jump(0x3134020,reinterpret_cast<void*>(&Decommit));
    exe.patch_jump(0x3134190,reinterpret_cast<void*>(&Release));
    const auto initialize=reinterpret_cast<bool(MSABI*)(LinearHeap*,uint64_t,uint64_t,uint64_t,uint64_t,const char*,void*,int32_t,uint8_t)>(exe.at(0x3131ab0));
    const auto destroy=reinterpret_cast<void(MSABI*)(LinearHeap*)>(exe.at(0x3131960));lifecycle=true;
    uint64_t lifeChecks=0,lifeFaults=0,initialized=0,tornDown=0,initialCommit=0,sourceCalls=0;
    for(trial=0;trial<80000;++trial) {
        Dirty(heap->b,sizeof heap->b);Dirty(logMemory.data(),logMemory.size());
        Write(heap->b,names[0]);Write(heap->b+8,trial%11==0?nullptr:memory.data());
        Write<uint32_t>(heap->b+0x18,trial%5==0?0:uint32_t(Random()));heap->b[0x24]=uint8_t(trial%8);
        Write(heap->b+0x28,logMemory.data()+96);Write<int32_t>(heap->b+0x30,0);Write<int32_t>(heap->b+0x34,16);
        Write(heap->b+0x40,reinterpret_cast<void*>(&Failure));
        *smallPage=pageSizes[trial%std::size(pageSizes)];*largePage=pageSizes[(trial/9)%std::size(pageSizes)];mutate=trial%3==0;
        const unsigned family=trial%4;
        const uint64_t reserveBytes=family==3?0x7fc00000:trial%23==0?Random():Random()%8192;
        const uint64_t initialBytes=family==3?0:trial%5==0?0:trial%19==0?Random():Random()%8192;
        const uint64_t quantum=family==3?0:Random();
        const uint64_t alignment=family==3?8:alignments[trial%std::size(alignments)];
        const uint8_t large=family==3?1:uint8_t(trial%7);
        const char* name=family==3?reinterpret_cast<const char*>(exe.at(0x52f5450)):trial%5==0?nullptr:names[1];
        void* log=trial%11==0?nullptr:logMemory.data()+96;const int32_t count=int32_t(trial%10)-3;
        const uint64_t allocationBytes=Random()%2048;
        const LinearHeap saved=*heap;savedLog=logMemory;const uint64_t savedSmall=*smallPage,savedLarge=*largePage;
        events.clear();volatile uintptr_t expected=0,expectedAllocation=0;volatile bool expectedFault=false;
        if(sigsetjmp(nativeFault,1))expectedFault=true;
        else if(family==1)destroy(heap);
        else {
            expected=initialize(heap,reserveBytes,initialBytes,quantum,alignment,name,log,count,large);
            if(family==2) {
                if(expected)expectedAllocation=uintptr_t(allocate(heap,allocationBytes,16,names[1]));
                destroy(heap);
            }
        }
        const LinearHeap expectedHeap=*heap;expectedLog=logMemory;expectedEvents=events;
        const uint64_t expectedSmall=*smallPage,expectedLarge=*largePage;
        *heap=saved;logMemory=savedLog;*smallPage=savedSmall;*largePage=savedLarge;events.clear();
        uintptr_t result=0,allocation=0;bool fault=false;
        try {
            if(family==1)DestroyLinearHeap(*heap,state,env);
            else {
                result=InitializeLinearHeap(*heap,reserveBytes,initialBytes,quantum,alignment,name,log,count,large,state,env);
                if(family==2) {
                    if(result)allocation=uintptr_t(AllocateLinearHeap(*heap,allocationBytes,16,names[1],state,env));
                    DestroyLinearHeap(*heap,state,env);
                }
            }
        } catch(const Fault&) {fault=true;}
        lifeChecks+=8;
        if(result!=expected || allocation!=expectedAllocation || fault!=expectedFault || std::memcmp(heap->b,expectedHeap.b,sizeof heap->b) ||
           logMemory!=expectedLog || events!=expectedEvents || *smallPage!=expectedSmall || *largePage!=expectedLarge) {
            std::printf("FAIL lifecycle trial%u family%u reserve%llx initial%llx align%llx large%u result%llx/%llx alloc%llx/%llx fault%d/%d heap%d log%d events%d pages%d\n",
                trial,family,(unsigned long long)reserveBytes,(unsigned long long)initialBytes,(unsigned long long)alignment,large,
                (unsigned long long)result,(unsigned long long)expected,(unsigned long long)allocation,(unsigned long long)expectedAllocation,
                fault,bool(expectedFault),std::memcmp(heap->b,expectedHeap.b,sizeof heap->b)!=0,logMemory!=expectedLog,events!=expectedEvents,
                *smallPage!=expectedSmall || *largePage!=expectedLarge);return 1;
        }
        lifeFaults+=fault;initialized+=result;tornDown+=family==1 || family==2;initialCommit+=initialBytes!=0;sourceCalls+=family==3;
    }
    if(!lifeFaults || !initialized || !tornDown || !initialCommit || !reserveCalls || !decommitCalls || !releaseCalls || !sourceCalls)return 1;
    std::printf("Linear heap original lifecycle:80000 roots/%llu whole-state/result/order/fault checks0;initialized%llu division%llu teardown%llu initial-commit%llu reserve%llu decommit%llu release%llu original-startup-arguments%llu; prior120000 inputs unchanged\n",
        (unsigned long long)lifeChecks,(unsigned long long)initialized,(unsigned long long)lifeFaults,(unsigned long long)tornDown,
        (unsigned long long)initialCommit,(unsigned long long)(reserveCalls/2),(unsigned long long)(decommitCalls/2),
        (unsigned long long)(releaseCalls/2),(unsigned long long)sourceCalls);
    // Restore all four original platform wrappers. Only OS imports and diagnostics are replaced below them.
    for(unsigned i=0;i<std::size(platformRoots);++i)std::memcpy(exe.at(platformRoots[i]),originalPlatform[i].data(),12);
    unsigned imports=0;
    for(const auto& [name,slot]:exe.iat) {
        if(slot==exe.base+0x529a4b0) {exe.set_import(name,reinterpret_cast<void*>(&VirtualAllocate));++imports;}
        if(slot==exe.base+0x529a4a0) {exe.set_import(name,reinterpret_cast<void*>(&VirtualRelease));++imports;}
        if(slot==exe.base+0x529a7b8) {exe.set_import(name,reinterpret_cast<void*>(&LastError));++imports;}
    }
    if(imports!=3)return 1;
    pageImageBase=exe.base;exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&PageFailure));
    const auto reservePage=reinterpret_cast<void*(MSABI*)(uint64_t,uint64_t,uint32_t,const char*)>(exe.at(0x31341e0));
    const auto commitPage=reinterpret_cast<bool(MSABI*)(void*,uint64_t,uint64_t,uint32_t,const char*)>(exe.at(0x3133f50));
    const auto decommitPage=reinterpret_cast<bool(MSABI*)(void*,uint64_t,uint64_t,const char*)>(exe.at(0x3134020));
    const auto releasePage=reinterpret_cast<bool(MSABI*)(void*,uint64_t,const char*)>(exe.at(0x3134190));
    uint64_t pageChecks=0,pageFailures=0,nullEquality=0,wrappedBytes=0,pageChains=0;
    std::array<uint64_t,4> pageTrue{},pageFalse{};
    platformPages=&pagesEnv;mutate=false;*smallPage=4096;*largePage=4096;
    for(trial=0;trial<102000;++trial) {
        const unsigned family=trial<100000?trial%4:4;
        const uint64_t page=trial%11==0?Random():pageSizes[trial%std::size(pageSizes)];
        const uint64_t count=trial%7==0?Random():trial%8192;
        const uint32_t flags=trial%13==0?uint32_t(Random()):(trial/4)%8;
        void* address=trial%5==0?nullptr:trial%5==1?memory.data()+128:memory.data();
        pageName.fill(0);std::strcpy(pageName.data(),"Actual memory purpose");
        const char* name=trial%3==0?nullptr:pageName.data();pageError=uint32_t(Random());
        Dirty(heap->b,sizeof heap->b);Write(heap->b+0x40,reinterpret_cast<void*>(&Failure));
        const LinearHeap savedHeap=*heap;const auto savedName=pageName;const uint32_t savedError=pageError;
        events.clear();pageCalls.clear();pageActions=0;uintptr_t expected=0,expectedAllocation=0;
        if(family==0)expected=uintptr_t(reservePage(page,count,flags,name));
        else if(family==1)expected=commitPage(address,page,count,flags,reinterpret_cast<const char*>(1));
        else if(family==2)expected=decommitPage(address,page,count,reinterpret_cast<const char*>(1));
        else if(family==3)expected=releasePage(address,page,reinterpret_cast<const char*>(1));
        else {
            expected=initialize(heap,0x7fc00000,8192,0,8,name,nullptr,0,1);
            if(expected)expectedAllocation=uintptr_t(allocate(heap,128,128,names[1]));destroy(heap);
        }
        const auto expectedCalls=pageCalls;const auto expectedName=pageName;const uint32_t expectedError=pageError;
        const LinearHeap expectedHeap=*heap;const auto expectedHeapEvents=events;const uint64_t expectedActions=pageActions;
        *heap=savedHeap;pageName=savedName;pageError=savedError;pageCalls.clear();events.clear();pageActions=0;uintptr_t got=0,allocation=0;
        if(family==0)got=uintptr_t(ReserveMemoryPages(page,count,flags,name,pagesEnv));
        else if(family==1)got=CommitMemoryPages(address,page,count,flags,pagesEnv);
        else if(family==2)got=DecommitMemoryPages(address,page,count,pagesEnv);
        else if(family==3)got=ReleaseMemoryPages(address,pagesEnv);
        else {
            got=InitializeLinearHeap(*heap,0x7fc00000,8192,0,8,name,nullptr,0,1,state,env);
            if(got)allocation=uintptr_t(AllocateLinearHeap(*heap,128,128,names[1],state,env));DestroyLinearHeap(*heap,state,env);
        }
        pageChecks+=8;
        if(got!=expected || allocation!=expectedAllocation || pageCalls!=expectedCalls || pageName!=expectedName || pageError!=expectedError ||
           std::memcmp(heap->b,expectedHeap.b,sizeof heap->b) || events!=expectedHeapEvents || pageActions!=expectedActions) {
            std::printf("FAIL page wrapper trial%u family%u page%llx count%llx flags%x result%llx/%llx allocation%llx/%llx calls%zu/%zu name%d error%d heap%d events%d actions%llu/%llu\n",
                trial,family,(unsigned long long)page,(unsigned long long)count,flags,(unsigned long long)got,(unsigned long long)expected,
                (unsigned long long)allocation,(unsigned long long)expectedAllocation,
                pageCalls.size(),expectedCalls.size(),pageName!=expectedName,pageError!=expectedError,
                std::memcmp(heap->b,expectedHeap.b,sizeof heap->b)!=0,events!=expectedHeapEvents,
                (unsigned long long)pageActions,(unsigned long long)expectedActions);return 1;
        }
        pageFailures+=!got;nullEquality+=family==1 && !address && got;wrappedBytes+=page && count && page*count/page!=count;pageChains+=family==4;
        if(family<4) {if(got)++pageTrue[family];else ++pageFalse[family];}
    }
    if(!pageFailures || !nullEquality || !wrappedBytes || !pageChains)return 1;
    for(unsigned family=0;family<4;++family)if(!pageTrue[family] || !pageFalse[family])return 1;
    std::printf("Linear platform wrappers original:100000 direct+2000 original heap→platform→OS chains/%llu whole-state/result/import/order checks0;failure%llu NULL-equality%llu wrapped-bytes%llu; prior200000 roots unchanged\n",
        (unsigned long long)pageChecks,(unsigned long long)pageFailures,(unsigned long long)nullEquality,(unsigned long long)wrappedBytes);
}
