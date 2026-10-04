// Original AssetManagerSettings constructors/defaults and30c9170/30986a0 string lifetime.
// Only required thread-context/heap-free providers are controlled and mutating.
#include "msm2/settings.h"
#include "pe.h"
#include <array>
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
AssetManagerSettings object,saved,expected;
std::array<uint8_t,64> heaps,allocation;
std::vector<uintptr_t> events,expectedEvents;
unsigned mutation,contextCalls,freeCalls;
uint64_t randomState=0x4173736574536574;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
struct Env final : AssetSettingsEnv {
    [[noreturn]] void Fatal(Reader&,const char*) override {std::abort();}
    [[noreturn]] void DivisionFault(Reader&) override {std::abort();}
    void* Allocate(void*,uint64_t,const char*,uint32_t) override {std::abort();}
    void* DefaultContext() override {
        ++contextCalls;events.push_back(0xc07e);events.push_back(contextCalls);
        if(mutation==1)Write<void*>(object.b+0x168,heaps.data()+16);
        if(mutation==2)Write<void*>(object.b+0x168,nullptr);
        return heaps.data();
    }
    void Free(void* heap,void* pointer) override {
        ++freeCalls;events.push_back(0xf4ee);events.push_back(uintptr_t(heap));events.push_back(uintptr_t(pointer));
        if(mutation==1)Write<void*>(object.b+0x168,nullptr);
        if(mutation==2)Write<void*>(object.b+0x168,heaps.data()+16);
        if(mutation==3 && freeCalls==1)Write<void*>(object.b+0x158,allocation.data()+16);
    }
} env;
void* MSABI NativeDefaultContext() {return env.DefaultContext();}
void MSABI FreeAllocation(void* heap,void* pointer) {env.Free(heap,pointer);}
}
int main() {
    const std::string home=std::getenv("HOME");
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    exe.patch_jump(0x30a47d0,reinterpret_cast<void*>(&NativeDefaultContext));
    exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&FreeAllocation));
    const auto typeConstructor=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x2fdfe30));
    const auto typeDefaults=reinterpret_cast<bool(MSABI*)(void*)>(exe.at(0x2fdfd30));
    const auto fieldDefaults=reinterpret_cast<void(MSABI*)(void*,int32_t)>(exe.at(0x2fdfd10));
    const auto constructor=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x2fdfe50));
    const auto reset=reinterpret_cast<bool(MSABI*)(void*)>(exe.at(0x2fe0880));
    const auto initialize=reinterpret_cast<bool(MSABI*)(void*,void*)>(exe.at(0x2fdfe80));
    uint64_t checks=0,defaults=0,frees=0,retained=0,emptyContext=0;
    for(unsigned c=0;c<60000;++c) {
        const unsigned family=c%6;const int32_t index=int32_t(Random()%6)-2;
        Dirty(object.b,sizeof object.b);
        Write<void*>(object.b+0x168,c%5==0?nullptr:heaps.data()+32);
        for(unsigned offset:{0x148u,0x158u}) {
            const uint64_t kind=Random()%3;
            Write<uint64_t>(object.b+offset,kind==0?0:kind==1?uint64_t(uintptr_t(allocation.data()+offset%32)):0x8000000000123456);
        }
        void* targetContext=c%7==0?nullptr:heaps.data()+48;
        mutation=c%4;saved=object;events.clear();contextCalls=freeCalls=0;
        bool expectedResult=true;void* expectedPointer=nullptr;
        if(family==0)expectedPointer=typeConstructor(object.b);
        else if(family==1)expectedResult=typeDefaults(object.b);
        else if(family==2)fieldDefaults(object.b,index);
        else if(family==3)expectedPointer=constructor(&object);
        else if(family==4)expectedResult=reset(&object);
        else expectedResult=initialize(&object,targetContext);
        expected=object;expectedEvents=events;const unsigned expectedContexts=contextCalls,expectedFrees=freeCalls;
        object=saved;events.clear();contextCalls=freeCalls=0;
        bool result=true;void* pointer=nullptr;
        auto& type=*reinterpret_cast<AssetTypeSettings*>(object.b);
        if(family==0)pointer=ConstructAssetTypeSettings(type);
        else if(family==1)result=ResetAssetTypeSettings(type);
        else if(family==2)DefaultAssetTypeField(type,index);
        else if(family==3)pointer=ConstructAssetManagerSettings(object);
        else if(family==4)result=ResetAssetManagerSettings(object,env);
        else result=InitializeAssetManagerSettings(object,targetContext,env);
        checks+=5;
        if(result!=expectedResult || pointer!=expectedPointer || std::memcmp(object.b,expected.b,sizeof object.b) ||
           events!=expectedEvents || contextCalls!=expectedContexts || freeCalls!=expectedFrees) {
            std::printf("FAIL AssetManagerSettings case%u family%u mutation%u result%d/%d ptr%d state%d order%d contexts%u/%u frees%u/%u\n",
                c,family,mutation,result,expectedResult,pointer!=expectedPointer,std::memcmp(object.b,expected.b,sizeof object.b)!=0,
                events!=expectedEvents,contextCalls,expectedContexts,freeCalls,expectedFrees);
            for(unsigned i=0;i<sizeof object.b;++i)if(object.b[i]!=expected.b[i])std::printf("+%x:%02x/%02x\n",i,object.b[i],expected.b[i]);
            return 1;
        }
        defaults+=contextCalls;frees+=freeCalls;retained+=family==5;emptyContext+=!Read<void*>(saved.b+0x168);
    }
    if(!defaults||!frees||!retained||!emptyContext)return 1;
    std::printf("Asset settings original:60000 roots/%llu whole-state/result/context/free-order checks0;context%llu ownedfree%llu retained%llu nullcontext%llu\n",
        (unsigned long long)checks,(unsigned long long)defaults,(unsigned long long)frees,(unsigned long long)retained,(unsigned long long)emptyContext);
}
