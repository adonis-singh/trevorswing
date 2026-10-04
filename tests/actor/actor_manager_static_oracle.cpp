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
}
