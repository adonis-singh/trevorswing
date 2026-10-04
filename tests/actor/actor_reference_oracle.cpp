//Original2964f50/2964de0 parents; required bundle/type/record services may mutate retained reference state.
#include "msm2/actor.h"
#include "pe.h"
#include <array>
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
alignas(8) std::array<uint8_t,1024> memory,savedMemory,expectedMemory;
uint8_t *reference,*record,*entry;
void* selectedManager;
void* const* bundleSlot;
void** mutableBundleSlot;
AssetReferenceState* state;
unsigned mutation;
bool missingEntry,rejectAcquire;
uint64_t randomState=0x4173736574523234;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty() {for(size_t i=0;i<memory.size();i+=8)Write(memory.data()+i,Random());}
struct Event {
    unsigned kind;uintptr_t first,second,third,fourth;std::string name;
    void* bundle;std::array<uint8_t,1024> memory;
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Env final : AssetReferenceServices {
    void Log(unsigned kind,uintptr_t a=0,uintptr_t b=0,uintptr_t c=0,uintptr_t d=0,const char* name=nullptr) {
        events.push_back({kind,a,b,c,d,name?name:"<null>",*bundleSlot,memory});
    }
    void* ManagerByKind(uint32_t kind) override {
        Log(0,kind);
        if(mutation&1)Write<uint64_t>(reference+0x10,0x76543210);
        return selectedManager;
    }
    void* BundleEntry(void* bundle,uint32_t id) override {
        Log(1,uintptr_t(bundle),id);
        if(mutation&2) {*mutableBundleSlot=nullptr;Write<uint64_t>(reference+0x10,0xffabcdef01020304);}
        return missingEntry?nullptr:entry;
    }
    bool AcquireBundle(void* row,const char* name,void* parent,void* origin) override {
        Log(2,uintptr_t(row),uintptr_t(parent),uintptr_t(origin),0,name);
        if(mutation&4) {std::memset(reference,0x3c,24);memory[0x300]=1;}
        return !rejectAcquire;
    }
    void ReleaseBundle(void* row) override {
        Log(3,uintptr_t(row));
        if(mutation&4) {std::memset(reference,0x7e,24);*mutableBundleSlot=memory.data()+0x320;}
    }
    void* AcquireRecord(void* owner,uint64_t id,const char* name,void* parent,void* origin) override {
        Log(4,uintptr_t(owner),id,uintptr_t(parent),uintptr_t(origin),name);
        if(mutation&4) {Write<uint64_t>(record+8,id^0x01000000000000ff);std::memset(reference,0x45,24);}
        return rejectAcquire?nullptr:record;
    }
    void ReleaseRecord(void* owner,void* row) override {
        Log(5,uintptr_t(owner),uintptr_t(row));
        if(mutation&4) {std::memset(reference,0x67,24);Write<uint32_t>(static_cast<uint8_t*>(row)+4,9);}
    }
} env;
void* MSABI Manager(uint32_t kind) {return env.ManagerByKind(kind);}
void* MSABI Bundle(void* bundle,uint32_t id) {return env.BundleEntry(bundle,id);}
bool MSABI AcquireBundle(void* entry,const char* name,void* parent,void* origin) {return env.AcquireBundle(entry,name,parent,origin);}
void MSABI ReleaseBundle(void* entry) {env.ReleaseBundle(entry);}
void* MSABI NativeAcquireReference(void* owner,uint64_t id,void* consumer,const char* name,void* parent,void* origin,int32_t policy) {
    if(consumer || policy)std::abort();return env.AcquireRecord(owner,id,name,parent,origin);
}
bool MSABI NativeReleaseReference(void* owner,void* row) {env.ReleaseRecord(owner,row);return true;}
}
int main() {
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto place=reinterpret_cast<bool(MSABI*)(void*,uint64_t,const char*,uint32_t,void*,void*)>(exe.at(0x2964f50));
    const auto destroy=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2964de0));
    mutableBundleSlot=&exe.ref<void*>(0x9f740e8);bundleSlot=mutableBundleSlot;
    AssetReferenceState actualState{*bundleSlot,{exe.at(0x9f9ace0),exe.at(0x9f103f0)}};state=&actualState;
    exe.patch_jump(0x295d6f0,reinterpret_cast<void*>(&Manager));
    exe.patch_jump(0x2d54400,reinterpret_cast<void*>(&Bundle));
    exe.patch_jump(0x2965440,reinterpret_cast<void*>(&AcquireBundle));exe.patch_jump(0x29655c0,reinterpret_cast<void*>(&ReleaseBundle));
    exe.patch_jump(0x2961000,reinterpret_cast<void*>(&NativeAcquireReference));exe.patch_jump(0x29618e0,reinterpret_cast<void*>(&NativeReleaseReference));
    uint64_t checks=0,bundles=0,ordinary=0,failed=0,released=0,stale=0,aliases=0,chains=0;
    constexpr uint64_t ids[]{0,1,0x7fffffffffffffff,0x8000000000000000,0x8011223344556677,
        0xe000000000000000,0xe012345689abcdef,UINT64_MAX};
    for(unsigned c=0;c<150000;++c) {
        Dirty();reference=memory.data()+0x20;record=memory.data()+0x100;entry=memory.data()+0x200;
        if(c%17==0)reference=record;
        else if(c%19==0)reference=record+8;
        const unsigned family=c%3;const uint64_t id=ids[(c/3)%std::size(ids)];
        const uint32_t kind=uint32_t(Random());const char* name=c%7==0?nullptr:"actors/native_reference.actor";
        void* parent=c%5==0?nullptr:memory.data()+0x240;
        void* origin=c%11==0?nullptr:memory.data()+0x280;
        selectedManager=c%13==0?nullptr:c%13==1?const_cast<void*>(state->excludedManagers[0]):
            c%13==2?const_cast<void*>(state->excludedManagers[1]):exe.at(0x9efbfa0);
        *mutableBundleSlot=c%7==0?nullptr:memory.data()+0x300;memory[0x300]=c%5==0?3:4;memory[0x320]=4;
        missingEntry=c%11==0;rejectAcquire=c%7==0;mutation=(c/3)%8;
        Write(record+8,c%7==0?id^1:id);
        Write(reference,selectedManager);Write(reference+8,c%13==0?nullptr:record);Write(reference+0x10,id);
        const void* savedBundle=*bundleSlot;savedMemory=memory;events.clear();
        bool expectedResult=true;
        if(family!=1)expectedResult=place(reference,id,name,kind,parent,origin);
        if(family!=0)destroy(reference);
        expectedMemory=memory;const auto expectedEvents=events;const void* expectedBundle=*bundleSlot;
        memory=savedMemory;*mutableBundleSlot=const_cast<void*>(savedBundle);events.clear();
        bool result=true;
        if(family!=1)result=PlaceAssetReference(reference,id,name,kind,parent,origin,*state,env);
        if(family!=0)DestroyAssetReference(reference,*state,env);
        checks+=4;
        if(result!=expectedResult || memory!=expectedMemory || *bundleSlot!=expectedBundle || events!=expectedEvents) {
            std::printf("FAIL asset reference%u family%u id%llx mutation%u result%d/%d memory%d bundle%d order%d\n",
                c,family,(unsigned long long)id,mutation,result,expectedResult,memory!=expectedMemory,*bundleSlot!=expectedBundle,events!=expectedEvents);
            for(size_t i=0;i<memory.size();++i)if(memory[i]!=expectedMemory[i])std::printf("+%zx:%02x/%02x\n",i,memory[i],expectedMemory[i]);
            return 1;
        }
        failed+=!result;aliases+=reference==record||reference==record+8;chains+=family==2;
        bool releaseSeen=false;
        for(const auto& event:events) {bundles+=event.kind==2;ordinary+=event.kind==4;released+=event.kind==3||event.kind==5;releaseSeen|=event.kind==3||event.kind==5;}
        stale+=family==1&&!releaseSeen;
    }
    if(!bundles||!ordinary||!failed||!released||!stale||!aliases||!chains)return 1;
    std::printf("Asset reference original:150000 roots/%llu whole-state/result/order checks0;bundle%llu ordinary%llu failed%llu released%llu stale%llu aliases%llu chains%llu\n",
        (unsigned long long)checks,(unsigned long long)bundles,(unsigned long long)ordinary,(unsigned long long)failed,
        (unsigned long long)released,(unsigned long long)stale,(unsigned long long)aliases,(unsigned long long)chains);
}
