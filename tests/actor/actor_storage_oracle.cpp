// Original2ceb145..2ceb3bf storage step; allocator/UID/direct-clear services are controlled,
// original2cef7f0/3133b60 and installed Wine UCRT memset remain intact inside ResetPool.
#include "msm2/actor.h"
#include "pe.h"
#include <array>
#include <algorithm>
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
Pool pool, savedPool, expectedPool;
std::vector<uint8_t> memory, savedMemory, expectedMemory;
std::vector<uint8_t> logs[2];
unsigned side, allocations, failureAt;
unsigned serviceCalls, mutationAt;
int32_t* liveCapacity;
bool aliasActive;
size_t used;
bool failed;
bool actualUid;
uint64_t randomState=0x4163746f7253746f;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
template<class T> void Log(T v) {const auto* b=reinterpret_cast<const uint8_t*>(&v);logs[side].insert(logs[side].end(),b,b+sizeof v);}
void LogString(const char* s) {do{logs[side].push_back(*s);}while(*s++);}
void Mutate() {if(++serviceCalls==mutationAt && *liveCapacity>1)*liveCapacity/=2;}
struct Env final : StorageServices, Services, UidMapServices {
    [[noreturn]] void DivisionFault() override {std::abort();}
    void* Allocate(uint64_t bytes,uint32_t alignment,const char* purpose) override {
        Log(uint32_t(1));Log(bytes);Log(alignment);LogString(purpose);
        Mutate();
        ++allocations;
        if(allocations==failureAt || bytes>memory.size())return nullptr;
        const uintptr_t aligned=(reinterpret_cast<uintptr_t>(memory.data()+used)+alignment-1)&~uintptr_t(alignment-1);
        const size_t offset=aligned-reinterpret_cast<uintptr_t>(memory.data());
        if(offset>memory.size() || bytes>memory.size()-offset)return nullptr;
        used=offset+bytes;
        if(aliasActive && allocations==3)Write(pool.b+0x1930,memory.data()+offset);
        return memory.data()+offset;
    }
    void ClearLarge(void* p,uint64_t n) override {Log(uint32_t(2));Log(uint64_t(p));Log(n);Mutate();std::memset(p,0,n);}
    uint64_t UidStorageBytes(int32_t n,uint32_t entry) override {
        if(actualUid)return msm2::actor::UidStorageBytes(n,entry);
        Log(uint32_t(3));Log(n);Log(entry);Mutate();return uint64_t(n)*16+64;
    }
    void InitializeUidMap(void* map,void* p,uint64_t n,uint32_t entry) override {
        if(actualUid) {msm2::actor::InitializeUidMap(map,p,n,entry,*this);return;}
        Log(uint32_t(4));Log(uint64_t(map));Log(uint64_t(p));Log(n);Log(entry);
        Mutate();
        auto* b=static_cast<uint8_t*>(map);Write(b,p);Write(b+8,n);Write(b+0x10,entry);
    }
    void SetUidUnused(void* map,uint64_t value) override {
        if(actualUid) {msm2::actor::SetUidUnused(map,value);return;}
        Log(uint32_t(5));Log(uint64_t(map));Log(value);Mutate();Write(static_cast<uint8_t*>(map)+0x18,value);
    }
    void ClearUidMap(void* map) override {
        if(actualUid) {msm2::actor::ClearUidMap(map);return;}
        Log(uint32_t(6));Log(uint64_t(map));
        Mutate();
        auto* b=static_cast<uint8_t*>(map);std::memset(Read<void*>(b),0xff,Read<uint64_t>(b+8));Write<uint32_t>(b+0x20,0);
    }
    void DeleteScene(void*) override {std::abort();}
    void DeleteOwnedData(void*) override {std::abort();}
    void GenerationExhausted(Actor&) override {std::abort();}
    void DestroyActor(Actor&) override {std::abort();}
} env;
void* MSABI Allocate(uint64_t n,uint32_t a,const char* s) {return env.Allocate(n,a,s);}
void MSABI ClearLarge(void* p,int value,uint64_t n) {if(value)std::abort();env.ClearLarge(p,n);}
uint64_t MSABI UidBytes(int32_t n,uint32_t e) {return env.UidStorageBytes(n,e);}
void MSABI UidInitialize(void* m,void* p,uint64_t n,uint32_t e) {env.InitializeUidMap(m,p,n,e);}
void MSABI UidUnused(void* m,uint64_t v) {env.SetUidUnused(m,v);}
void MSABI UidClear(void* m) {env.ClearUidMap(m);}

// Native step enters after the whole-manager prologue with R14=manager/R15=0.
// R12/R13 are retained by each actual MS-ABI callee; terminal jumps only return the cropped step.
__attribute__((noinline)) void Original(uint64_t entry,Pool* manager) {
    asm volatile(
        "mov %[entry],%%r11\n\t"
        "mov %[manager],%%r14\n\t"
        "mov %%rsp,%%r12\n\t"
        "and $-16,%%rsp\n\t"
        "sub $32,%%rsp\n\t"
        "lea 1f(%%rip),%%r13\n\t"
        "xor %%r15d,%%r15d\n\t"
        "jmp *%%r11\n\t"
        "1: mov %%r12,%%rsp"
        : : [entry] "m"(entry),[manager] "m"(manager)
        : "rax","rbx","rcx","rdx","rdi","rsi","r8","r9","r10","r11","r12","r13","r14","r15",
          "xmm0","xmm1","xmm2","xmm3","xmm4","xmm5","xmm6","xmm7","xmm8","xmm9","xmm10","xmm11","xmm12","xmm13","xmm14","xmm15","memory","cc");
}
}

int main() {
    const std::string home=std::getenv("HOME");
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    exe.patch_jump(0x2af4460,reinterpret_cast<void*>(&Allocate));
    constexpr uint32_t uidBodies[]{0x3094670,0x3095570,0x3096e80,0x3096df0};
    std::array<std::array<uint8_t,14>,4> uidOriginal;
    for(unsigned i=0;i<std::size(uidBodies);++i)std::memcpy(uidOriginal[i].data(),exe.at(uidBodies[i]),uidOriginal[i].size());
    // Only the two direct storage calls are service boundaries. ResetPool's three calls still
    // execute original3133b60; its numeric clears are inlined in the independently checked port.
    // The unused scene-delete entry is a test trampoline (new, cleared actors own no scenes).
    exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&ClearLarge));
    for(const uint32_t call : {0x2ceb19cu,0x2ceb327u}) {
        if(exe.at(call)[0]!=0xe8 || call+5+Read<int32_t>(exe.at(call)+1)!=0x3133b60)std::abort();
        Write<int32_t>(exe.at(call)+1,int32_t(0x2af3ee0)-int32_t(call+5));
    }
    exe.patch_jump(0x3094670,reinterpret_cast<void*>(&UidBytes));
    exe.patch_jump(0x3095570,reinterpret_cast<void*>(&UidInitialize));
    exe.patch_jump(0x3096e80,reinterpret_cast<void*>(&UidUnused));
    exe.patch_jump(0x3096df0,reinterpret_cast<void*>(&UidClear));
    // Success boundary precedes unrelated manager storage; failure target returns false from the whole init.
    const uint8_t end[]={0x41,0xff,0xe5};std::memcpy(exe.at(0x2ceb3bf),end,sizeof end);
    uint8_t error[]={0x48,0xb8,0,0,0,0,0,0,0,0,0xc6,0x00,0x01,0x41,0xff,0xe5};
    const auto marker=reinterpret_cast<uint64_t>(&failed);std::memcpy(error+2,&marker,8);
    std::memcpy(exe.at(0x2ceb8b5),error,sizeof error);
    int32_t& capacity=exe.ref<int32_t>(0xc144c0c);
    liveCapacity=&capacity;
    uint64_t cases=0,checks=0,failures=0,zeroCases=0,installed=0,lastNull=0,mutations=0,aliases=0,composed=0;
    const int32_t edges[]={0,1,63,64,65,96,0x100001,-1};
    for(unsigned c=0;c<18000;++c) {
        if(c==12000) {
            for(unsigned i=0;i<std::size(uidBodies);++i)std::memcpy(exe.at(uidBodies[i]),uidOriginal[i].data(),uidOriginal[i].size());
            actualUid=true;  //all four native UID bodies now execute inside the original storage step/ResetPool
        }
        const bool installedCase=c==11999 || c==17999;
        capacity=installedCase?112640:c<80?edges[c/10]:int32_t(Random()%96+1);
        const int32_t initialCapacity=capacity;
        memory.resize(installedCase?size_t(capacity)*300+8192:65536);
        Dirty(&pool,sizeof pool);Dirty(memory.data(),memory.size());savedPool=pool;savedMemory=memory;
        failureAt=installedCase?0:c%10;
        mutationAt=c<80 || installedCase?0:unsigned(Random()%16);
        aliasActive=c>=80 && !installedCase && (Random()&1);
        allocations=0;serviceCalls=0;used=0;failed=false;side=0;logs[0].clear();logs[1].clear();
        Original(exe.base+0x2ceb145,&pool);
        const bool expectedResult=!failed;const unsigned expectedAllocations=allocations;const size_t expectedUsed=used;
        const int32_t expectedCapacity=capacity;const unsigned expectedCalls=serviceCalls;
        expectedPool=pool;expectedMemory=memory;pool=savedPool;memory=savedMemory;
        capacity=initialCapacity;allocations=0;serviceCalls=0;used=0;failed=false;side=1;
        const bool result=InitializeActorStorage(pool,capacity,env,env);
        cases++;checks+=6;
        if(result!=expectedResult || std::memcmp(&pool,&expectedPool,sizeof pool) || memory!=expectedMemory ||
           logs[0]!=logs[1] || allocations!=expectedAllocations || used!=expectedUsed ||
           capacity!=expectedCapacity || serviceCalls!=expectedCalls) {
            const auto* a=reinterpret_cast<const uint8_t*>(&pool);const auto* b=reinterpret_cast<const uint8_t*>(&expectedPool);
            size_t first=0;while(first<sizeof pool && a[first]==b[first])++first;
            std::printf("FAIL case%u cap%d failAt%u result%d/%d first%zx memory%d logs%zu/%zu alloc%u/%u\n",c,capacity,failureAt,result,expectedResult,first,memory!=expectedMemory,logs[1].size(),logs[0].size(),allocations,expectedAllocations);return 1;
        }
        failures+=!result;zeroCases+=!capacity;installed+=capacity==112640;
        mutations+=capacity!=initialCapacity;aliases+=aliasActive && allocations>=3 && failureAt!=3;
        lastNull+=failureAt==9 && result;
        composed+=actualUid;
    }
    if(!installed || !mutations || !aliases || !lastNull || !composed)std::abort();
    std::printf("actor storage original: %llu cases/%llu whole-pool/heap/order/result/allocator/config checks/0 differences; %llu failures/%llu zero/%llu installed112640/%llu final-null preserved/%llu config mutations/%llu active-list aliases/%llu actual UID compositions\n",(unsigned long long)cases,(unsigned long long)checks,(unsigned long long)failures,(unsigned long long)zeroCases,(unsigned long long)installed,(unsigned long long)lastNull,(unsigned long long)mutations,(unsigned long long)aliases,(unsigned long long)composed);
}
