// Intact pool/slab/free-list/page parents; controlled OS storage responses, actual thread identity.
#include "msm2/pool.h"
#include "tse/platform_sync.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace msm2::pool;
#define MSABI __attribute__((ms_abi))
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
void Require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
struct Event {unsigned kind;void* pointer;uint64_t bytes;uint32_t first,second;bool operator==(const Event&)const=default;};
alignas(4096) std::array<uint8_t,0x40000> storage;
struct Services final : Env {
    std::vector<Event> events;
    void* AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) override {
        Require(bytes<=storage.size(),"native storage request exceeds oracle backing");
        Require(type==0x2000 || type==0x1000,"unexpected native page operation");
        Require(!address || address==storage.data(),"native page address differs");
        events.push_back({0,address,bytes,type,protection});return address?address:storage.data();
    }
    int32_t FreeVirtual(void* address,uint64_t bytes,uint32_t type) override {
        Require(address==storage.data() && !bytes && type==0x8000,"native release contract differs");
        events.push_back({1,address,bytes,type,0});return 1;
    }
    uint32_t LastError() override {throw std::runtime_error("unexpected page failure");}
    void ReserveFailure(uint32_t,const char*,uint32_t) override {throw std::runtime_error("unexpected reserve failure");}
    void DecommitFailure(void*,uint32_t,uint32_t) override {throw std::runtime_error("unexpected decommit failure");}
    void ReleaseFailure(void*,uint32_t) override {throw std::runtime_error("unexpected release failure");}
    uint32_t ThreadId() override {events.push_back({2,nullptr,0,0,0});return tse::PlatformSync::threadId();}
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("unexpected native division fault");}
} services;
void* MSABI AllocateVirtual(void* p,uint64_t bytes,uint32_t type,uint32_t protection) {return services.AllocateVirtual(p,bytes,type,protection);}
int32_t MSABI FreeVirtual(void* p,uint64_t bytes,uint32_t type) {return services.FreeVirtual(p,bytes,type);}
uint32_t MSABI ThreadId() {return services.ThreadId();}
uint32_t randomState=0x84293731;
uint32_t Random() {randomState=randomState*1664525u+1013904223u;return randomState;}
template<class T> void Dirty(T& value) {for(auto& byte:std::span<uint8_t>(reinterpret_cast<uint8_t*>(&value),sizeof value))byte=uint8_t(Random()>>24);}
uint64_t checks,roots,bytesCompared,failures,releases,reuses,interiorSizes;
void Same(const char* kind,const void* a,const void* b,size_t size) {
    if(std::memcmp(a,b,size)) {
        const auto* first=static_cast<const uint8_t*>(a);const auto* second=static_cast<const uint8_t*>(b);
        size_t offset=0;while(offset<size && first[offset]==second[offset])++offset;
        throw std::runtime_error(std::string(kind)+" differs at byte "+std::to_string(offset)+
            " original="+std::to_string(first[offset])+" port="+std::to_string(second[offset]));
    }
    ++checks;bytesCompared+=size;
}
void Order(const std::vector<Event>& expected) {Require(expected==services.events,"native service order/arguments differ");++checks;}
}
int main() {
    try {
        const auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
        exe.set_import("kernel32.dll!VirtualAlloc",reinterpret_cast<void*>(&AllocateVirtual));
        exe.set_import("kernel32.dll!VirtualFree",reinterpret_cast<void*>(&FreeVirtual));
        exe.set_import("kernel32.dll!GetCurrentThreadId",reinterpret_cast<void*>(&ThreadId));
        const auto init=reinterpret_cast<void(MSABI*)(Header*,uint64_t,const uint16_t*,int64_t,uint32_t,const char*,uint32_t)>(exe.at(0x31323b0));
        const auto allocate=reinterpret_cast<void*(MSABI*)(Header*,uint64_t)>(exe.at(0x3132850));
        const auto free=reinterpret_cast<bool(MSABI*)(Header*,void*)>(exe.at(0x31329a0));
        const auto size=reinterpret_cast<uint64_t(MSABI*)(const Header*,const void*)>(exe.at(0x31322f0));
        const auto destroy=reinterpret_cast<void(MSABI*)(Header*)>(exe.at(0x31322b0));
        const auto listInit=reinterpret_cast<void(MSABI*)(void*,void*,uint32_t,uint32_t)>(exe.at(0x312bb00));
        const auto listAllocate=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x312b920));
        const auto listFree=reinterpret_cast<void(MSABI*)(void*,void*)>(exe.at(0x312b9c0));
        const auto listReset=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x312b9a0));
        const auto reset=reinterpret_cast<void(MSABI*)(Header*)>(exe.at(0x3132740));
        const uint64_t quantum=exe.ref<uint64_t>(0x837c930);
        const std::array<uint16_t,16> sizes{16,32,48,64,80,96,128,160,256,320,384,512,768,1024,2048,4096};
        const std::array<uint32_t,8> flags{0,0x4000,0x8000,0x10000,0xc000,0x18000,0x14000,0x1c000};
        Header h;
        for(unsigned trial=0;trial<64;++trial) {
            Dirty(h);auto saved=h;reset(&h);const auto expectedReset=h;h=saved;Reset(h);Same("pool reset",&expectedReset,&h,sizeof h);++roots;
            Dirty(h);Dirty(storage);saved=h;auto before=storage;
            const uint64_t budget=0x8000+(trial%8)*0x1000;
            const uint32_t exponent=trial%3?12:13;
            const uint32_t count=trial==0?0:uint32_t(sizes.size());
            services.events.clear();init(&h,budget,sizes.data(),count,exponent,"DynamicHeap",flags[trial%flags.size()]);
            const auto expected=h;auto payload=storage;auto order=services.events;
            h=saved;storage=before;services.events.clear();
            Initialize(h,budget,sizes.data(),count,exponent,"DynamicHeap",flags[trial%flags.size()],quantum,services);
            Same("pool init",&expected,&h,sizeof h);Same("pool init backing",payload.data(),storage.data(),storage.size());Order(order);++roots;
            std::vector<void*> live;
            for(unsigned step=0;count && step<1024;++step) {
                saved=h;before=storage;services.events.clear();
                const bool releasing=!live.empty() && (step>768 || step%3==2);
                const uint64_t request=step<64?4096:step%37==0?4097:1+Random()%4096;
                const size_t entry=live.empty()?0:Random()%live.size();
                void* pointer=releasing?live[entry]:nullptr;
                void* answer=nullptr;bool released=false;
                if(releasing)released=free(&h,pointer);else answer=allocate(&h,request);
                const auto expectedState=h;payload=storage;order=services.events;
                h=saved;storage=before;services.events.clear();
                if(releasing)Require(Free(h,pointer,services)==released,"pool free return differs");
                else Require(Allocate(h,request,services)==answer,"pool allocation pointer differs");
                ++checks;
                Same("pool operation",&expectedState,&h,sizeof h);Same("pool payload",payload.data(),storage.data(),storage.size());Order(order);++roots;
                if(releasing) {Require(released,"retained allocation was rejected");live.erase(live.begin()+entry);++releases;}
                else if(answer) {live.push_back(answer);std::memset(answer,uint8_t(step),size(&h,answer));reuses+=step>=64;}
                else ++failures;
                for(const void* p:{pointer,answer,static_cast<void*>(storage.data()),static_cast<void*>(nullptr)}) {
                    Require(Size(h,p)==size(&h,p),"pool allocation size differs");++checks;++roots;
                }
                if(answer) {const auto* interior=static_cast<const uint8_t*>(answer)+1;Require(Size(h,interior)==size(&h,interior),"native slab interior size differs");++checks;++roots;++interiorSizes;}
            }
            for(void* pointer:live) {
                saved=h;before=storage;services.events.clear();const bool expectedResult=free(&h,pointer);
                const auto expectedState=h;payload=storage;order=services.events;
                h=saved;storage=before;services.events.clear();Require(Free(h,pointer,services)==expectedResult,"retained cleanup differs");++checks;
                Same("pool cleanup",&expectedState,&h,sizeof h);Same("pool cleanup backing",payload.data(),storage.data(),storage.size());Order(order);++roots;++releases;
            }
            for(void* pointer:{static_cast<void*>(nullptr),static_cast<void*>(storage.data()),static_cast<void*>(storage.data()+storage.size())}) {
                saved=h;before=storage;services.events.clear();const bool expectedResult=free(&h,pointer);
                const auto expectedState=h;payload=storage;order=services.events;
                h=saved;storage=before;services.events.clear();Require(Free(h,pointer,services)==expectedResult,"out-of-pool free differs");++checks;
                Same("pool rejected free",&expectedState,&h,sizeof h);Same("pool rejected backing",payload.data(),storage.data(),storage.size());Order(order);++roots;
            }
            if(trial%4==0)Write(h.b,0xc,uint32_t(0)); //Explicit borrowed-header teardown branch.
            saved=h;before=storage;services.events.clear();destroy(&h);const auto destroyed=h;payload=storage;order=services.events;
            h=saved;storage=before;services.events.clear();Destroy(h,services);
            Same("pool teardown",&destroyed,&h,sizeof h);Same("pool teardown backing",payload.data(),storage.data(),storage.size());Order(order);++roots;
        }
        FreeList list;
        for(unsigned trial=0;trial<256;++trial) {
            Dirty(list);auto saved=list;listReset(&list);const auto cleared=list;list=saved;ResetFreeList(&list);Same("free list reset",&cleared,&list,sizeof list);++roots;
            Dirty(list);saved=list;services.events.clear();listInit(&list,storage.data(),32,16+8*(trial%4));
            const auto initialized=list;auto order=services.events;list=saved;services.events.clear();
            InitializeFreeList(&list,storage.data(),32,16+8*(trial%4),services);Same("free list init",&initialized,&list,sizeof list);Order(order);++roots;
            const uint64_t thread=tse::PlatformSync::threadId();Write(list.b,0x20,trial%3==0?uint64_t(0):trial%3==1?thread:thread+1);
            std::vector<void*> live;
            for(unsigned step=0;step<128;++step) {
                saved=list;auto before=storage;services.events.clear();
                const bool freeing=step%4==3;
                void* pointer=freeing&&!live.empty()?live.back():step%7==0?
                    reinterpret_cast<void*>(uintptr_t(storage.data())-0x10):storage.data()+storage.size();
                void* answer=nullptr;if(freeing)listFree(&list,pointer);else answer=listAllocate(&list);
                const auto expected=list;const auto payload=storage;order=services.events;
                list=saved;storage=before;services.events.clear();
                if(freeing)ReleaseFreeList(&list,pointer,services);
                else {Require(AllocateFreeList(&list,services)==answer,"free list pointer differs");++checks;}
                Same("free list operation",&expected,&list,sizeof list);Same("free list backing",payload.data(),storage.data(),storage.size());Order(order);++roots;
                if(freeing&&!live.empty())live.pop_back();else if(answer)live.push_back(answer);
            }
        }
        Require(failures && releases && reuses && interiorSizes,"pool lifecycle branch coverage missing");
        std::printf("small pool: %llu original roots/%llu whole-state/payload/order/result checks0/%llu compared bytes;64 retained pool lifecycles,256 free-list chains,%llu releases/%llu exhausted-or-large/%llu reused/%llu interior sizes;actual thread IDs,OS storage responses controlled,no runtime Actor claim\n",
            (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)bytesCompared,(unsigned long long)releases,
            (unsigned long long)failures,(unsigned long long)reuses,(unsigned long long)interiorSizes);
    } catch(const std::exception& error) {std::fprintf(stderr,"pool oracle failure: %s\n",error.what());return 1;}
}
