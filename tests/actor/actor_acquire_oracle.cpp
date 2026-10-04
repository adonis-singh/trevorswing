//Original2961000 +unpatched canonical UID lookup; all record creation/loader/manager services remain explicit boundaries.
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
uint64_t randomState=0x4173736574416371;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
alignas(8) std::array<uint8_t,512> manager,parentManager,savedManager,savedParent,expectedManager,expectedParent;
alignas(8) std::array<uint8_t,8192> memory,savedMemory,expectedMemory;
AssetAcquireState* state;
unsigned mutation;
bool rejected,deferred,createFails;
uint8_t* createdRecord;
struct Event {
    unsigned kind;uint64_t id,first,second;int32_t policy;std::string description,ownerName;
    std::array<uint8_t,512> manager,parent;
    std::array<uint8_t,8192> memory;
    void* filter;uint32_t sequence;uint8_t warning;
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Services final : AssetAcquireServices {
    [[noreturn]] void DivisionFault() override {std::abort();}
    void Log(unsigned kind,uint64_t id=0,uint64_t first=0,uint64_t second=0,int32_t policy=0,
             const char* description=nullptr,const char* ownerName=nullptr) {
        events.push_back({kind,id,first,second,policy,description?description:"<null>",ownerName?ownerName:"<null>",
            manager,parentManager,memory,state->filter,state->sequence,state->warnMissing});
    }
    bool Filter(void* callback,uint64_t id) override {
        Log(0,id,reinterpret_cast<uintptr_t>(callback));
        if(mutation&1) {
            const uint64_t product=id*0x9e3779b1;
            Write<uint64_t>(memory.data()+((uint32_t(product)^uint32_t(product>>32))%32)*8,0);
        }
        if(mutation&2) {const_cast<void*&>(state->filter)=nullptr;++state->sequence;}
        return rejected;
    }
    void* Manager(uint8_t kind) override {
        Log(1,kind);
        if(mutation&4)Write<uint64_t>(parentManager.data()+0x48,64);
        return parentManager.data();
    }
    void Activate(void* owner,void* record,uint8_t immediate) override {
        Log(2,immediate,reinterpret_cast<uintptr_t>(owner),reinterpret_cast<uintptr_t>(record));
        auto* b=static_cast<uint8_t*>(record);
        if(mutation&1) {b[0]=0;Write<uint32_t>(b+4,5);}
        if(mutation&2)Write<uint64_t>(b+0x20,0x1234);
        if(mutation&4)Write<int32_t>(b+0x2c,-1);
    }
    void* Create(void* owner,uint64_t id,const char* description,void* parent,void* origin,int32_t policy) override {
        Log(3,id,reinterpret_cast<uintptr_t>(parent),reinterpret_cast<uintptr_t>(origin),policy,description);
        if(owner!=manager.data())std::abort();
        if(mutation&1)Write(manager.data()+0x40,memory.data()+768);
        return createFails?nullptr:createdRecord;
    }
    bool Deferred(uint64_t id,uint32_t flags) override {
        Log(4,id,flags);
        if(mutation&2)const_cast<uint8_t&>(state->warnMissing)^=1;
        if(mutation&4)Write(memory.data()+4352+0x10,"mutated parent");
        return deferred;
    }
    void Missing(uint64_t id,const char* description,const char* ownerName) override {
        Log(5,id,0,0,0,description,ownerName);
        if(mutation&1)++state->sequence;
    }
    void BeginLoad(void* owner,void* record,uint32_t recordIndex,uint32_t force) override {
        Log(6,recordIndex,reinterpret_cast<uintptr_t>(owner),reinterpret_cast<uintptr_t>(record),force);
        static_cast<uint8_t*>(record)[3]^=0x42;
    }
    void Failed(void* owner,void* record) override {
        Log(7,0,reinterpret_cast<uintptr_t>(owner),reinterpret_cast<uintptr_t>(record));
        static_cast<uint8_t*>(record)[0]=3;
    }
} services;
bool MSABI Filter(uint64_t id) {return services.Filter(state->filter,id);}
void* MSABI Manager(uint32_t kind) {return services.Manager(uint8_t(kind));}
void MSABI Activate(void* owner,void* record,uint8_t immediate) {services.Activate(owner,record,immediate);}
void* MSABI Create(void* owner,void** out,uint64_t id,const char* description,void* parent,void* origin,int32_t policy) {
    *out=services.Create(owner,id,description,parent,origin,policy);return out;
}
bool MSABI Deferred(uint64_t id,uint32_t flags) {return services.Deferred(id,flags);}
void MSABI Missing(const char*,uint64_t id,const char* description,const char* ownerName) {services.Missing(id,description,ownerName);}
void MSABI BeginLoad(void* owner,void* record,uint32_t flags,uint32_t force) {services.BeginLoad(owner,record,flags,force);}
void MSABI Failed(void* owner,void* record) {services.Failed(owner,record);}
}
int main() {
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto acquire=reinterpret_cast<void*(MSABI*)(void*,uint64_t,void*,const char*,void*,void*,int32_t)>(exe.at(0x2961000));
    AssetAcquireState globals{exe.ref<void*>(0xbaa0ec8),exe.ref<uint32_t>(0xbaa0ed0),exe.ref<uint8_t>(0xc1431c1)};state=&globals;
    std::array<uint64_t,27> vtable{};vtable[23]=reinterpret_cast<uint64_t>(&Activate);
    exe.patch_jump(0x295d8b0,reinterpret_cast<void*>(&Manager));exe.patch_jump(0x295f800,reinterpret_cast<void*>(&Create));
    exe.patch_jump(0x2a41c50,reinterpret_cast<void*>(&Deferred));exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Missing));
    exe.patch_jump(0x2960500,reinterpret_cast<void*>(&BeginLoad));exe.patch_jump(0x295f4f0,reinterpret_cast<void*>(&Failed));
    constexpr uint64_t asset=0xa896ee61f3c11fb8;
    constexpr const char* descriptions[]{nullptr,"hero actor","*retained","","other actor"};
    uint64_t checks=0,residents=0,creates=0,activations=0,loads=0,failures=0,parentCalls=0,filters=0,wraps=0;
    for(unsigned c=0;c<50000;++c) {
        Dirty(manager.data(),manager.size());Dirty(parentManager.data(),parentManager.size());Dirty(memory.data(),memory.size());
        auto* map=manager.data()+8;auto* keys=reinterpret_cast<uint64_t*>(memory.data());
        std::memset(keys,0,32*8);
        const uint64_t product=asset*0x9e3779b1;const uint32_t keyIndex=(uint32_t(product)^uint32_t(product>>32))%32;
        const bool resident=c%3==0;keys[keyIndex]=resident?asset:0;
        Write(map,keys);Write(map+8,memory.data()+512);Write<uint32_t>(map+0x14,32);Write<uint32_t>(map+0x20,4);
        Write<uint32_t>(memory.data()+512+keyIndex*4,3);
        Write(manager.data(),vtable.data());Write(manager.data()+0x40,memory.data()+1024);
        Write<uint64_t>(manager.data()+0x48,128);Write<int32_t>(manager.data()+0x70,c%29==0?0:8);
        Write(manager.data()+0x88,memory.data()+6148);Write(manager.data()+0x90,memory.data()+6404);
        Write(manager.data()+0xa0,c%11==0?memory.data()+6144:memory.data()+6664);
        Write(parentManager.data()+0x40,memory.data()+4096);Write<uint64_t>(parentManager.data()+0x48,128);
        Write<int32_t>(parentManager.data()+0x70,8);Write(parentManager.data()+0x88,memory.data()+6916);
        auto* parent=c%5==0?nullptr:memory.data()+4352;
        Write(memory.data()+4352+0x10,"native parent");
        createdRecord=memory.data()+1408;createdRecord[0]=c%4;Write<int32_t>(createdRecord+4,int32_t(c%5)-2);
        Write<uint64_t>(createdRecord+0x20,c%7==0?0x4321:0);Write<int32_t>(createdRecord+0x2c,c%13==0?-1:0);
        const_cast<void*&>(globals.filter)=c%7==0?nullptr:reinterpret_cast<void*>(&Filter);
        globals.sequence=c%17==0?UINT32_MAX:uint32_t(Random());const_cast<uint8_t&>(globals.warnMissing)=c%2;
        rejected=c%13==0;deferred=c%4==0;createFails=c%19==0;mutation=c%8;
        void* consumer=reinterpret_cast<void*>(uintptr_t(0x123456+8*c));void* origin=reinterpret_cast<void*>(uintptr_t(0x654321+8*c));
        const char* description=descriptions[(c/3)%std::size(descriptions)];const int32_t policy=int32_t(Random());
        savedManager=manager;savedParent=parentManager;savedMemory=memory;
        void* savedFilter=globals.filter;const uint32_t savedSequence=globals.sequence;const uint8_t savedWarning=globals.warnMissing;
        events.clear();void* expected=acquire(manager.data(),asset,consumer,description,parent,origin,policy);
        expectedManager=manager;expectedParent=parentManager;expectedMemory=memory;
        void* expectedFilter=globals.filter;const uint32_t expectedSequence=globals.sequence;const uint8_t expectedWarning=globals.warnMissing;
        const auto expectedEvents=events;
        manager=savedManager;parentManager=savedParent;memory=savedMemory;
        const_cast<void*&>(globals.filter)=savedFilter;globals.sequence=savedSequence;const_cast<uint8_t&>(globals.warnMissing)=savedWarning;events.clear();
        void* actual=AcquireAssetRecord(manager.data(),asset,consumer,description,parent,origin,policy,globals,services);checks+=8;
        if(actual!=expected || manager!=expectedManager || parentManager!=expectedParent || memory!=expectedMemory ||
           globals.filter!=expectedFilter || globals.sequence!=expectedSequence || globals.warnMissing!=expectedWarning || events!=expectedEvents) {
            std::printf("FAIL asset acquire%u resident%d result%d manager%d parent%d memory%d filter%d sequence%u/%u warning%d events%zu/%zu\n",
                c,resident,actual!=expected,manager!=expectedManager,parentManager!=expectedParent,memory!=expectedMemory,
                globals.filter!=expectedFilter,globals.sequence,expectedSequence,globals.warnMissing!=expectedWarning,events.size(),expectedEvents.size());
            for(size_t i=0;i<events.size()&&i<expectedEvents.size();++i)if(events[i]!=expectedEvents[i]) {
                const auto& a=events[i];const auto& b=expectedEvents[i];
                size_t offset=0;while(offset<a.memory.size()&&a.memory[offset]==b.memory[offset])++offset;
                std::printf("event%zu kind%u/%u id%llx/%llx first%llx/%llx second%llx/%llx policy%d/%d desc%d name%d mgr%d parent%d memory+%zx filter%d seq%u/%u warn%u/%u\n",
                    i,a.kind,b.kind,(unsigned long long)a.id,(unsigned long long)b.id,(unsigned long long)a.first,(unsigned long long)b.first,
                    (unsigned long long)a.second,(unsigned long long)b.second,a.policy,b.policy,a.description!=b.description,a.ownerName!=b.ownerName,
                    a.manager!=b.manager,a.parent!=b.parent,offset,a.filter!=b.filter,a.sequence,b.sequence,a.warning,b.warning);break;
            }
            return 1;
        }
        residents+=resident;wraps+=savedSequence==UINT32_MAX&&globals.sequence!=savedSequence;
        for(const auto& event:events) {filters+=event.kind==0;parentCalls+=event.kind==1;activations+=event.kind==2;creates+=event.kind==3;loads+=event.kind==6;failures+=event.kind==7;}
    }
    if(!creates || !activations || !loads || !failures || !parentCalls || !filters || !wraps)return 1;
    std::printf("actor acquire original: 50000 resident/new roots/%llu whole-manager-memory-globals-result-order checks0;resident%llu create%llu activate%llu load%llu failed%llu parent%llu filter%llu wraps%llu\n",
        (unsigned long long)checks,(unsigned long long)residents,(unsigned long long)creates,(unsigned long long)activations,
        (unsigned long long)loads,(unsigned long long)failures,(unsigned long long)parentCalls,(unsigned long long)filters,(unsigned long long)wraps);
}
