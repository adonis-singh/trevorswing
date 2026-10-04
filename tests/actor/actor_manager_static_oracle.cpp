// Original24ec80/30932d0/28a74a0 intact; only required CRT registration controlled.
#include "msm2/actor.h"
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
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
void Require(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
uint64_t rng=0xa82a9836bed03591;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N> void Fill(std::array<uint8_t,N>& bytes) {for(auto& value:bytes)value=uint8_t(Random());}
struct Event {void* callback;void* manager;std::array<uint8_t,0x140> state;};
struct Env : ActorAssetManagerStaticServices {
    int32_t response;
    Event event;
    int32_t RegisterDestructor(void* callback,void* manager) override {
        event.callback=callback;event.manager=manager;std::memcpy(event.state.data(),manager,event.state.size());return response;
    }
};
Env* active;
void* nativeManager;
int32_t MSABI Register(void* callback) {return active->RegisterDestructor(callback,nativeManager);}

// Jump into the original descriptor step with its actual surrounding register
// contract. Only success/failure return boundaries are cropped, not its body.
__attribute__((noinline)) int32_t RegistrationStep(uint64_t entry,uint32_t mask,uint64_t image) {
    int32_t result;
    asm volatile("mov %%rdi,%%r11\n\tmov %%esi,%%ebx\n\tmov %%rdx,%%r14\n\t"
        "mov %%rsp,%%r12\n\tand $-16,%%rsp\n\tsub $32,%%rsp\n\t"
        "lea 1f(%%rip),%%r13\n\tjmp *%%r11\n\t1: mov %%r12,%%rsp"
        : "=a"(result),"+D"(entry),"+S"(mask),"+d"(image) :
        : "rbx","rbp","rcx","r8","r9","r10","r11","r12","r13","r14","r15",
          "xmm0","xmm1","xmm2","xmm3","xmm4","xmm5","memory","cc");
    return result;
}
struct InitializeEvent {
    void* callback;void* manager;int32_t capacity;uint8_t kind;const void* description;
    bool operator==(const InitializeEvent&)const=default;
};
struct RegistrationEnv : AssetManagerRegistrationServices {
    unsigned calls=0,failureAt=0;
    uint8_t* entries=nullptr;
    std::vector<InitializeEvent> events;
    bool Initialize(void* callback,void* manager,int32_t capacity) override;
} registration;
bool MSABI InitializeManager(void* manager,int32_t capacity) {
    return registration.Initialize(reinterpret_cast<void*>(&InitializeManager),manager,capacity);
}
bool RegistrationEnv::Initialize(void* callback,void* manager,int32_t capacity) {
    auto* bytes=static_cast<uint8_t*>(manager);
    const uint8_t kind=bytes[0x7a];
    events.push_back({callback,manager,capacity,kind,Read<const void*>(bytes+0x80)});
    ++calls;
    Write<uint16_t>(bytes+0x78,uint16_t(capacity)^uint16_t(calls*173));
    // Native registration must publish after, and retain callback writes before,
    // its return. The policy pass reads the live config, not a captured copy.
    auto* descriptor=entries+uint64_t(kind)*32;
    descriptor[0x18]=0x67;
    Read<uint8_t*>(descriptor+0x10)[4]^=uint8_t(calls);
    return calls!=failureAt;
}
}
int main() {
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    exe.patch_jump(0x50678b8,reinterpret_cast<void*>(&Register));
    using Ctor=int32_t(MSABI*)();
    using MapCtor=void*(MSABI*)(void*);
    using Immediate=bool(MSABI*)(void*,void*,uint32_t);
    const auto nativeCtor=reinterpret_cast<Ctor>(exe.at(0x24ec80));
    const auto nativeMap=reinterpret_cast<MapCtor>(exe.at(0x30932d0));
    const auto nativeImmediate=reinterpret_cast<Immediate>(exe.at(0x28a74a0));
    nativeManager=exe.at(0x9efbfa0);
    uint64_t checks=0;
    // Independent real caller-scope storage; only its opaque address changes.
    std::array<uint64_t,4> initializerScope;
    Env services;active=&services;
    for(unsigned trial=0;trial<20000;++trial) {
        std::array<uint8_t,0x38> map;Fill(map);auto expected=map;
        Require(nativeMap(expected.data())==expected.data(),"original UID constructor result");
        Require(ConstructUidMap(map.data())==map.data()&&map==expected,"UID constructor whole retained state differs");checks+=2;
    }
    for(unsigned trial=0;trial<5000;++trial) {
        alignas(16) std::array<uint8_t,0x140> manager;Fill(manager);
        for(auto& word:initializerScope)word=Random();
        std::memcpy(nativeManager,manager.data(),manager.size());
        services.response=std::bit_cast<int32_t>(uint32_t(Random()));
        const int32_t original=nativeCtor();
        const auto originalEvent=services.event;
        ActorAssetManagerStatic data{exe.at(0x5d20f70),exe.at(0x28a74a0),exe.at(0x528f9f0),initializerScope.data()};
        const int32_t actual=ConstructActorAssetManager(manager.data(),data,services);
        auto expected=originalEvent.state;
        Require(Read<void*>(expected.data())==data.vtable&&Read<void*>(expected.data()+0x108)==data.immediate,
            "installed constructor identities changed");checks+=2;
        Require(Read<void*>(expected.data()+0x110)!=nullptr,"original initializer home-slot absent");++checks;
        Write(expected.data()+0x110,data.initializerSlot); // Relocate only caller home-slot address.
        Require(actual==original&&original==services.response,"registration result changed");checks+=2;
        Require(manager==expected&&services.event.state==expected,"whole constructor state/registration order differs");checks+=2;
        Require(originalEvent.callback==data.destructor&&services.event.callback==data.destructor,
            "native destructor registration changed");checks+=2;
        Require(originalEvent.manager==nativeManager&&services.event.manager==manager.data(),"registration owner changed");checks+=2;
        const auto ignored=reinterpret_cast<void*>(Random());
        Require(nativeImmediate(ignored,nullptr,uint32_t(Random()))==ActorAssetImmediate(),"native immediate constant differs");++checks;
    }
    std::printf("Actor manager static:20000 original UID roots +5000 intact manager roots/%llu whole-state/result/order checks0; caller-slot address only relocated; immediate5000/0; required CRT registration controlled\n",
        static_cast<unsigned long long>(checks));

    // Retain every prior input and RNG draw; add the actual295dae0 registration
    // and policy steps over its installed25-descriptor table.
    auto* entries=exe.at(0x9efd0a0);registration.entries=entries;
    auto* slots=exe.at(0xbaa0dd0);
    const auto* descriptions=exe.at(0x5d28df0);
    const uint8_t success[]={0xb8,0xff,0xff,0xff,0xff,0x41,0xff,0xe5};
    const uint8_t failure[]={0x89,0xf0,0x41,0xff,0xe5};
    const uint8_t policyEnd[]={0x41,0xff,0xe5};
    std::memcpy(exe.at(0x295dbb1),success,sizeof success);
    std::memcpy(exe.at(0x295dc6d),failure,sizeof failure);
    std::memcpy(exe.at(0x295dd85),policyEnd,sizeof policyEnd);
    alignas(16) std::array<std::array<uint8_t,0x140>,25> managers;
    std::array<std::array<uint8_t,8>,25> configurations;
    const std::array<void*,1> vtable{reinterpret_cast<void*>(&InitializeManager)};
    uint64_t registrationChecks=0,failed=0,empty=0,positive=0,aliases=0;
    for(unsigned trial=0;trial<12000;++trial) {
        for(size_t i=0;i<managers.size();++i) {
            Fill(managers[i]);Fill(configurations[i]);
            Write(managers[i].data(),vtable.data());
            auto* descriptor=entries+i*32;
            descriptor[0]=uint8_t(i);descriptor[0x18]=uint8_t(Random());
            Write(descriptor+8,managers[i].data());
            const bool alias=(trial+i)%11==0;
            Write(descriptor+0x10,alias?managers[i].data()+0x78:configurations[i].data());aliases+=alias;
        }
        std::array<uint8_t,25*32> savedEntries;
        std::array<uint8_t,32*8> savedSlots;
        for(auto& byte:savedSlots)byte=uint8_t(Random());
        std::memcpy(slots,savedSlots.data(),savedSlots.size());
        std::memcpy(savedEntries.data(),entries,savedEntries.size());
        const auto savedManagers=managers;
        const auto savedConfigurations=configurations;
        const uint32_t mask=trial%31==0?0:trial%7==0?4:uint32_t(Random());
        const unsigned failureAt=trial%29;
        registration.calls=0;registration.failureAt=failureAt;registration.events.clear();
        const int32_t expected=RegistrationStep(exe.base+0x295db20,mask,exe.base);
        const auto expectedEvents=registration.events;
        const unsigned expectedCalls=registration.calls;
        const auto registeredManagers=managers;
        const auto registeredConfigurations=configurations;
        std::array<uint8_t,25*32> registeredEntries;
        std::array<uint8_t,32*8> registeredSlots;
        std::memcpy(registeredEntries.data(),entries,registeredEntries.size());
        std::memcpy(registeredSlots.data(),slots,registeredSlots.size());
        managers=savedManagers;configurations=savedConfigurations;
        std::memcpy(entries,savedEntries.data(),savedEntries.size());
        std::memcpy(slots,savedSlots.data(),savedSlots.size());
        registration.calls=0;registration.events.clear();
        const int32_t result=InitializeAssetManagerEntries(entries,slots,const_cast<uint8_t*>(descriptions),mask,registration);
        Require(result==expected&&registration.calls==expectedCalls,"registration result/call count differs");
        Require(registration.events==expectedEvents,"registration vf0 inputs/order differ");
        Require(managers==registeredManagers&&configurations==registeredConfigurations,"registration whole manager/config state differs");
        Require(std::memcmp(entries,registeredEntries.data(),registeredEntries.size())==0,"registration descriptor state differs");
        Require(std::memcmp(slots,registeredSlots.data(),registeredSlots.size())==0,"registration publication differs");registrationChecks+=6;
        failed+=result!=-1;empty+=mask==0;positive+=expectedCalls!=0;
        if(result==-1) {
            RegistrationStep(exe.base+0x295dc2f,mask,exe.base);
            const auto expectedPolicies=managers;
            managers=registeredManagers;
            ApplyAssetManagerKeepLoaded(entries,slots,mask);
            Require(managers==expectedPolicies,"native live KeepLoaded policy differs");++registrationChecks;
        }
    }
    Require(failed&&empty&&positive&&aliases,"registration edge coverage absent");
    std::printf("Actor manager registration:12000 original25-entry roots/%llu whole-state/result/order checks0; failures%llu empty%llu positive%llu config aliases%llu; required vf0 controlled; whole parent policies/workers remain required\n",
        static_cast<unsigned long long>(registrationChecks),static_cast<unsigned long long>(failed),
        static_cast<unsigned long long>(empty),static_cast<unsigned long long>(positive),static_cast<unsigned long long>(aliases));
}
