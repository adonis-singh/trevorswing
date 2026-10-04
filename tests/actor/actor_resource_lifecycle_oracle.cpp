// Intact active record/UID/bitmap roots; declared virtual, deferred-release, name-heap and profile boundaries.
#include "msm2/actor.h"
#include "pe.h"
#include <array>
#include <bit>
#include <csetjmp>
#include <csignal>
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
uint64_t rng=0x5265736f75726365;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N> void Dirty(std::array<uint8_t,N>& bytes) {
    static_assert(N%8==0);for(size_t i=0;i<N;i+=8)Write(bytes.data()+i,Random());
}
struct State {
    alignas(16) std::array<uint8_t,0x140> owner;
    alignas(16) std::array<uint8_t,0x1200> records;
    alignas(16) std::array<uint8_t,0x4000> backing;
    std::array<uint8_t,0x1000> names;
    bool operator==(const State&)const=default;
} state;
struct Event {
    unsigned kind;uintptr_t callback,owner,record;uint64_t argument;
    std::string name,purpose;
    std::array<uint8_t,0x140> manager;
    std::array<uint8_t,0x1200> records;
    bool operator==(const Event&)const=default;
};
sigjmp_buf originalFault;
void Division(int) {siglongjmp(originalFault,1);}
struct Fault {};
struct Env final : AssetRecordLifecycleServices {
    unsigned trial=0,calls=0;
    bool bulk=false;
    const char* profileName=nullptr;
    const char* profilePurpose=nullptr;
    uint8_t* target=nullptr;
    std::vector<Event> events;
    [[noreturn]] void DivisionFault() override {throw Fault{};}
    void Start(unsigned value,uint8_t* record,bool managerChain) {
        trial=value;calls=0;target=record;bulk=managerChain;events.clear();
        profileName=value%17==0?nullptr:"prior actor name";
        profilePurpose=value%19==0?nullptr:"prior actor purpose";
    }
    static std::string Text(const char* text) {return text?text:"<null>";}
    void Record(unsigned kind,void* callback,void* owner,void* record,uint64_t argument,
                const char* name=nullptr,const char* purpose=nullptr) {
        events.push_back({kind,uintptr_t(callback),uintptr_t(owner),uintptr_t(record),argument,
            Text(name),Text(purpose),state.owner,state.records});++calls;
    }
    void FinishRelease(void* owner,void* record) override {
        Record(1,nullptr,owner,record,0);
        auto* out=static_cast<uint8_t*>(record);out[3]^=0x10;
        Write<uint16_t>(state.owner.data()+0xe2,Read<uint16_t>(state.owner.data()+0xe2)+1);
    }
    void Cleanup(void* callback,void* owner,void* record,bool remove,uint32_t force) {
        Record(remove?3:2,callback,owner,record,force);
        auto* out=static_cast<uint8_t*>(record);
        // A real virtual can change record contents; parents use the saved allocation and final byte2.
        out[0]=trial%3==0?2:3;out[2]^=0x6d;out[3]^=0x84;
        Write<uint64_t>(out+0x18,Read<uint64_t>(out+0x18)^0x153500000000);
        Write<uint32_t>(out+4,Read<uint32_t>(out+4)+17);
        if(!bulk&&trial%11==0)Write<uint64_t>(state.owner.data()+0x48,0x30);
        if(!bulk&&trial%13==0&&uintptr_t(out)>uintptr_t(state.records.data()))Write(state.owner.data()+0x40,state.records.data()+0x90);
    }
    void CancelVirtual(void* callback,void* owner,void* record) override {Cleanup(callback,owner,record,false,0);}
    void RemoveVirtual(void* callback,void* owner,void* record,uint32_t force) override {
        Require(force==0,"native removal force changed");Cleanup(callback,owner,record,true,force);
    }
    void FreeBaseVirtual(void* callback,void* owner,uint64_t allocation) override {
        Record(4,callback,owner,nullptr,allocation);
        // The source computes the final index and reads side-array pointers after vf6 returns.
        if(trial%23==0)Write(state.owner.data()+0x88,state.backing.data()+0x1600);
        if(trial%29==0)Write(state.owner.data()+0x98,state.backing.data()+0x1700);
        if(trial%31==0)Write(state.owner.data()+0xa0,state.backing.data()+0x1800);
        if(trial%101==0)Write<uint64_t>(state.owner.data()+0x48,0); // Actual DIV0 after partial cleanup.
        target[2]^=0x23;
    }
    void DeleteName(void* allocation) override {
        Record(5,nullptr,nullptr,allocation,0);
        if(allocation) {
            auto* out=static_cast<uint8_t*>(allocation);
            Require(out>=state.names.data()&&out+8<=state.names.data()+state.names.size(),"name release outside owned fixture");
            std::memset(out,0x5a,8);
        }
        target[2]^=0x41;
    }
    const char* ProfileName() override {Record(6,nullptr,nullptr,nullptr,0);return profileName;}
    const char* ProfilePurpose() override {Record(7,nullptr,nullptr,nullptr,0);return profilePurpose;}
    void SetProfile(const char* name,const char* purpose) override {
        Record(8,nullptr,nullptr,nullptr,0,name,purpose);
        // Required profile-provider policy is explicit controlled input in this oracle.
        profileName=name?name:"fixture null-name fallback";
        profilePurpose=purpose?purpose:"fixture null-purpose fallback";
        if(purpose&&!std::strcmp(purpose,"AssetManagerBase::FreeAssetBase")&&trial%37==0)
            target[0]=2; // State is reread after the actual profile call boundary.
    }
} env;
struct ManagerServices final : AssetManagerLifecycleServices {
    [[noreturn]] void DivisionFault() override {throw Fault{};}
    void* AllocateUid(void*,uint64_t,const char*,uint32_t) override {std::abort();}
    void FreeUid(void*,void*) override {std::abort();}
    void Cancel(void* owner,void* record,uint8_t) override {env.target=static_cast<uint8_t*>(record);CancelAssetRecord(owner,record,env);}
    void Remove(void* owner,void* record,uint8_t) override {env.target=static_cast<uint8_t*>(record);RemoveAssetRecord(owner,record,env);}
} managerServices;
void MSABI FinishRelease(void* owner,void* record) {env.target=static_cast<uint8_t*>(record);env.FinishRelease(owner,record);}
void MSABI CancelVirtual(void* owner,void* record) {
    env.target=static_cast<uint8_t*>(record);env.CancelVirtual(reinterpret_cast<void*>(&CancelVirtual),owner,record);
}
void MSABI RemoveVirtual(void* owner,void* record,uint32_t force) {
    env.target=static_cast<uint8_t*>(record);env.RemoveVirtual(reinterpret_cast<void*>(&RemoveVirtual),owner,record,force);
}
void MSABI FreeBaseVirtual(void* owner,uint64_t allocation) {env.FreeBaseVirtual(reinterpret_cast<void*>(&FreeBaseVirtual),owner,allocation);}
void MSABI DeleteName(void* allocation) {env.DeleteName(allocation);}
const char* MSABI ProfileName() {return env.ProfileName();}
const char* MSABI ProfilePurpose() {return env.ProfilePurpose();}
void MSABI SetProfile(const char* name,const char* purpose) {env.SetProfile(name,purpose);}
}
int main() {
    struct sigaction handler{};handler.sa_handler=Division;sigemptyset(&handler.sa_mask);
    Require(!sigaction(SIGFPE,&handler,nullptr),"SIGFPE oracle handler");
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    for(const char* name:{"memset","memcpy","memmove"})
        exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
    struct Root {uint32_t rva,bytes;};
    constexpr Root roots[]{{0x29619e0,0xce},{0x295fc40,0xad},{0x295fea0,0x1c1},{0x3095dd0,0x158},
        {0x295be70,0x15},{0x295bb20,5},{0x30942e0,0x83},{0x3093e00,0x113},{0x312b540,0x105},{0x2961cc0,0xa0}};
    std::vector<std::vector<uint8_t>> source;
    for(auto root:roots)source.emplace_back(exe.at(root.rva),exe.at(root.rva)+root.bytes);
    exe.patch_jump(0x295f610,reinterpret_cast<void*>(&FinishRelease));
    exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&DeleteName));
    exe.patch_jump(0x3134290,reinterpret_cast<void*>(&ProfileName));
    exe.patch_jump(0x31342b0,reinterpret_cast<void*>(&ProfilePurpose));
    exe.patch_jump(0x31342d0,reinterpret_cast<void*>(&SetProfile));
    using Setup=bool(MSABI*)(void*,void*,uint64_t,uint64_t);
    using Insert=void*(MSABI*)(void*,uint64_t);
    using BitmapInit=void(MSABI*)(void*,int32_t,void*);
    using BitmapSet=bool(MSABI*)(void*,int32_t);
    const auto initialize=reinterpret_cast<Setup>(exe.at(0x3095570));
    const auto insert=reinterpret_cast<Insert>(exe.at(0x3093650));
    const auto bitmapInit=reinterpret_cast<BitmapInit>(exe.at(0x312b720));
    const auto bitmapSet=reinterpret_cast<BitmapSet>(exe.at(0x312b110));
    const auto erase=reinterpret_cast<bool(MSABI*)(void*,uint64_t)>(exe.at(0x3095dd0));
    const auto cancel=reinterpret_cast<void(MSABI*)(void*,void*,uint8_t)>(exe.at(0x29619e0));
    const auto remove=reinterpret_cast<void(MSABI*)(void*,void*,uint8_t)>(exe.at(0x295fc40));
    const auto freeBase=reinterpret_cast<void(MSABI*)(void*,void*,uint64_t)>(exe.at(0x295fea0));
    const auto clear=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2961cc0));
    const auto detach=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x295be70));
    const std::array<void*,26> vtable=[] {
        std::array<void*,26> values{};values[6]=reinterpret_cast<void*>(&FreeBaseVirtual);
        values[24]=reinterpret_cast<void*>(&RemoveVirtual);values[25]=reinterpret_cast<void*>(&CancelVirtual);return values;
    }();
    std::array<uint64_t,32> collisions;
    unsigned found=0;
    for(uint64_t key=0x100000000;found<collisions.size();++key) {
        const uint64_t product=key*0x9e3779b1;
        if(((uint32_t(product)^uint32_t(product>>32))%64)==63)collisions[found++]=key;
    }
    uint64_t rootsCalled=0,checks=0,faults=0,bytes=0,positiveErase=0,negativeErase=0,virtuals=0,profiles=0,restoredNames=0;
    for(unsigned operation=0;operation<6;++operation) {
        for(unsigned trial=0;trial<5000;++trial) {
            Dirty(state.owner);Dirty(state.records);Dirty(state.backing);Dirty(state.names);
            std::memset(state.names.data()+16,'x',2048);state.names[2064]=0;
            auto* owner=state.owner.data();auto* map=owner+8;
            Require(initialize(map,state.backing.data(),64*16,8),"native UID setup");
            Write<uint64_t>(map+0x30,0);
            const unsigned filled=1+trial%31;
            for(unsigned i=0;i<filled;++i) {
                void* row=insert(map,collisions[i]);Require(row!=nullptr,"native UID fixture insertion");
                Write<uint64_t>(row,0xabc10000+i);
            }
            bitmapInit(owner+0x50,64,state.backing.data()+0x800);
            for(unsigned i=0;i<16;++i)Require(bitmapSet(owner+0x50,int32_t(i)),"native bitmap fixture occupancy");
            Write(owner,vtable.data());Write(owner+0x40,state.records.data());Write<uint64_t>(owner+0x48,0x90);
            Write(owner+0x88,state.backing.data()+0x1000);Write(owner+0x98,state.backing.data()+0x1100);
            Write(owner+0xa0,state.backing.data()+0x1200);Write(owner+0xb8,state.backing.data()+0x1400);
            Write<uint16_t>(owner+0xc0,uint16_t(trial%17));Write<uint16_t>(owner+0xa8,uint16_t(trial%7));
            for(unsigned i=0;i<16;++i) {
                auto* record=state.records.data()+i*0x90;
                record[0]=uint8_t((trial+i)%7);record[3]=uint8_t(Random());
                Write<uint64_t>(record+8,i<filled?collisions[i]:0);
                Write(record+0x10,trial%7==0?nullptr:state.names.data()+16+i*3);
                Write<uint16_t>(state.backing.data()+0x1400+i*2,uint16_t(trial%3==0?i:0xffff));
            }
            auto* record=state.records.data()+(trial%16)*0x90;
            uint64_t key=trial%9==0?0:trial%5==0?0x5566778800000001:collisions[trial%filled];
            if(operation==0&&trial%41==0)Write<uint32_t>(map+0x14,0);
            if(operation==0&&trial%43==0)Write<void*>(map,nullptr);
            const uint64_t allocation=Random();const uint8_t force=uint8_t(Random());
            const State saved=state;env.Start(trial,record,operation==4);
            volatile bool expectedFault=false,expectedResult=false;volatile uintptr_t expectedName=0;
            if(sigsetjmp(originalFault,1))expectedFault=true;
            else {
                if(operation==0)expectedResult=erase(map,key);
                else if(operation==1)cancel(owner,record,force);
                else if(operation==2)remove(owner,record,force);
                else if(operation==3)freeBase(owner,record,allocation);
                else if(operation==4)clear(owner);
                else expectedName=uintptr_t(detach(record));
            }
            const State expected=state;const auto events=env.events;
            const auto previousName=Env::Text(env.profileName),previousPurpose=Env::Text(env.profilePurpose);
            ++rootsCalled;faults+=expectedFault;
            if(operation==0&&!expectedFault) {positiveErase+=expectedResult;negativeErase+=!expectedResult;}
            for(const auto& event:events) {virtuals+=event.kind>=2&&event.kind<=4;profiles+=event.kind==8;restoredNames+=event.kind==5;}
            state=saved;env.Start(trial,record,operation==4);
            bool actualFault=false,actualResult=false;uintptr_t actualName=0;
            try {
                if(operation==0)actualResult=EraseUidMap(map,key,env);
                else if(operation==1)CancelAssetRecord(owner,record,env);
                else if(operation==2)RemoveAssetRecord(owner,record,env);
                else if(operation==3)FreeAssetBase(owner,record,allocation,env);
                else if(operation==4)ClearAssetManagerRecords(owner,managerServices);
                else actualName=uintptr_t(DetachOwnedAssetName(record));
            } catch(const Fault&) {actualFault=true;}
            checks+=10;bytes+=state.owner.size()+state.records.size()+state.backing.size()+state.names.size();
            if(state!=expected||env.events!=events||actualFault!=expectedFault||actualResult!=expectedResult||actualName!=expectedName||
                Env::Text(env.profileName)!=previousName||Env::Text(env.profilePurpose)!=previousPurpose) {
                std::printf("FAIL op%u trial%u owner%d records%d backing%d names%d events%d fault%d/%d result%d/%d name%llx/%llx profile%d/%d\n",
                    operation,trial,state.owner!=expected.owner,state.records!=expected.records,state.backing!=expected.backing,
                    state.names!=expected.names,env.events!=events,actualFault,bool(expectedFault),actualResult,bool(expectedResult),
                    (unsigned long long)actualName,(unsigned long long)expectedName,
                    Env::Text(env.profileName)!=previousName,Env::Text(env.profilePurpose)!=previousPurpose);
                for(size_t i=0;i<state.owner.size();++i)if(state.owner[i]!=expected.owner[i])
                    std::printf("manager+%zx %02x/%02x\n",i,state.owner[i],expected.owner[i]);
                for(size_t i=0;i<state.records.size();++i)if(state.records[i]!=expected.records[i])
                    std::printf("records+%zx %02x/%02x\n",i,state.records[i],expected.records[i]);
                for(size_t i=0;i<env.events.size()&&i<events.size();++i)if(env.events[i]!=events[i])
                    std::printf("event%zu kind%u/%u argument%llx/%llx\n",i,env.events[i].kind,events[i].kind,
                        (unsigned long long)env.events[i].argument,(unsigned long long)events[i].argument);
                return 1;
            }
        }
    }
    for(size_t i=0;i<std::size(roots);++i) {
        Require(!std::memcmp(source[i].data(),exe.at(roots[i].rva),source[i].size()),"original manager/UID/bitmap body changed");++checks;
    }
    Require(faults&&positiveErase&&negativeErase&&virtuals&&profiles&&restoredNames,"active record lifecycle coverage missing");
    std::printf("Actor resource lifecycle:%llu intact original roots/%llu whole-state-payload-order-result-fault checks0/%llu bytes; DIV%llu erase%llu/%llu virtual%llu profile%llu names%llu; original setup/cluster/bitmap/manager retained, required virtual/deferred-release/profile/name-heap responses controlled; no runtimeActor claim\n",
        (unsigned long long)rootsCalled,(unsigned long long)checks,(unsigned long long)bytes,(unsigned long long)faults,
        (unsigned long long)positiveErase,(unsigned long long)negativeErase,(unsigned long long)virtuals,
        (unsigned long long)profiles,(unsigned long long)restoredNames);
}
