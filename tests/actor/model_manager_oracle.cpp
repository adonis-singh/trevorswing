// Original2653f0/2b20140/2b044b0 and canonical UID/storage/bitmap/CRT remain intact.
// Only required allocator, default-model builder, GPU resource and destructor services are controlled.
#include "msm2/model_resources.h"
#include "pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
void Require(bool value,const char* what) {if(!value)throw std::runtime_error(what);}
uint64_t rng=0x4d6f64656c4d6772;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
alignas(16) std::array<uint8_t,0x1b0> manager;
std::vector<uint8_t> arena(0x80000),events;
uint8_t* defaultRecord;
uint8_t* enabled;
int32_t* prefix;
int32_t* budget;
size_t used;
unsigned calls,failureAt,trial;
bool mutate,gpuResponse,buildResponse;
uint64_t gpuCalls,buildCalls;
template<class T> void Log(T value) {const auto* b=reinterpret_cast<const uint8_t*>(&value);events.insert(events.end(),b,b+sizeof value);}
void LogText(const char* text) {do{events.push_back(uint8_t(*text));}while(*text++);}
struct Env : ModelAssetManagerServices,ActorAssetManagerStaticServices {
    int32_t response=0;
    void* registrationOwner=nullptr;
    void* callback=nullptr;
    std::array<uint8_t,0x1b0> registeredState;
    [[noreturn]] void DivisionFault() override {std::abort();}
    int32_t RegisterDestructor(void* function,void* owner) override {
        callback=function;registrationOwner=owner;std::memcpy(registeredState.data(),owner,registeredState.size());return response;
    }
    void* AllocateAssetStorage(uint64_t bytes,uint32_t alignment,const char* purpose) override {
        ++calls;Log(uint32_t(1));Log(bytes);Log(alignment);LogText(purpose);
        Log(manager);Log(*enabled);Log(*prefix);Log(*budget);
        if(mutate) {
            manager[0x7a]^=uint8_t(calls*7);Write<uint64_t>(manager.data()+0x40,0x12345678);
            if(calls==1) { *enabled^=1;*prefix=int32_t((trial%5)*17);*budget=int32_t(trial%7); }
            // Registry may mutate live settings; retained prefix/budget must survive.
            if(calls==3) { *prefix=37;*budget=11; }
        }
        const uintptr_t base=uintptr_t(arena.data());
        const uintptr_t at=(base+used+alignment-1)&~uintptr_t(alignment-1);
        const uint64_t offset=at-base;
        if(calls==failureAt || offset>0x50000 || bytes>0x50000-offset)return nullptr;
        used=size_t(offset+bytes+16); // Native3133b60 may touch the final rounded qword.
        return reinterpret_cast<void*>(at);
    }
    bool InitializeGpuRegistry(void* registry,int32_t stride,int32_t count,
                               const char* purpose,void* initial,void* resource) override {
        ++gpuCalls;Log(uint32_t(2));Log(registry);Log(stride);Log(count);LogText(purpose);Log(initial);Log(resource);
        Log(manager);
        Write<uint64_t>(registry,uint64_t(trial)*31+7);
        Write<uint64_t>(static_cast<uint8_t*>(registry)+8,uint64_t(count));
        Write<uint64_t>(static_cast<uint8_t*>(registry)+16,gpuResponse?0x74657374:0x6661696c);
        if(mutate) {*prefix=53;*budget=19;manager[0x1a4]^=0x80;}
        return gpuResponse;
    }
    bool BuildDefaultModels() override {
        ++buildCalls;Log(uint32_t(3));Log(manager);Log(buildResponse);
        for(size_t i=0;i<0x1c0;i+=8)Write<uint64_t>(defaultRecord+i,uint64_t(trial)*0x123456789+17*i);
        defaultRecord[3]|=0x80;
        if(mutate) {
            Write(manager.data()+0x118,arena.data()+0x60000);
            Write(manager.data()+0x128,arena.data()+0x70000);
        }
        return buildResponse;
    }
} env;
void* nativeManager;
int32_t MSABI Register(void* callback) {return env.RegisterDestructor(callback,nativeManager);}
void* MSABI Allocate(uint64_t bytes,uint32_t alignment,const char* purpose) {return env.AllocateAssetStorage(bytes,alignment,purpose);}
bool MSABI Gpu(void* registry,int32_t stride,int32_t count,const char* purpose,void* initial,void* resource) {
    return env.InitializeGpuRegistry(registry,stride,count,purpose,initial,resource);
}
bool MSABI Build() {return env.BuildDefaultModels();}
struct Guard {uint32_t rva;std::vector<uint8_t> bytes;};
}
int main() {
    const std::string home=std::getenv("HOME");
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    std::vector<Guard> guards;
    for(const auto [rva,bytes]:std::array<std::pair<uint32_t,uint32_t>,8>{{
            {0x2653f0,0xb7},{0x2b20140,0x2a9},{0x2b044b0,0x9e},{0x2c88ee0,0x11},
            {0x3083330,5},{0x3133b60,0x77},{0x2960ce0,0x27f},{0x312b720,0x2a}}})
        guards.push_back({rva,{exe.at(rva),exe.at(rva)+bytes}});
    exe.patch_jump(0x50678b8,reinterpret_cast<void*>(&Register));
    exe.patch_jump(0x2af4460,reinterpret_cast<void*>(&Allocate));
    exe.patch_jump(0x2c8a6e0,reinterpret_cast<void*>(&Gpu));
    exe.patch_jump(0x2b04250,reinterpret_cast<void*>(&Build));
    const auto ctor=reinterpret_cast<int32_t(MSABI*)()>(exe.at(0x2653f0));
    const auto initialize=reinterpret_cast<bool(MSABI*)(void*,int32_t)>(exe.at(0x2b20140));
    const auto recordInit=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2b044b0));
    nativeManager=exe.at(0x9f16630);defaultRecord=exe.at(0xbd55d40);
    enabled=&exe.ref<uint8_t>(0xc144400);prefix=&exe.ref<int32_t>(0xc144420);budget=&exe.ref<int32_t>(0xc144bc8);
    uint64_t checks=0,successes=0,failures=0,ignoredFalse=0,rounded=0,partial=0;
    uint8_t scope=0;
    const ActorAssetManagerStatic source{exe.at(0x5d46038),exe.at(0x28a74a0),exe.at(0x5290420),&scope};
    for(trial=0;trial<5000;++trial) {
        Dirty(manager.data(),manager.size());std::memcpy(nativeManager,manager.data(),manager.size());
        env.response=std::bit_cast<int32_t>(uint32_t(Random()));
        const int32_t expected=ctor();auto state=env.registeredState;
        Require(Read<void*>(state.data())==source.vtable&&Read<void*>(state.data()+0x108)==source.immediate,
            "installed static identities changed");
        Require(Read<void*>(state.data()+0x110)!=nullptr,"native scope slot absent");
        Write(state.data()+0x110,source.initializerSlot); //Only the caller-scope address is relocated.
        Require(env.callback==source.destructor&&env.registrationOwner==nativeManager,"original registration owner/identity");
        const int32_t actual=ConstructModelAssetManager(manager.data(),source,
            std::span<const uint8_t,16>(exe.at(0x5336fb0),16),env);
        Require(actual==expected&&actual==env.response,"static registration result differs");
        Require(manager==state&&env.registeredState==state,"static whole state/registration order differs");
        Require(env.callback==source.destructor&&env.registrationOwner==manager.data(),"ported registration owner/identity");checks+=6;
    }
    //Independent record input including self-copy and byte/block overlap with the live default.
    auto* sourceArena=defaultRecord-0x100;
    const std::array<int32_t,12> offsets{0,1,7,15,16,17,63,64,128,-1,-16,-128};
    for(trial=0;trial<12000;++trial) {
        std::array<uint8_t,0x500> saved,expected;Dirty(saved.data(),saved.size());
        std::memcpy(sourceArena,saved.data(),saved.size());
        const int32_t offset=offsets[trial%offsets.size()];
        recordInit(defaultRecord+offset);std::memcpy(expected.data(),sourceArena,expected.size());
        std::memcpy(sourceArena,saved.data(),saved.size());InitializeModelRecord(defaultRecord+offset,defaultRecord);
        Require(std::memcmp(sourceArena,expected.data(),expected.size())==0,"record whole source/destination alias state differs");++checks;
    }
    const ModelGpuSettings settings{*enabled,*prefix,*budget};
    const std::array<int32_t,14> capacities{0,1,7,8,63,64,65,127,128,4095,-1,INT32_MIN,INT32_MAX,262144};
    for(trial=0;trial<6000;++trial) {
        const int32_t capacity=trial<capacities.size()?capacities[trial]:int32_t(Random()%49);
        Dirty(manager.data(),manager.size());Dirty(arena.data(),arena.size());Dirty(defaultRecord,0x1c0);
        *enabled=uint8_t(trial%2);*prefix=int32_t((trial%5)*17);*budget=int32_t(trial%17);
        if(trial%23==0)*prefix=0;
        //Extreme GPU arithmetic is checked at its required service failure before unsafe backing writes.
        if(trial%101==0){*prefix=std::bit_cast<int32_t>(uint32_t(Random()));*budget=std::bit_cast<int32_t>(uint32_t(Random()));}
        mutate=trial%3==0;gpuResponse=trial%101!=0&&trial%11!=0;buildResponse=trial%7!=0;
        const std::array<unsigned,6> failuresAt{0,1,2,3,4,7};failureAt=failuresAt[trial%failuresAt.size()];
        const auto savedManager=manager;const auto savedArena=arena;
        std::array<uint8_t,0x1c0> savedDefault;std::memcpy(savedDefault.data(),defaultRecord,savedDefault.size());
        const uint8_t savedEnabled=*enabled;const int32_t savedPrefix=*prefix,savedBudget=*budget;
        calls=0;used=0;gpuCalls=0;buildCalls=0;events.clear();
        const bool expectedResult=initialize(manager.data(),capacity);
        const auto expectedManager=manager;const auto expectedArena=arena;const auto expectedEvents=events;
        std::array<uint8_t,0x1c0> expectedDefault;std::memcpy(expectedDefault.data(),defaultRecord,expectedDefault.size());
        const unsigned expectedCalls=calls;const size_t expectedUsed=used;
        const uint64_t expectedGpu=gpuCalls,expectedBuild=buildCalls;
        const uint8_t expectedEnabled=*enabled;const int32_t expectedPrefix=*prefix,expectedBudget=*budget;
        manager=savedManager;arena=savedArena;std::memcpy(defaultRecord,savedDefault.data(),savedDefault.size());
        *enabled=savedEnabled;*prefix=savedPrefix;*budget=savedBudget;
        calls=0;used=0;gpuCalls=0;buildCalls=0;events.clear();
        const bool actualResult=InitializeModelAssetManager(manager.data(),capacity,settings,defaultRecord,env);
        if(actualResult!=expectedResult || manager!=expectedManager || arena!=expectedArena || events!=expectedEvents ||
           calls!=expectedCalls || used!=expectedUsed || gpuCalls!=expectedGpu || buildCalls!=expectedBuild ||
           *enabled!=expectedEnabled || *prefix!=expectedPrefix || *budget!=expectedBudget ||
           std::memcmp(defaultRecord,expectedDefault.data(),expectedDefault.size())) {
            std::fprintf(stderr,"FAIL model startup trial%u cap%d mutate%d failureAt%u result%d/%d manager%d arena%d events%d calls%u/%u gpu%llu/%llu\n",
                trial,capacity,mutate,failureAt,actualResult,expectedResult,manager!=expectedManager,arena!=expectedArena,events!=expectedEvents,
                calls,expectedCalls,(unsigned long long)gpuCalls,(unsigned long long)expectedGpu);
            for(size_t i=0;i<manager.size();++i)if(manager[i]!=expectedManager[i])std::fprintf(stderr,"manager+%zx %02x/%02x\n",i,manager[i],expectedManager[i]);
            return 1;
        }
        checks+=12;successes+=actualResult;failures+=!actualResult;partial+=!actualResult&&calls>1;
        ignoredFalse+=actualResult&&!buildResponse;rounded+=actualResult&&expectedGpu&&((Read<uint32_t>(manager.data()+0x170)+Read<uint32_t>(manager.data()+0x178))&1);
    }
    for(const auto& guard:guards)Require(std::memcmp(exe.at(guard.rva),guard.bytes.data(),guard.bytes.size())==0,"original parent/helper patched");
    Require(successes&&failures&&ignoredFalse&&rounded&&partial,"startup edge coverage absent");
    std::printf("Model manager:5000 original constructors+12000 overlapping record roots+6000 retained startups/%llu whole-state/order checks0; success%llu failure%llu partial%llu ignoredDefaultFalse%llu roundedGpu%llu;8 original body guards intact; required allocation/GPU/default/CRT services controlled;not actualActor/boot/GPU proof\n",
        (unsigned long long)checks,(unsigned long long)successes,(unsigned long long)failures,(unsigned long long)partial,
        (unsigned long long)ignoredFalse,(unsigned long long)rounded);
}
