// Intact HandleLoad→DAT1/vf21→state4 or failure and pending-job parents; external virtual/profile responses declared.
#include "msm2/actor.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
void Require(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
uint64_t rng=0x436f6d706c657465;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N> void Dirty(std::array<uint8_t,N>& bytes) {for(size_t i=0;i<N;i+=8)Write(bytes.data(),i,Random());}
struct State {
    alignas(16) std::array<uint8_t,0x140> owner;
    alignas(16) std::array<uint8_t,0x800> records;
    alignas(16) std::array<uint8_t,0x400> jobs;
    alignas(16) std::array<uint8_t,0x4000> backing;
    alignas(16) std::array<uint8_t,0x4000> payload;
    std::array<uint8_t,0x800> names;
    std::array<uint8_t,3> flags;
    bool operator==(const State&)const=default;
} state;
struct Event {
    unsigned kind;uintptr_t callback,record,pointer;uint64_t argument;State observed;
    bool operator==(const Event&)const=default;
};
using LoadFn=uint8_t(MSABI*)(void*,void*,const void*);
using BeginFn=void(MSABI*)(void*,void*,uint32_t);
struct Env final:AssetCompletionServices,AssetLoadServices {
    unsigned trial=0;uint8_t* target=nullptr;const void* otherTable=nullptr;
    std::array<uint8_t*,3> flags{};const char* profileName=nullptr;const char* profilePurpose=nullptr;
    AssetCompletionConstants constants{};LoadFn originalLoad=nullptr;BeginFn originalBegin=nullptr;
    std::vector<Event> events;
    void Flags() {for(unsigned i=0;i<3;++i)state.flags[i]=*flags[i];}
    void Start(unsigned value,uint8_t* record) {
        trial=value;target=record;events.clear();for(unsigned i=0;i<3;++i)*flags[i]=state.flags[i];
        profileName=trial%13==0?nullptr:"prior profile";profilePurpose=trial%17==0?nullptr:"prior purpose";
    }
    void Record(unsigned kind,void* callback=nullptr,void* record=nullptr,uint64_t argument=0,const void* pointer=nullptr) {
        Flags();events.push_back({kind,uintptr_t(callback),uintptr_t(record),uintptr_t(pointer),argument,state});
    }
    [[noreturn]] void DivisionFault()override {throw std::runtime_error("unexpected completion DIV");}
    const char* ProfileName()override {Record(1,nullptr,nullptr,0,profileName);return profileName;}
    const char* ProfilePurpose()override {Record(2,nullptr,nullptr,0,profilePurpose);return profilePurpose;}
    void SetProfile(const char* name,const char* purpose)override {
        Record(3,nullptr,const_cast<char*>(name),0,purpose);
        profileName=name?name:"fixture null-name";profilePurpose=purpose?purpose:"fixture null-purpose";
        if(purpose==constants.handleLoad&&trial%19==0)Write<uint64_t>(target,8,Read<uint64_t>(target,8)^0x300000000);
        if(purpose==constants.successfulLoad) {state.jobs[0x21]^=0xa5;if(trial%7==0)*flags[0]^=1;}
    }
    void SpecialLoad(void* callback,void*,void* job)override {
        Record(4,callback,job);static_cast<uint8_t*>(job)[0x22]^=0x40;target[2]^=0x67;
    }
    void ReleaseLoadJob(void* callback,void* owner,void* job)override {
        Record(5,callback,job);static_cast<uint8_t*>(job)[0x23]^=0x80;target[3]^=0x2f;
        if(trial%5==0)Write(owner,0x88,state.backing.data()+0x3100);
        if(trial%7==0)Write<uint32_t>(job,0x1c,(trial+3)%16);
    }
    void RemoveForReload(void* callback,void* owner,void* record,uint8_t force)override {
        Require(force==1,"native reload force changed");Record(6,callback,record,force);
        target[0]=uint8_t(trial%7);target[1]^=0x21;target[3]^=0x84;
        Write<uint64_t>(record,0x18,Read<uint64_t>(record,0x18)^0x1335570000000000);
        if(trial%3==0)Write(owner,0,otherTable);
    }
    bool RetainReloadRecord(void* callback,void*)override {
        Record(7,callback);target[2]^=0x17;return(trial&1)!=0;
    }
    void ReleaseLoadBacking(void* callback,void*,uint64_t allocation)override {
        Record(8,callback,nullptr,allocation);target[0x30]^=0x91;target[3]^=0x65;
    }
    uint8_t PlaceLoadJob(void* callback,void* owner,void* record,void* job)override {
        Record(9,callback,record,0,job);
        static_cast<uint8_t*>(job)[0x21]^=0x3c;
        if(trial%4==0)return originalLoad(owner,record,job);
        static constexpr uint8_t values[]{3,4,5,0,0x80,0xff};
        Write<uint64_t>(record,0x18,Read<uint64_t>(record,0x18)^0x773322aabbcc);
        if(trial%3==0)Write(owner,0,otherTable);return values[(trial/4)%std::size(values)];
    }
    void LoadedNotify(void* callback,void* record)override {
        Record(10,callback,record);target[2]^=0x1e;Write(state.owner.data(),0x88,state.backing.data()+0x3100);
        Write<uint16_t>(state.owner.data(),0x78,uint16_t(Read<uint16_t>(state.owner.data(),0x78)^0x84));
    }
    uint8_t PlaceLoaded(void* callback,void* owner,void* record,void* data)override {
        Record(11,callback,record,0,data);Write<uint16_t>(record,0x18,uint16_t(trial*7));
        if(trial%3==0)Write(owner,0,otherTable);return trial%12==0?0:0x80;
    }
    void ActivateLoaded(void* callback,void*,void* record,uint32_t result)override {Record(12,callback,record,result);target[2]^=0x49;}
    void BeginFailure(void* callback,void* owner,void* record,uint32_t index)override {
        Record(13,callback,record,index);originalBegin(owner,record,index);
        if(trial%9==0)*flags[1]^=1;
    }
    void BuildFailure(void* callback,void*,void* record)override {Record(14,callback,record);target[3]^=0x34;target[0x31]^=0x41;}
    void LoadFailure(void* callback,void*,void* record)override {Record(15,callback,record);target[3]^=0x18;target[0x31]^=0x84;}
    void ReportFailure(void*,void* record,uint32_t missing,const char* format,const char* name,uint64_t id)override {
        Record(16,const_cast<char*>(format),record,id,name);target[3]^=uint8_t(missing+0x31);*flags[2]^=1;
    }
    void LogFailure(const char* format,const char* name,uint64_t id)override {Record(17,const_cast<char*>(format),const_cast<char*>(name),id);*flags[2]^=1;}
    void LogOrigin(const char* format,const char* origin)override {Record(18,const_cast<char*>(format),const_cast<char*>(origin));*flags[2]^=1;}
} env;
const char* MSABI ProfileName() {return env.ProfileName();}
const char* MSABI ProfilePurpose() {return env.ProfilePurpose();}
void MSABI SetProfile(const char* name,const char* purpose) {env.SetProfile(name,purpose);}
void MSABI SpecialChanged(void* owner,void* job) {env.SpecialLoad(reinterpret_cast<void*>(&SpecialChanged),owner,job);}
void MSABI SpecialMatch(void* owner,void* job) {env.SpecialLoad(reinterpret_cast<void*>(&SpecialMatch),owner,job);}
void MSABI ReleaseJob(void* owner,void* job) {env.ReleaseLoadJob(reinterpret_cast<void*>(&ReleaseJob),owner,job);}
void MSABI RemoveReload(void* owner,void* record,uint8_t force) {env.RemoveForReload(reinterpret_cast<void*>(&RemoveReload),owner,record,force);}
bool MSABI Retain(void* owner) {return env.RetainReloadRecord(reinterpret_cast<void*>(&Retain),owner);}
void MSABI Backing(void* owner,uint64_t allocation) {env.ReleaseLoadBacking(reinterpret_cast<void*>(&Backing),owner,allocation);}
uint8_t MSABI PlaceJob(void* owner,void* record,void* job) {return env.PlaceLoadJob(reinterpret_cast<void*>(&PlaceJob),owner,record,job);}
void MSABI Notify(void* record) {env.LoadedNotify(reinterpret_cast<void*>(&Notify),record);}
uint8_t MSABI Place(void* owner,void* record,void* data) {return env.PlaceLoaded(reinterpret_cast<void*>(&Place),owner,record,data);}
void MSABI Activate(void* owner,void* record,uint32_t result) {env.ActivateLoaded(reinterpret_cast<void*>(&Activate),owner,record,result);}
void MSABI ActivateOther(void* owner,void* record,uint32_t result) {env.ActivateLoaded(reinterpret_cast<void*>(&ActivateOther),owner,record,result);}
void MSABI Begin(void* owner,void* record,uint32_t index) {env.BeginFailure(reinterpret_cast<void*>(&Begin),owner,record,index);}
void MSABI Build(void* owner,void* record) {env.BuildFailure(reinterpret_cast<void*>(&Build),owner,record);}
void MSABI Failed(void* owner,void* record) {env.LoadFailure(reinterpret_cast<void*>(&Failed),owner,record);}
void MSABI Report(void* owner,void* record,uint32_t missing,const char* format,const char* name,uint64_t id) {env.ReportFailure(owner,record,missing,format,name,id);}
void MSABI Log(const char* format,const char* name,uint64_t id) {
    if(format==env.constants.failure.originFormat)env.LogOrigin(format,name);else env.LogFailure(format,name,id);
}
const std::array<void*,33> table=[] {
    std::array<void*,33> t{};t[5]=reinterpret_cast<void*>(&ReleaseJob);t[6]=reinterpret_cast<void*>(&Backing);
    t[8]=reinterpret_cast<void*>(&SpecialChanged);t[19]=reinterpret_cast<void*>(&SpecialMatch);t[21]=reinterpret_cast<void*>(&PlaceJob);
    t[24]=reinterpret_cast<void*>(&RemoveReload);t[32]=reinterpret_cast<void*>(&Retain);t[17]=reinterpret_cast<void*>(&Begin);
    t[22]=reinterpret_cast<void*>(&Place);t[23]=reinterpret_cast<void*>(&Activate);t[28]=reinterpret_cast<void*>(&Failed);t[29]=reinterpret_cast<void*>(&Build);return t;
}();
const std::array<void*,33> otherTable=[] {auto t=table;t[23]=reinterpret_cast<void*>(&ActivateOther);return t;}();
}
int main() {
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    struct Root {uint32_t rva,bytes;};
    constexpr Root roots[]{{0x29606f0,0x568},{0x2960330,0x96},{0x295f260,0xd7},{0x295f9e0,0x98},{0x3099e70,0x113},
        {0x2960500,0x1ea},{0x2960290,0x98},{0x295bb30,0x34},{0x295bb70,0xe},{0x3079950,7},{0x3079930,11},{0x5d20f70,33*8}};
    std::vector<std::vector<uint8_t>> source;for(auto r:roots)source.emplace_back(exe.at(r.rva),exe.at(r.rva)+r.bytes);
    auto text=[&](uint32_t rva){return reinterpret_cast<const char*>(exe.at(rva));};
    env.constants={text(0x5d29cb0),text(0x5d29cd0),text(0x5d29d10),text(0x5d29d60),text(0x5d29d98),text(0x5d29dc8),
        {text(0x5d29e38),text(0x5d29ec0),text(0x5d29e48),text(0x5d29e80),text(0x5d29f20),text(0x5d29f48)}};
    env.flags={exe.at(0xc142f49),exe.at(0xc142f4a),exe.at(0xc1431c1)};env.otherTable=otherTable.data();
    env.originalLoad=reinterpret_cast<LoadFn>(exe.at(0x295f9e0));env.originalBegin=reinterpret_cast<BeginFn>(exe.at(0x2960290));
    exe.patch_jump(0x3134290,reinterpret_cast<void*>(&ProfileName));exe.patch_jump(0x31342b0,reinterpret_cast<void*>(&ProfilePurpose));
    exe.patch_jump(0x31342d0,reinterpret_cast<void*>(&SetProfile));exe.patch_jump(0x2961da0,reinterpret_cast<void*>(&Report));exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Log));
    const auto handle=reinterpret_cast<uint8_t(MSABI*)(void*,void*,uint8_t,uint8_t)>(exe.at(0x29606f0));
    const auto complete=reinterpret_cast<void(MSABI*)(void*,void*,uint32_t,uint8_t)>(exe.at(0x2960330));
    const auto copy=reinterpret_cast<void*(MSABI*)(void*,const void*)>(exe.at(0x295f260));
    uint64_t calls=0,checks=0,bytes=0,consumed=0,retained=0,loaded=0,pending=0,failed=0,notifications=0,originalLoads=0,eventsCalled=0;
    for(unsigned operation=0;operation<3;++operation)for(unsigned trial=0;trial<12000;++trial) {
        Dirty(state.owner);Dirty(state.records);Dirty(state.jobs);Dirty(state.backing);Dirty(state.payload);Dirty(state.names);
        state.flags={uint8_t(trial%29==0),uint8_t(trial%23==0),uint8_t(trial%2)};
        auto* owner=state.owner.data();auto* record=state.records.data()+uint64_t(trial%16)*0x80;auto* job=state.jobs.data();
        Write(owner,0,table.data());Write(owner,0x40,state.records.data());Write<uint64_t>(owner,0x48,0x80);
        Write<int32_t>(owner,0x68,16);Write<uint32_t>(owner,0x70,15);Write(owner,0x88,state.backing.data()+0x3000);
        Write(owner,0xb0,reinterpret_cast<void*>(&Notify));Write<uint16_t>(owner,0xa8,uint16_t(trial%19));
        Write(owner,0xe8,state.backing.data()+0x3200);Write<uint16_t>(owner,0xf0,uint16_t(trial%20));
        Write(owner,0xf8,state.backing.data());Write<uint16_t>(owner,0x100,uint16_t(trial%21));
        record[0]=uint8_t((trial/16)%7);record[3]=uint8_t(Random());Write(record,0x10,trial%5==0?nullptr:state.names.data());
        Write<int32_t>(record,0x2c,3);Write(record,0x20,state.names.data()+0x400);
        Write(job,0x14,trial%7==0?Read<uint64_t>(record,8)^0x1345:Read<uint64_t>(record,8));
        Write<int32_t>(job,0x1c,int32_t(trial%16));Write<uint32_t>(job,0x10,trial%3==0?uint32_t(trial%5):0);
        job[0x22]=uint8_t(trial%13==0);job[0x21]=uint8_t(Random());Write<uint32_t>(job,0x24,uint32_t(trial%3));
        Write(job,0x28,state.backing.data()+0x3800);Write(state.backing.data(),0x3800,state.payload.data());
        Write<uint32_t>(state.payload.data(),0,0x44415431);Write<uint16_t>(state.payload.data(),0xc,1);Write<uint16_t>(state.payload.data(),0xe,2);
        Write<uint32_t>(state.payload.data(),0x1c,0x200);Write<uint32_t>(state.payload.data(),0x20,0x30);
        Write<uint32_t>(state.payload.data(),0x24,0x208);Write<uint32_t>(state.payload.data(),0x28,0x40);
        if(trial%11==0)Write(owner,0xf8,uintptr_t(job)-uint64_t(trial%21)*0xe8); // Pending record aliases its source job.
        if(trial%17==0) {Write<uint32_t>(job,0x24,3);std::memset(state.backing.data()+0x3830,0,24);} // Third row changes live destination count.
        uint8_t notify=uint8_t(trial%4),force=uint8_t((trial/8)%3),reload=uint8_t((trial/4)%3);
        if(operation==1) {
            static constexpr uint64_t strides[]{0,1,0x80,0x100000000,0x8000000000000000,0xffffffffffffffff};
            static constexpr uint32_t highest[]{0,15,0xffffffff,0x7fffffff,0x80000000};
            Write(owner,0x48,strides[trial%std::size(strides)]);Write(owner,0x70,highest[trial%std::size(highest)]);
            if(trial%7==0)Write(owner,0x40,record+1);
            if(trial%13==0) {
                const uint16_t count=uint16_t(trial%20);Write(owner,0xe8,uintptr_t(owner+0xf0)-uint64_t(count)*2);
            }
        }
        static constexpr int32_t offsets[]{-0x50,0,4,8,0x14,0x20,0x24,0x28,0x60,0x100};
        auto* copySource=job+0x100;auto* copyDestination=copySource+offsets[trial%std::size(offsets)];
        const State saved=state;env.Start(trial,record);uintptr_t expectedResult=0;
        if(operation==0)expectedResult=handle(owner,job,force,reload);
        else if(operation==1)complete(owner,record,trial%16,notify);
        else expectedResult=uintptr_t(copy(copyDestination,copySource));
        env.Flags();const State expected=state;const auto events=env.events;const char* oldName=env.profileName;const char* oldPurpose=env.profilePurpose;
        ++calls;eventsCalled+=events.size();
        if(operation==0) {consumed+=expectedResult!=0;retained+=expectedResult==0;loaded+=expected.records[record-state.records.data()]==4;
            pending+=expected.records[record-state.records.data()]==3;failed+=expected.records[record-state.records.data()]==5;}
        for(const auto& e:events) {notifications+=e.kind==10;originalLoads+=e.kind==11;}
        state=saved;env.Start(trial,record);uintptr_t actualResult=0;
        if(operation==0)actualResult=HandleAssetLoad(owner,job,force,reload,{*env.flags[0],{*env.flags[1],*env.flags[2]}},env.constants,env);
        else if(operation==1)CompleteAssetRecord(owner,record,trial%16,notify,env);
        else actualResult=uintptr_t(CopyAssetLoadJob(copyDestination,copySource));
        env.Flags();checks+=10;bytes+=sizeof state;
        if(state!=expected||env.events!=events||actualResult!=expectedResult||env.profileName!=oldName||env.profilePurpose!=oldPurpose) {
            std::printf("FAIL op%u trial%u owner%d records%d jobs%d backing%d data%d flags%d events%d result%llx/%llx profile%d/%d\n",
                operation,trial,state.owner!=expected.owner,state.records!=expected.records,state.jobs!=expected.jobs,
                state.backing!=expected.backing,state.payload!=expected.payload,state.flags!=expected.flags,env.events!=events,
                (unsigned long long)actualResult,(unsigned long long)expectedResult,env.profileName!=oldName,env.profilePurpose!=oldPurpose);
            for(size_t i=0;i<env.events.size()&&i<events.size();++i)if(env.events[i]!=events[i])std::printf("event%zu kind%u/%u arg%llx/%llx\n",
                i,env.events[i].kind,events[i].kind,(unsigned long long)env.events[i].argument,(unsigned long long)events[i].argument);
            return 1;
        }
    }
    for(size_t i=0;i<std::size(roots);++i) {Require(!std::memcmp(source[i].data(),exe.at(roots[i].rva),source[i].size()),"original completion/source helper changed");++checks;}
    Require(consumed&&retained&&loaded&&pending&&failed&&notifications&&originalLoads,"completion coverage missing");
    std::printf("Asset completion:%llu intact original roots/%llu whole-state-payload-order-result-profile checks0/%llu bytes; consumed%llu retained%llu loaded%llu pending%llu failed%llu notify%llu originalLoad%llu events%llu; original HandleLoad/state4/copy/DAT1/failure/vf17 and Actor table intact, virtual/profile responses controlled; no runtimeActor claim\n",
        (unsigned long long)calls,(unsigned long long)checks,(unsigned long long)bytes,(unsigned long long)consumed,(unsigned long long)retained,
        (unsigned long long)loaded,(unsigned long long)pending,(unsigned long long)failed,(unsigned long long)notifications,
        (unsigned long long)originalLoads,(unsigned long long)eventsCalled);
}
