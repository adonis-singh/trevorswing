// Original manager/UID/bitmap teardown roots intact; only Cancel, Remove and FreeUid are controlled services.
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
void Require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
uint64_t rng=0x4163746f724c6966;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N> void Dirty(std::array<uint8_t,N>& bytes) {
    for(size_t i=0;i<N;i+=8)Write(bytes.data()+i,Random());
}
struct State {
    alignas(16) std::array<uint8_t,0x140> manager;
    alignas(16) std::array<uint8_t,0x4000> records;
    alignas(16) std::array<uint8_t,0x8000> backing;
    bool operator==(const State&)const=default;
} state;
struct Event {
    uint32_t kind;uintptr_t owner,allocation;uint8_t force;
    std::array<uint8_t,0x140> manager;
    std::array<uint8_t,64> record;
    bool operator==(const Event&)const=default;
};
struct Env final : AssetManagerLifecycleServices {
    unsigned trial=0,cancels=0,removes=0,frees=0;
    std::vector<Event> events;
    [[noreturn]] void DivisionFault() override {std::abort();}
    void* AllocateUid(void*,uint64_t,const char*,uint32_t) override {std::abort();}
    void Start(unsigned value) {trial=value;cancels=removes=frees=0;events.clear();}
    void Record(uint32_t kind,void* owner,void* allocation,uint8_t force,bool payload) {
        Event event{};event.kind=kind;event.owner=uintptr_t(owner);event.allocation=uintptr_t(allocation);event.force=force;
        event.manager=state.manager;
        if(payload) {
            const uintptr_t base=uintptr_t(state.records.data()),at=uintptr_t(allocation);
            Require(at>=base&&at+event.record.size()<=base+state.records.size(),"record cursor escaped fixture storage");
            std::memcpy(event.record.data(),allocation,event.record.size());
        }
        events.push_back(event);
    }
    void Cancel(void* manager,void* record,uint8_t force) override {
        Record(1,manager,record,force,true);++cancels;
        Require(manager==state.manager.data()&&force==1,"cancellation owner/force changed");
        auto* out=static_cast<uint8_t*>(record);
        Write<uint32_t>(out+4,Read<uint32_t>(out+4)+uint32_t(0x9e3779b9u*cancels));
        if(trial%3==0) {
            // Real callbacks can republish the base; the in-flight cursor remains retained by the parent.
            Write(state.manager.data()+0x40,state.records.data()+0x2800);
            Write<int32_t>(state.manager.data()+0x70,cancels==1?int32_t(trial%9):int32_t(cancels-2));
        }
        if(trial%7==0)Write<uint32_t>(state.manager.data()+0x18,cancels&1); // Live UID used count.
    }
    void Remove(void* manager,void* record,uint8_t force) override {
        Record(2,manager,record,force,true);++removes;
        Require(manager==state.manager.data()&&force==1,"removal owner/force changed");
        auto* out=static_cast<uint8_t*>(record);out[3]^=uint8_t(0x81+removes);
        if(trial%5==0) {
            constexpr uint64_t strides[]{0,1,0x30,0x90,UINT64_MAX};
            Write(state.manager.data()+0x48,strides[(trial+removes)%std::size(strides)]);
        }
        if(trial%11==0)Write<int32_t>(state.manager.data()+0x70,removes==1?2:-1);
        if(trial%13==0)Write<int32_t>(state.manager.data()+0x68,removes==1?64:0); // Live bitmap capacity.
        Require(removes<32,"fixture failed to bound native record walk");
    }
    void FreeUid(void* heap,void* allocation) override {
        Record(3,heap,allocation,0,false);++frees;
        // Model a reached provider's state writes without replacing the original destructor/clear parent.
        Write<uint64_t>(state.manager.data()+0x38,0xfeed1000+trial);
        Write<uint64_t>(state.manager.data()+0x28,0xcafe2000+trial);
        Write<uint64_t>(state.manager.data()+0x110,0xdead3000+trial);
        std::memset(state.backing.data()+0x3000,0x5a+trial%128,64);
    }
} env;
void MSABI Cancel(void* owner,void* record,uint8_t force) {env.Cancel(owner,record,force);}
void MSABI Remove(void* owner,void* record,uint8_t force) {env.Remove(owner,record,force);}
void MSABI FreeUid(void* heap,void* allocation) {env.FreeUid(heap,allocation);}

void Prepare(unsigned trial) {
    Dirty(state.manager);Dirty(state.records);Dirty(state.backing);
    auto* owner=state.manager.data();auto* map=owner+8;auto* bitmap=owner+0x50;
    Write(owner+0x40,state.records.data()+0x1000);
    constexpr uint64_t strides[]{0,1,0x30,0x90,UINT64_MAX};
    Write(owner+0x48,strides[trial%std::size(strides)]);
    constexpr int32_t highest[]{INT32_MIN,-1,0,1,7,15};
    Write(owner+0x70,highest[trial%std::size(highest)]);
    if(trial%3==0&&trial%17==0)Write<int32_t>(owner+0x70,INT32_MAX); // First Cancel shrinks the live limit.
    const uint32_t slots=4+uint32_t(trial%61),width=uint32_t(trial%17);
    Write(map,trial%19==0?nullptr:state.backing.data()+0x1000);
    Write(map+8,trial%23==0?nullptr:state.backing.data()+0x1800);
    Write<uint32_t>(map+0x10,trial%4==0?0:1+uint32_t(trial%7));
    Write(map+0x14,slots);Write(map+0x20,width);
    Write<void*>(map+0x30,trial%2==0?nullptr:owner+0x120);
    if(trial%29==0) { // UID fills may overlap retained manager fields and each other.
        Write(map,owner+0xb8);Write(map+8,owner+0xf8);Write<uint32_t>(map+0x14,4);Write<uint32_t>(map+0x20,8);
    } else if(trial%31==0)Write(map+8,state.backing.data()+0x1008);
    constexpr int32_t capacities[]{0,1,63,64,65,4095,4096,4097,65535};
    Write(bitmap,state.backing.data());Write(bitmap+8,state.backing.data()+0x100);
    Write(bitmap+0x10,state.backing.data()+0x200);
    Write(bitmap+0x18,capacities[trial%std::size(capacities)]);
    if(trial%37==0) { // Zero-count branches must not dereference invalid retained storage identities.
        Write<uint32_t>(map+0x10,0);Write<int32_t>(bitmap+0x18,0);
        if(trial%7!=0&&trial%13!=0) {
            Write(map,reinterpret_cast<void*>(uintptr_t(1)));Write(map+8,reinterpret_cast<void*>(uintptr_t(3)));
            Write(bitmap,reinterpret_cast<void*>(uintptr_t(5)));Write(bitmap+8,reinterpret_cast<void*>(uintptr_t(7)));
            Write(bitmap+0x10,reinterpret_cast<void*>(uintptr_t(9)));
        }
    }
}
}
int main() {
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    struct Root {uint32_t rva,bytes;};
    constexpr Root roots[]{{0x295f230,0x2b},{0x28a7360,0x26},{0x2961cc0,0xa0},{0x2961ef0,0x80},
        {0x3093aa0,0x34},{0x3096d90,0x56},{0x312b810,0x97},{0x312b440,0x1c},{0x3093330,3}};
    std::vector<std::vector<uint8_t>> source;
    for(auto root:roots)source.emplace_back(exe.at(root.rva),exe.at(root.rva)+root.bytes);
    exe.patch_jump(0x29619e0,reinterpret_cast<void*>(&Cancel));
    exe.patch_jump(0x295fc40,reinterpret_cast<void*>(&Remove));
    exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&FreeUid));
    using Original=void(MSABI*)(void*);
    const std::array<Original,5> original{
        reinterpret_cast<Original>(exe.at(0x2961cc0)),reinterpret_cast<Original>(exe.at(0x2961ef0)),
        reinterpret_cast<Original>(exe.at(0x28a7360)),reinterpret_cast<Original>(exe.at(0x295f230)),
        reinterpret_cast<Original>(exe.at(0x3093aa0))};
    uint64_t checks=0,calls=0,cancels=0,removes=0,frees=0,bytes=0,empty=0;
    for(unsigned operation=0;operation<original.size();++operation) {
        for(unsigned trial=0;trial<6000;++trial) {
            Prepare(trial);const State saved=state;env.Start(trial);
            original[operation](operation==4?state.manager.data()+8:state.manager.data());
            ++calls;cancels+=env.cancels;removes+=env.removes;frees+=env.frees;empty+=env.events.empty();
            const State expected=state;const auto events=env.events;
            const std::array<unsigned,3> counts{env.cancels,env.removes,env.frees};
            state=saved;env.Start(trial);
            switch(operation) {
            case 0:ClearAssetManagerRecords(state.manager.data(),env);break;
            case 1:ShutdownAssetStorage(state.manager.data(),env);break;
            case 2:ShutdownActorAssetManager(state.manager.data(),env);break;
            case 3:DestroyAssetManagerBase(state.manager.data(),exe.at(0x5d21080));break;
            case 4:DestroyUidMap(state.manager.data()+8,env);break;
            }
            checks+=6;bytes+=state.manager.size()+state.records.size()+state.backing.size();
            if(state!=expected||env.events!=events||counts!=std::array<unsigned,3>{env.cancels,env.removes,env.frees}) {
                std::printf("FAIL operation%u trial%u header%d records%d backing%d events%d counts%u/%u,%u/%u,%u/%u\n",
                    operation,trial,state.manager!=expected.manager,state.records!=expected.records,state.backing!=expected.backing,
                    env.events!=events,env.cancels,counts[0],env.removes,counts[1],env.frees,counts[2]);
                for(size_t i=0;i<state.manager.size();++i)if(state.manager[i]!=expected.manager[i])
                    std::printf("manager+%zx %02x/%02x\n",i,state.manager[i],expected.manager[i]);
                return 1;
            }
        }
    }
    for(size_t i=0;i<std::size(roots);++i) {
        Require(!std::memcmp(source[i].data(),exe.at(roots[i].rva),source[i].size()),"original root/helper bytes changed");++checks;
    }
    std::printf("Actor manager lifecycle:%llu original roots/%llu whole-state-payload-order checks0/%llu compared bytes; Cancel%llu Remove%llu free%llu empty%llu; 9 original manager/UID/bitmap bodies intact, installed UCRT; required cancellation/removal/heap responses controlled, no runtimeActor claim\n",
        (unsigned long long)calls,(unsigned long long)checks,(unsigned long long)bytes,(unsigned long long)cancels,
        (unsigned long long)removes,(unsigned long long)frees,(unsigned long long)empty);
}
