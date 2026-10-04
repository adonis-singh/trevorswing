// Intact DAT1/load/queue/failure parents; placement, failure virtuals and diagnostics are declared boundaries.
#include "msm2/actor.h"
#include "msm2/assets.h"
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
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
void Require(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
uint64_t rng=0x4c6f616444415431;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N> void Dirty(std::array<uint8_t,N>& bytes) {
    static_assert(N%8==0);for(size_t i=0;i<N;i+=8)Write(bytes.data(),i,Random());
}
struct State {
    alignas(16) std::array<uint8_t,0x140> owner;
    alignas(16) std::array<uint8_t,0x800> records;
    alignas(16) std::array<uint8_t,0x4000> payload;
    std::array<uint8_t,0x1000> queues;
    std::array<uint8_t,0x40> context;
    std::array<uint8_t,0x200> names;
    uint8_t force,warning;
    bool operator==(const State&)const=default;
} state;
struct Event {
    unsigned kind;uintptr_t callback,owner,record,data,format,name;uint64_t argument;
    State observed;
    bool operator==(const Event&)const=default;
};
using BeginFn=void(MSABI*)(void*,void*,uint32_t);
struct Env final : AssetLoadServices,AssetFailureServices,UidMapServices {
    unsigned trial=0;uint8_t* target=nullptr;
    uint8_t* force=nullptr;uint8_t* warning=nullptr;
    const void* alternateTable=nullptr;
    BeginFn originalBegin=nullptr;
    AssetFailureConstants constants{};
    std::vector<Event> events;
    [[noreturn]] void DivisionFault()override {throw std::runtime_error("unexpected fixture DIV");}
    void Flags() {state.force=*force;state.warning=*warning;}
    void Start(unsigned value,uint8_t* record) {
        trial=value;target=record;events.clear();*force=state.force;*warning=state.warning;
    }
    void Record(unsigned kind,void* callback,void* owner,void* record,uint64_t argument,
                void* data=nullptr,const char* format=nullptr,const char* name=nullptr) {
        Flags();events.push_back({kind,uintptr_t(callback),uintptr_t(owner),uintptr_t(record),
            uintptr_t(data),uintptr_t(format),uintptr_t(name),argument,state});
    }
    uint8_t PlaceLoaded(void* callback,void* owner,void* record,void* data)override {
        Record(1,callback,owner,record,0,data);
        Write<uint16_t>(record,0x18,uint16_t(trial*19+7));
        Write<uint64_t>(record,8,Read<uint64_t>(record,8)^0x553300aaffcc);
        if(trial%3==0)Write(owner,0,alternateTable);
        // The parent holds the original data pointer even if the load context changes during placement.
        Write(state.context.data(),0x28,state.queues.data()+0x500);
        Write(state.queues.data(),0x500,state.payload.data()+0x3000);
        static constexpr uint8_t results[]{0,1,2,0x80,0xff};return results[trial%5];
    }
    void ActivateLoaded(void* callback,void* owner,void* record,uint32_t result)override {
        Record(2,callback,owner,record,result);
        static_cast<uint8_t*>(record)[2]^=0xa3;
        if(trial%7==0)Write<uint16_t>(record,0x18,uint16_t(result*13));
    }
    void ChangeRecord() {
        target[2]^=0x75;target[0x30]^=0x31;
        Write<uint64_t>(target,8,Read<uint64_t>(target,8)+0x13451345);
        if(trial%5==0)Write(target,0x10,state.names.data()+0x100);
        // Parent/origin selection is read after the virtual/report, whereas the name and warning are held.
        if(trial%11==0)Write<int32_t>(target,0x2c,1);
        if(Read<int32_t>(target,0x2c)>=0)Write(target,0x20,state.names.data()+0x140);
        *warning^=1;*force^=1;
        if(trial%3==0)Write(state.owner.data(),0,alternateTable);
    }
    void BeginFailure(void* callback,void* owner,void* record,uint32_t index)override {
        Record(3,callback,owner,record,index);
        if(trial%4==0)originalBegin(owner,record,index); // Actual 2960290 queue/status provider, unpatched.
        else {
            target[0]=uint8_t(trial%6);target[3]^=0x68;
            Write<uint64_t>(record,8,Read<uint64_t>(record,8)^0x3344991122);
            if(trial%7==0)Write(record,0x10,state.names.data()+0xc0);
            *force=uint8_t(trial%13==0);*warning=uint8_t(trial%3!=0);
        }
    }
    void BuildFailure(void* callback,void* owner,void* record)override {
        Record(4,callback,owner,record,0);ChangeRecord();
    }
    void LoadFailure(void* callback,void* owner,void* record)override {
        Record(5,callback,owner,record,0);ChangeRecord();
    }
    void ReportFailure(void* owner,void* record,uint32_t missing,const char* format,const char* name,uint64_t id)override {
        Record(6,nullptr,owner,record,(id),reinterpret_cast<void*>(uintptr_t(missing)),format,name);ChangeRecord();
    }
    void LogFailure(const char* format,const char* name,uint64_t id)override {
        Record(7,nullptr,nullptr,nullptr,id,nullptr,format,name);
        if(format!=constants.parentFormat)ChangeRecord();
    }
    void LogOrigin(const char* format,const char* origin)override {Record(8,nullptr,nullptr,nullptr,0,nullptr,format,origin);}
} env;
uint8_t MSABI Place(void* owner,void* record,void* data) {return env.PlaceLoaded(reinterpret_cast<void*>(&Place),owner,record,data);}
void MSABI Activate(void* owner,void* record,uint32_t result) {env.ActivateLoaded(reinterpret_cast<void*>(&Activate),owner,record,result);}
void MSABI ActivateOther(void* owner,void* record,uint32_t result) {env.ActivateLoaded(reinterpret_cast<void*>(&ActivateOther),owner,record,result);}
void MSABI Begin(void* owner,void* record,uint32_t index) {env.BeginFailure(reinterpret_cast<void*>(&Begin),owner,record,index);}
void MSABI Build(void* owner,void* record) {env.BuildFailure(reinterpret_cast<void*>(&Build),owner,record);}
void MSABI BuildOther(void* owner,void* record) {env.BuildFailure(reinterpret_cast<void*>(&BuildOther),owner,record);}
void MSABI Failed(void* owner,void* record) {env.LoadFailure(reinterpret_cast<void*>(&Failed),owner,record);}
void MSABI FailedOther(void* owner,void* record) {env.LoadFailure(reinterpret_cast<void*>(&FailedOther),owner,record);}
void MSABI Report(void* owner,void* record,uint32_t missing,const char* format,const char* name,uint64_t id) {
    env.ReportFailure(owner,record,missing,format,name,id);
}
void MSABI Log(const char* format,const char* name,uint64_t id) {
    if(format==env.constants.originFormat)env.LogOrigin(format,name);else env.LogFailure(format,name,id);
}
const std::array<void*,30> table=[] {
    std::array<void*,30> t{};t[17]=reinterpret_cast<void*>(&Begin);t[22]=reinterpret_cast<void*>(&Place);
    t[23]=reinterpret_cast<void*>(&Activate);t[28]=reinterpret_cast<void*>(&Failed);t[29]=reinterpret_cast<void*>(&Build);return t;
}();
const std::array<void*,30> otherTable=[] {
    auto t=table;t[23]=reinterpret_cast<void*>(&ActivateOther);t[28]=reinterpret_cast<void*>(&FailedOther);
    t[29]=reinterpret_cast<void*>(&BuildOther);return t;
}();
uint32_t Reverse32(uint32_t x) {return(x>>24)|((x>>8)&0xff00)|((x<<8)&0xff0000)|(x<<24);}
uint16_t Reverse16(uint16_t x) {return uint16_t((x>>8)|(x<<8));}
void Data(unsigned trial) {
    auto* p=state.payload.data();const bool big=trial%3==1;
    const uint16_t sections=uint16_t(trial%13),relocations=uint16_t(trial%32);
    Write<uint32_t>(p,0,trial%3==2?uint32_t(Random()):0x44415431);
    Write<uint32_t>(p,4,uint32_t(Random()));Write<uint32_t>(p,8,uint32_t(Random()));
    Write(p,0xc,sections);Write(p,0xe,relocations);
    if(trial%3==2)return;
    for(unsigned i=0;i<relocations;++i) {
        auto* entry=p+0x10+12*sections+i*8;
        Write<uint32_t>(entry,0,0x800+i*16+trial%3);Write<uint32_t>(entry,4,uint32_t(Random()));
    }
    // Relocation changes its own count/header or the next relocation row. Both remain bounded fixture inputs.
    if(trial%19==0) {
        Write<uint16_t>(p,0xc,0);Write<uint16_t>(p,0xe,5);
        Write<uint32_t>(p,0x10,0xc);
        Write<uint32_t>(p,0x14,(uint32_t(trial%4)<<16)-uint32_t(uintptr_t(p)));
        for(unsigned i=1;i<5;++i) {Write<uint32_t>(p,0x10+i*8,0x1000+i*8);Write<uint32_t>(p,0x14+i*8,i*3);}
    } else if(trial%23==0) {
        Write<uint16_t>(p,0xc,0);Write<uint16_t>(p,0xe,3);
        Write<uint32_t>(p,0x10,0x18);Write<uint32_t>(p,0x14,0x800-uint32_t(uintptr_t(p)));
        Write<uint32_t>(p,0x18,0x900);Write<uint32_t>(p,0x1c,0);
        Write<uint32_t>(p,0x20,0xa00);Write<uint32_t>(p,0x24,7);
    }
    if(big) {
        const uint16_t ns=Read<uint16_t>(p,0xc),nr=Read<uint16_t>(p,0xe);
        for(size_t i=0;i<12;++i)if(i%4==0)Write(p,i,Reverse32(Read<uint32_t>(p,i)));
        Write(p,0xc,Reverse16(ns));Write(p,0xe,Reverse16(nr));
        for(unsigned i=0;i<ns;++i)for(unsigned j=0;j<12;j+=4) {
            auto* entry=p+0x10+i*12+j;Write(entry,0,Reverse32(Read<uint32_t>(entry)));
        }
        for(unsigned i=0;i<nr;++i)for(unsigned j=0;j<8;j+=4) {
            auto* entry=p+0x10+ns*12+i*8+j;Write(entry,0,Reverse32(Read<uint32_t>(entry)));
        }
    }
}
}
int main() {
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    struct Root {uint32_t rva,bytes;};
    constexpr Root roots[]{{0x295f9e0,0x98},{0x3099e70,0x113},{0x295f4f0,0xbc},{0x2960500,0x1ea},
        {0x3079950,7},{0x3079930,11},{0x295bb30,0x34},{0x295bb70,0xe},{0x2960290,0x98},{0x5d20f70,30*8}};
    std::vector<std::vector<uint8_t>> source;
    for(auto root:roots)source.emplace_back(exe.at(root.rva),exe.at(root.rva)+root.bytes);
    env.constants={reinterpret_cast<const char*>(exe.at(0x5d29e38)),reinterpret_cast<const char*>(exe.at(0x5d29ec0)),
        reinterpret_cast<const char*>(exe.at(0x5d29e48)),reinterpret_cast<const char*>(exe.at(0x5d29e80)),
        reinterpret_cast<const char*>(exe.at(0x5d29f20)),reinterpret_cast<const char*>(exe.at(0x5d29f48))};
    env.force=exe.at(0xc142f4a);env.warning=exe.at(0xc1431c1);env.alternateTable=otherTable.data();
    env.originalBegin=reinterpret_cast<BeginFn>(exe.at(0x2960290));
    exe.patch_jump(0x2961da0,reinterpret_cast<void*>(&Report));
    exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Log));
    const auto prepare=reinterpret_cast<bool(MSABI*)(void*)>(exe.at(0x3099e70));
    const auto load=reinterpret_cast<uint8_t(MSABI*)(void*,void*,const void*)>(exe.at(0x295f9e0));
    const auto queue=reinterpret_cast<void(MSABI*)(void*,void*)>(exe.at(0x295f4f0));
    const auto fail=reinterpret_cast<void(MSABI*)(void*,void*,uint32_t,uint32_t)>(exe.at(0x2960500));
    const auto parent=reinterpret_cast<void*(MSABI*)(const void*)>(exe.at(0x295bb30));
    const auto origin=reinterpret_cast<const char*(MSABI*)(const void*)>(exe.at(0x295bb70));
    uint64_t rootsCalled=0,checks=0,bytes=0,loaded=0,rejected=0,eventsCalled=0,originalProviders=0,primary=0,secondary=0,aliased=0;
    for(unsigned operation=0;operation<7;++operation)for(unsigned trial=0;trial<(operation==6?256:8000);++trial) {
        Dirty(state.owner);Dirty(state.records);Dirty(state.payload);Dirty(state.queues);Dirty(state.context);Dirty(state.names);
        std::memset(state.names.data(),'x',state.names.size());state.names.back()=0;
        state.force=uint8_t(trial%17==0);state.warning=uint8_t(trial%2);
        auto* owner=state.owner.data();auto* record=state.records.data()+uint64_t(trial%16)*0x80;
        Write(owner,0,table.data());Write(owner,0x40,state.records.data());Write<uint64_t>(owner,0x48,0x80);
        Write<int32_t>(owner,0x68,16);Write<uint32_t>(owner,0x70,15);
        Write(owner,0x88,state.queues.data()+0x800);Write(owner,0xb8,state.queues.data());Write<uint16_t>(owner,0xc0,uint16_t(trial%20));
        Write(owner,0xc8,state.queues.data()+0x200);Write<uint16_t>(owner,0xd0,uint16_t(trial%21));
        Write(owner,0xe8,state.queues.data()+0x400);Write<uint16_t>(owner,0xf0,uint16_t(trial%22));
        record[0]=uint8_t(trial%7);record[3]=uint8_t(Random());
        Write(record,0x10,trial%5==0?nullptr:state.names.data()+0x10);
        // Native parent matching includes the high ID sign bit in +2c. No nullable parent on that path.
        auto* parentRecord=state.records.data()+0x780;
        const uint64_t parentId=Random()|0x8000000000000000ull;
        Write(parentRecord,8,parentId);Write(parentRecord,0x10,trial%7==0?nullptr:state.names.data()+0x80);
        if(trial%4<2) {Write(record,0x20,parentRecord);Write(record,0x28,trial%4==0?parentId:parentId^0x1345);}
        else {Write(record,0x20,trial%4==2?state.names.data()+0x140:nullptr);Write<int32_t>(record,0x2c,int32_t(trial%32));}
        Write(state.context.data(),0x28,state.queues.data()+0x600);Write(state.queues.data(),0x600,state.payload.data());
        if(operation<2)Data(trial);
        if(operation==2||operation==6) {
            static constexpr uint64_t strides[]{0,1,0x30,0x80,0x90,0x100000000,0x8000000000000000,0xffffffffffffffff};
            static constexpr uint32_t highest[]{0,15,0xffffffff,0x7fffffff,0x80000000,0xfffffffe,0x10001};
            static constexpr int32_t capacity[]{-1,0,1,16,32,0x10000,0x7fffffff};
            Write(owner,0x48,strides[trial%std::size(strides)]);Write(owner,0x70,highest[trial%std::size(highest)]);
            Write(owner,0x68,capacity[trial%std::size(capacity)]);
            if(operation==6) {record[0]=1;record[3]&=uint8_t(~2);Write<int32_t>(owner,0x68,0x10000);}
            if(trial%5==0)Write(owner,0x40,record+0x10);
            const uint16_t count=trial%11==0?0xffff:uint16_t(trial%35);
            Write(owner,0xc0,count);Write(owner,0xd0,count);
            // Bias the borrowed queue pointer to keep even index65535 in mapped storage; alias the actual counter on some cases.
            auto* output=trial%13==0?owner+0xc0:state.queues.data();
            Write(owner,0xb8,uintptr_t(output)-uint64_t(count)*2);
            output=trial%17==0?owner+0xd0:state.queues.data()+0x200;
            Write(owner,0xc8,uintptr_t(output)-uint64_t(count)*2);
            aliased+=trial%13==0||trial%17==0;
        }
        const uint32_t index=trial%16;
        static constexpr uint32_t reasons[]{0,1,2,3,4,0xffffffff,0x80000000};const uint32_t reason=reasons[trial%std::size(reasons)];
        const State saved=state;env.Start(trial,record);
        uintptr_t expectedResult=0;
        if(operation==0)expectedResult=prepare(state.payload.data());
        else if(operation==1)expectedResult=load(owner,record,state.context.data());
        else if(operation==2||operation==6)queue(owner,record);
        else if(operation==3) {fail(owner,record,index,reason);originalProviders+=trial%4==0;}
        else if(operation==4)expectedResult=uintptr_t(parent(record));
        else expectedResult=uintptr_t(origin(record));
        env.Flags();const State expected=state;const auto events=env.events;++rootsCalled;
        if(operation==1) {loaded+=expectedResult==4;rejected+=expectedResult==5;}
        if(operation==2||operation==6) {primary+=Read<uint16_t>(saved.owner.data(),0xc0)!=Read<uint16_t>(expected.owner.data(),0xc0);
            secondary+=Read<uint16_t>(saved.owner.data(),0xd0)!=Read<uint16_t>(expected.owner.data(),0xd0);}
        eventsCalled+=events.size();state=saved;env.Start(trial,record);uintptr_t actualResult=0;
        if(operation==0)actualResult=PrepareAssetData(state.payload.data());
        else if(operation==1)actualResult=LoadAssetRecord(owner,record,state.context.data(),env);
        else if(operation==2||operation==6)QueueAssetRecord(owner,record,env);
        else if(operation==3)FailAssetRecord(owner,record,index,reason,{*env.force,*env.warning},env.constants,env);
        else if(operation==4)actualResult=uintptr_t(ParentAssetRecord(record));
        else actualResult=uintptr_t(AssetOriginDescription(record));
        env.Flags();checks+=10;bytes+=sizeof state;
        if(state!=expected||env.events!=events||actualResult!=expectedResult) {
            std::printf("FAIL op%u trial%u owner%d record%d data%d queues%d context%d name%d flags%d events%d return%llx/%llx\n",
                operation,trial,state.owner!=expected.owner,state.records!=expected.records,state.payload!=expected.payload,
                state.queues!=expected.queues,state.context!=expected.context,state.names!=expected.names,
                state.force!=expected.force||state.warning!=expected.warning,env.events!=events,
                (unsigned long long)actualResult,(unsigned long long)expectedResult);
            for(size_t i=0;i<state.payload.size();++i)if(state.payload[i]!=expected.payload[i]) {
                std::printf("data+%zx %02x/%02x\n",i,state.payload[i],expected.payload[i]);if(i>0x1000)break;
            }
            for(size_t i=0;i<env.events.size()&&i<events.size();++i)if(env.events[i]!=events[i])
                std::printf("event%zu kind%u/%u argument%llx/%llx callback%llx/%llx\n",i,env.events[i].kind,events[i].kind,
                    (unsigned long long)env.events[i].argument,(unsigned long long)events[i].argument,
                    (unsigned long long)env.events[i].callback,(unsigned long long)events[i].callback);
            return 1;
        }
    }
    msm2::assets::Archives archives(home+"/Games/MSM2");uint64_t authoredBytes=0,authoredRelocations=0;
    for(const char* path:{"actors/HRM_BDY_firstHero/Hero_SpiderMan.actor","actors/HRM_BDY_firstHero/Hero_MilesMorales.actor"}) {
        const auto authored=archives.Extract(path);msm2::assets::Dat1 container(authored);
        const size_t offset=container.base-authored.data();auto owned=authored;auto* data=owned.data()+offset;
        authoredRelocations+=Read<uint16_t>(data,0xe);
        Require(prepare(data),"original installed BODY DAT1 validation failed");const auto expected=owned;
        std::memcpy(owned.data(),authored.data(),owned.size());
        Require(PrepareAssetData(data),"ported installed BODY DAT1 validation failed");
        Require(owned==expected,"whole installed BODY DAT1 relocation differs");
        checks+=3;rootsCalled+=1;authoredBytes+=owned.size();bytes+=owned.size();
    }
    for(size_t i=0;i<std::size(roots);++i) {
        Require(!std::memcmp(source[i].data(),exe.at(roots[i].rva),source[i].size()),"original load/queue/failure/helper/table changed");++checks;
    }
    std::printf("Coverage loaded%llu rejected%llu events%llu originalvf17%llu queues%llu/%llu aliases%llu authored%llu/%llu\n",
        (unsigned long long)loaded,(unsigned long long)rejected,(unsigned long long)eventsCalled,(unsigned long long)originalProviders,
        (unsigned long long)primary,(unsigned long long)secondary,(unsigned long long)aliased,(unsigned long long)authoredBytes,(unsigned long long)authoredRelocations);
    Require(loaded&&rejected&&eventsCalled&&originalProviders&&primary&&secondary&&aliased&&authoredBytes,"asset loading coverage missing");
    std::printf("Asset loading:%llu original roots/%llu whole-state-payload-order-result checks0/%llu bytes; loaded%llu rejected%llu events%llu originalvf17%llu queues%llu/%llu aliases%llu; actual twoBODY %llu bytes/%llu relocations0; DAT1/endian/name/nativevf17 parents and Actor vtable intact, placement/failure virtual+diagnostic responses controlled; no runtimeActor claim\n",
        (unsigned long long)rootsCalled,(unsigned long long)checks,(unsigned long long)bytes,(unsigned long long)loaded,
        (unsigned long long)rejected,(unsigned long long)eventsCalled,(unsigned long long)originalProviders,
        (unsigned long long)primary,(unsigned long long)secondary,(unsigned long long)aliased,
        (unsigned long long)authoredBytes,(unsigned long long)authoredRelocations);
}
