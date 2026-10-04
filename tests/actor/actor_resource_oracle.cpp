//Original UID slot/find +28a7760/29618e0; only required last-owner dispatch295f610/vf26 is controlled.
#include "msm2/actor.h"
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

using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t randomState=0x4173736574526566;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
sigjmp_buf nativeFault;
void Division(int) {siglongjmp(nativeFault,1);}
struct Fault {};
alignas(8) std::array<uint8_t,256> manager,savedManager,expectedManager;
alignas(8) std::array<uint8_t,8192> storage,savedStorage,expectedStorage;
uint32_t* debug;
unsigned mutation;
struct Event {
    unsigned kind;void* owner;void* record;uint32_t debug;
    std::array<uint8_t,256> manager;
    std::array<uint8_t,64> resource;
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Services final : UidMapServices,AssetServices {
    [[noreturn]] void DivisionFault() override {throw Fault{};}
    void EventAt(unsigned kind,void* owner,void* record) {
        Event event{kind,owner,record,*debug,manager,{}};
        std::memcpy(event.resource.data(),record,event.resource.size());events.push_back(event);
    }
    void LastOwner(void* owner,void* record) override {
        EventAt(0,owner,record);auto* b=static_cast<uint8_t*>(record);
        if(mutation&1) {Write<uint32_t>(b+4,19);b[0]=0;}
        if(mutation&2) {Write(manager.data()+0x40,storage.data()+512);Write<uint64_t>(manager.data()+0x48,64);}
        if(mutation&4)*debug^=1;
    }
    void FinishRelease(void* owner,void* record) override {
        EventAt(1,owner,record);static_cast<uint8_t*>(record)[3]^=0x41;
    }
} services;
void MSABI LastOwner(void* owner,void* record) {services.LastOwner(owner,record);}
void MSABI FinishRelease(void* owner,void* record) {services.FinishRelease(owner,record);}
}
int main() {
    struct sigaction handler{};handler.sa_handler=Division;sigemptyset(&handler.sa_mask);
    if(sigaction(SIGFPE,&handler,nullptr))return 1;
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto slot=reinterpret_cast<int32_t(MSABI*)(const void*,uint64_t)>(exe.at(0x30942e0));
    const auto find=reinterpret_cast<void*(MSABI*)(const void*,uint64_t)>(exe.at(0x3093c20));
    const auto lookup=reinterpret_cast<void*(MSABI*)(const void*,uint64_t)>(exe.at(0x28a7760));
    const auto release=reinterpret_cast<bool(MSABI*)(void*,void*)>(exe.at(0x29618e0));
    debug=&exe.ref<uint32_t>(0xc1b108c);
    std::array<uint64_t,27> vtable{};vtable[26]=reinterpret_cast<uint64_t>(&LastOwner);
    exe.patch_jump(0x295f610,reinterpret_cast<void*>(&FinishRelease));
    uint64_t checks=0,hits=0,empty=0,faults=0,lastOwners=0,underflows=0,invalid=0;
    for(unsigned c=0;c<120000;++c) {
        const unsigned family=c%3;Dirty(manager.data(),manager.size());Dirty(storage.data(),storage.size());
        auto* map=manager.data()+8;auto* keys=reinterpret_cast<uint64_t*>(storage.data());auto* rows=storage.data()+2048;
        const uint32_t capacity=16+2*uint32_t(Random()%24),entry=4*(1+c%4);
        std::memset(keys,0,capacity*8);
        for(uint32_t i=0;i<capacity/2;++i) {
            uint64_t key=Random();if(!key)key=1;
            const uint64_t product=key*0x9e3779b1;uint32_t index=(uint32_t(product)^uint32_t(product>>32))%capacity;
            while(keys[index])index=(index+1)%capacity;
            keys[index]=key;Write<uint32_t>(rows+index*entry,c%23==0?UINT32_MAX:i);
        }
        uint32_t occupied=uint32_t(Random()%capacity);while(!keys[occupied])occupied=(occupied+1)%capacity;
        const uint64_t key=c%7==0?0:c%5==0?Random():keys[occupied];
        Write(map,keys);Write(map+8,rows);Write(map+0x14,capacity);Write(map+0x20,entry);
        Write(manager.data()+0x40,storage.data()+4096);Write<uint64_t>(manager.data()+0x48,c%31==0?UINT64_MAX:64);
        if(c%13==0)Write<uint32_t>(map+0x14,0);
        if(family && c%11==0)Write<void*>(map,nullptr);
        savedManager=manager;savedStorage=storage;
        volatile uint64_t expectedResult=0;volatile bool expectedFault=false;
        if(sigsetjmp(nativeFault,1))expectedFault=true;
        else if(family==0)expectedResult=uint32_t(slot(map,key));
        else if(family==1)expectedResult=reinterpret_cast<uintptr_t>(find(map,key));
        else expectedResult=reinterpret_cast<uintptr_t>(lookup(manager.data(),key));
        expectedManager=manager;expectedStorage=storage;manager=savedManager;storage=savedStorage;
        uint64_t actualResult=0;bool actualFault=false;
        try {
            if(family==0)actualResult=uint32_t(UidSlot(map,key,services));
            else if(family==1)actualResult=reinterpret_cast<uintptr_t>(FindUidMap(map,key,services));
            else actualResult=reinterpret_cast<uintptr_t>(LookupAssetRecord(manager.data(),key,services));
        }catch(const Fault&) {actualFault=true;}
        checks+=4;
        if(actualResult!=expectedResult || actualFault!=expectedFault || manager!=expectedManager || storage!=expectedStorage) {
            std::printf("FAIL asset lookup%u family%u result%llx/%llx fault%d/%d\n",c,family,(unsigned long long)actualResult,(unsigned long long)expectedResult,actualFault,bool(expectedFault));return 1;
        }
        faults+=actualFault;hits+=!actualFault&&(family==0?int32_t(actualResult)>=0:actualResult!=0);empty+=!key;
    }
    constexpr int32_t counts[]{0,1,2,3,-1,INT32_MIN,INT32_MAX};
    for(unsigned c=0;c<80000;++c) {
        Dirty(manager.data(),manager.size());Dirty(storage.data(),storage.size());
        const uint64_t stride=64+16*(c%5);const int32_t capacity=c%31==0?-1:24;
        auto* base=storage.data()+1024;uint8_t* record=base+(c%20)*stride;
        Write(manager.data(),vtable.data());Write(manager.data()+0x40,c%19==0?nullptr:base);
        Write(manager.data()+0x48,stride);Write(manager.data()+0x68,capacity);
        if(c%11==0)record=base-64;
        if(c%17==0)record=base+24*stride;
        if(c%13==0)record=nullptr;
        if(record) {record[0]=c%7==0?0:1;Write(record+4,counts[(c/7)%std::size(counts)]);}
        *debug=c%5;const uint32_t savedDebug=*debug;mutation=c%8;
        savedManager=manager;savedStorage=storage;events.clear();
        const bool expected=release(manager.data(),record);const auto expectedEvents=events;const uint32_t expectedDebug=*debug;
        expectedManager=manager;expectedStorage=storage;manager=savedManager;storage=savedStorage;*debug=savedDebug;events.clear();
        const bool actual=ReleaseAsset(manager.data(),record,*debug,services);checks+=5;
        if(actual!=expected || manager!=expectedManager || storage!=expectedStorage || *debug!=expectedDebug || events!=expectedEvents) {
            std::printf("FAIL asset release%u result%d/%d manager%d storage%d debug%d events%zu/%zu\n",c,actual,expected,manager!=expectedManager,storage!=expectedStorage,*debug!=expectedDebug,events.size(),expectedEvents.size());return 1;
        }
        lastOwners+=events.size()==2;
        underflows+=record&&Read<int32_t>(savedStorage.data()+(record-storage.data())+4)<=0;
        invalid+=!record||!actual;
    }
    if(!hits || !empty || !faults || !lastOwners || !underflows || !invalid)return 1;
    std::printf("actor asset original: 120000 raw-slot/find/manager lookup +80000 release roots/%llu whole-state-result-fault-order checks0;hits%llu key0%llu DIV%llu lastowners%llu underflow%llu invalid%llu\n",
        (unsigned long long)checks,(unsigned long long)hits,(unsigned long long)empty,(unsigned long long)faults,(unsigned long long)lastOwners,(unsigned long long)underflows,(unsigned long long)invalid);
}
