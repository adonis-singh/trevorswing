//Original ActorAsset placement/constructor/unload, DAT1 search/version and borrowed names intact; actual component/ref services required.
#include "msm2/actor.h"
#include "msm2/assets.h"
#include "pe.h"
#include <algorithm>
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
uint64_t randomState=0x4163746f72417373;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
alignas(8) std::array<uint8_t,0x90> record,savedRecord,expectedRecord;
alignas(8) std::array<uint8_t,16384> data,savedData,expectedData;
alignas(8) std::array<uint8_t,1024> components,savedComponents,expectedComponents;
alignas(8) std::array<uint8_t,4096> references,savedReferences,expectedReferences;
unsigned mutation,referenceCalls;
bool allocationFails;
const void* physicsMetadata;
struct Event {
    unsigned kind;uintptr_t first,second,third,fourth,fifth;std::string text;
    std::array<uint8_t,0x90> record;std::array<uint8_t,16384> data;
    std::array<uint8_t,1024> components;std::array<uint8_t,4096> references;
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Services final : ActorAssetServices {
    void Log(unsigned kind,uintptr_t a=0,uintptr_t b=0,uintptr_t c=0,uintptr_t d=0,uintptr_t e=0,const char* text="") {
        events.push_back({kind,a,b,c,d,e,text?text:"<null>",record,data,components,references});
    }
    void DeleteName(void* p) override {Log(0,uintptr_t(p));if(mutation&8)record[3]^=0x90;}
    void PlaceComponents(void* destination,void* entries,uint32_t count,void* dat1,void* owner) override {
        Log(1,uintptr_t(destination),uintptr_t(entries),count,uintptr_t(dat1),uintptr_t(owner));
        auto* out=static_cast<uint8_t*>(destination);
        Write(out,components.data()+512);Write(out+8,components.data());Write<uint16_t>(out+16,uint16_t(mutation%4));
        if(mutation&4)Write(record.data()+0x80,references.data()+512);
    }
    void* AllocateReferences(uint64_t bytes,const char* purpose,int32_t alignment) override {
        Log(2,bytes,uint32_t(alignment),0,0,0,purpose);
        if(bytes>references.size() || alignment)std::abort();
        if(mutation&4)Write(record.data()+0x70,references.data()+3072);
        return allocationFails?nullptr:references.data();
    }
    void PlaceReference(void* destination,uint64_t id,const char* name,uint32_t kind,void* origin) override {
        Log(3,uintptr_t(destination),id,kind,uintptr_t(origin),0,name);
        Write(destination,id);Write(static_cast<uint8_t*>(destination)+8,name);Write<uint32_t>(static_cast<uint8_t*>(destination)+16,kind);
        ++referenceCalls;
        if(mutation&1)Write(record.data()+0x80,references.data()+1024);
        if(mutation&2)Write<uint32_t>(record.data()+0x88,1);
    }
    void DestroyComponents(void* destination) override {
        Log(4,uintptr_t(destination));Write<uint64_t>(destination,0);Write<uint64_t>(static_cast<uint8_t*>(destination)+8,0);
        Write<uint32_t>(static_cast<uint8_t*>(destination)+16,0);
        if(mutation&4)Write(record.data()+0x70,references.data()+3072);
    }
    void DestroyCompiled(void* compiled) override {Log(5,uintptr_t(compiled));if(mutation&1)Write(record.data()+0x80,references.data()+512);}
    void ReleaseReference(void* reference) override {
        Log(6,uintptr_t(reference));std::memset(reference,0,24);
        if(mutation&2)Write<uint32_t>(record.data()+0x88,1);
    }
    void FreeReferences(void* allocation) override {Log(7,uintptr_t(allocation));if(mutation&8)Write(record.data()+0x70,references.data()+2048);}
} services;
void MSABI PlaceComponents(void* destination,void* entries,uint32_t count,void* dat1,void* owner) {services.PlaceComponents(destination,entries,count,dat1,owner);}
void* MSABI AllocateReferences(uint64_t bytes,const char* purpose,int32_t alignment) {return services.AllocateReferences(bytes,purpose,alignment);}
void MSABI PlaceReference(void* destination,uint64_t id,const char* name,uint32_t kind,void* origin,void* extra1,void* extra2) {
    if(extra1 || extra2)std::abort();services.PlaceReference(destination,id,name,kind,origin);
}
void MSABI DestroyComponents(void* p) {services.DestroyComponents(p);}
void MSABI DestroyCompiled(void* p) {services.DestroyCompiled(p);}
void MSABI ReleaseReference(void* p) {services.ReleaseReference(p);}
void MSABI FreeAllocation(void* p) {
    if((record[3]&8) && p==Read<void*>(record.data()+0x10))services.DeleteName(p);
    else services.FreeReferences(p);
}
}
int main() {
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto initialize=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x28a7150));
    const auto place=reinterpret_cast<bool(MSABI*)(void*,void*,uint32_t)>(exe.at(0x28a6e30));
    const auto destroy=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x28a7080));
    const auto search=reinterpret_cast<const uint8_t*(MSABI*)(const void*,uint32_t)>(exe.at(0x3099fa0));
    ActorAssetConstants constants{reinterpret_cast<const char*>(exe.at(0x5d20f50)),exe.at(0xbae5410)};
    physicsMetadata=constants.physicsComponent;
    exe.patch_jump(0x29bf5a0,reinterpret_cast<void*>(&PlaceComponents));exe.patch_jump(0x2af3e10,reinterpret_cast<void*>(&AllocateReferences));
    exe.patch_jump(0x2964f50,reinterpret_cast<void*>(&PlaceReference));exe.patch_jump(0x29bf510,reinterpret_cast<void*>(&DestroyComponents));
    exe.patch_jump(0x29ca630,reinterpret_cast<void*>(&DestroyCompiled));exe.patch_jump(0x2964de0,reinterpret_cast<void*>(&ReleaseReference));
    exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&FreeAllocation));
    uint64_t checks=0,placed=0,rejected=0,allocations=0,releases=0,physics=0,retained=0;
    constexpr uint32_t tags[]{0x135832c8,0x32fac8e0,0x364a6c7c,0x3ab204b9};
    for(unsigned c=0;c<80000;++c) {
        const unsigned family=c%4;Dirty(record.data(),record.size());Dirty(data.data(),data.size());
        Dirty(components.data(),components.size());Dirty(references.data(),references.size());
        Write<uint32_t>(data.data(),0x44415431);Write<uint32_t>(data.data()+4,c%13==0?0:0x521beeb8);
        Write<uint32_t>(data.data()+8,data.size());
        unsigned sections=0;
        for(unsigned i=0;i<4;++i) {
            if(c%7==i)continue;
            auto* header=data.data()+16+12*sections++;
            Write(header,tags[i]);Write<uint32_t>(header+4,256+uint32_t(i)*256);
            Write<uint32_t>(header+8,i==0?(c%8)*32:i==3?(c%6)*16:128);
        }
        Write<uint16_t>(data.data()+12,uint16_t(sections));
        Write<uint32_t>(data.data()+512,2048);std::strcpy(reinterpret_cast<char*>(data.data()+2048),c%17==0?"":"hero.model");
        for(unsigned i=0;i<6;++i) {auto* reference=data.data()+1024+i*16;Write(reference,Random());Write<uint32_t>(reference+8,2048);Write<uint32_t>(reference+12,c+i);}
        for(unsigned i=0;i<4;++i) {auto* component=components.data()+i*32;Write(component+8,c%5==i?physicsMetadata:components.data()+512);Write<uint16_t>(component+0x12,uint16_t(c%7));}
        Write(record.data()+0x10,constants.defaultName);Write(record.data()+0x50,components.data());Write<uint16_t>(record.data()+0x58,uint16_t(c%4));
        Write(record.data()+0x70,c%7==0?nullptr:references.data()+3072);Write(record.data()+0x80,references.data());
        Write<int32_t>(record.data()+0x88,c%17==0?-1:int32_t(c%6));
        mutation=(c/4)%16;allocationFails=c%11==0;referenceCalls=0;
        const uint32_t flags=(c/4)%4;
        for(uint32_t tag:tags) {
            const auto* expected=search(data.data(),tag);const auto* actual=msm2::assets::FindSectionHeader(data.data(),tag);
            if(expected!=actual)return 1;++checks;
        }
        savedRecord=record;savedData=data;savedComponents=components;savedReferences=references;events.clear();
        bool expected=true;
        if(family==0)initialize(record.data());
        else if(family==1)expected=place(record.data(),data.data(),flags);
        else if(family==2)destroy(record.data());
        else {initialize(record.data());expected=place(record.data(),data.data(),flags);destroy(record.data());}
        expectedRecord=record;expectedData=data;expectedComponents=components;expectedReferences=references;
        const auto expectedEvents=events;const unsigned expectedCalls=referenceCalls;
        record=savedRecord;data=savedData;components=savedComponents;references=savedReferences;events.clear();referenceCalls=0;
        bool actual=true;
        if(family==0)InitializeActorAsset(record.data(),constants,services);
        else if(family==1)actual=PlaceActorAsset(record.data(),data.data(),flags,constants,services);
        else if(family==2)DestroyActorAsset(record.data(),constants,services);
        else {InitializeActorAsset(record.data(),constants,services);actual=PlaceActorAsset(record.data(),data.data(),flags,constants,services);DestroyActorAsset(record.data(),constants,services);}
        checks+=7;
        if(actual!=expected || record!=expectedRecord || data!=expectedData || components!=expectedComponents || references!=expectedReferences || events!=expectedEvents || referenceCalls!=expectedCalls) {
            std::printf("FAIL ActorAsset%u family%u flags%u result%d/%d record%d data%d components%d refs%d events%zu/%zu calls%u/%u\n",
                c,family,flags,actual,expected,record!=expectedRecord,data!=expectedData,components!=expectedComponents,references!=expectedReferences,events.size(),expectedEvents.size(),referenceCalls,expectedCalls);
            for(unsigned i=0;i<record.size();++i)if(record[i]!=expectedRecord[i])std::printf(" record+%x=%02x/%02x",i,record[i],expectedRecord[i]);
            std::puts("");return 1;
        }
        placed+=(family==1||family==3)&&actual;rejected+=(family==1||family==3)&&!actual;physics+=record[0x78]==1;retained+=family==3;
        for(const auto& event:events) {allocations+=event.kind==2;releases+=event.kind==6;}
    }
    uint64_t sectionChecks=0,installedChecks=0,installedPlacements=0;
    std::array<uint32_t,129> sectionTags;
    for(unsigned c=0;c<20000;++c) {
        const uint16_t count=c%130;for(auto& tag:sectionTags)tag=uint32_t(Random());
        if(c%7==0)std::fill(sectionTags.begin(),sectionTags.end(),uint32_t(c));
        std::sort(sectionTags.begin(),sectionTags.end());Write(data.data()+12,count);
        for(unsigned i=0;i<count;++i) {auto* header=data.data()+16+i*12;Write(header,sectionTags[i]);Write(header+4,Random());}
        for(unsigned i=0;i<8;++i) {
            const uint32_t tag=i%3==0?uint32_t(Random()):sectionTags[(c+i)%sectionTags.size()];
            if(search(data.data(),tag)!=msm2::assets::FindSectionHeader(data.data(),tag))return 1;
            ++sectionChecks;
        }
    }
    msm2::assets::Archives archives(home+"/Games/MSM2");
    for(const char* path:{"actors/HRM_BDY_firstHero/Hero_SpiderMan.actor","actors/HRM_BDY_firstHero/Hero_MilesMorales.actor"}) {
        auto bytes=archives.Extract(path);const msm2::assets::Dat1 actualDat1(bytes);
        for(uint32_t flags=0;flags<4;++flags) {
            Dirty(record.data(),record.size());Dirty(components.data(),components.size());Dirty(references.data(),references.size());
            mutation=flags;allocationFails=false;referenceCalls=0;
            for(unsigned i=0;i<4;++i) {Write(components.data()+i*32+8,physicsMetadata);Write<uint16_t>(components.data()+i*32+0x12,1);}
            Write(record.data()+0x50,components.data());Write<uint16_t>(record.data()+0x58,1);
            savedRecord=record;savedComponents=components;savedReferences=references;const auto savedBytes=bytes;events.clear();
            initialize(record.data());const bool expected=place(record.data(),const_cast<uint8_t*>(actualDat1.base),flags);
            const auto placedRecord=record;destroy(record.data());
            expectedRecord=record;expectedComponents=components;expectedReferences=references;
            const auto expectedEvents=events;const unsigned expectedCalls=referenceCalls;
            record=savedRecord;components=savedComponents;references=savedReferences;events.clear();referenceCalls=0;
            InitializeActorAsset(record.data(),constants,services);
            const bool actual=PlaceActorAsset(record.data(),const_cast<uint8_t*>(actualDat1.base),flags,constants,services);
            const bool samePlaced=record==placedRecord;DestroyActorAsset(record.data(),constants,services);
            if(actual!=expected || !samePlaced || record!=expectedRecord || components!=expectedComponents || references!=expectedReferences ||
               events!=expectedEvents || referenceCalls!=expectedCalls || bytes!=savedBytes) {
                std::printf("FAIL installed ActorAsset %s flags%u actual%d/%d placed%d events%zu/%zu\n",path,flags,actual,expected,samePlaced,events.size(),expectedEvents.size());return 1;
            }
            installedChecks+=8;installedPlacements+=actual;
        }
    }
    if(!placed||!rejected||!allocations||!releases||!physics||!retained||installedPlacements!=8)return 1;
    std::printf("ActorAsset original:80000 roots/%llu section-state-result-order checks0;placed%llu rejected%llu alloc%llu refrelease%llu physics%llu retained%llu\n",
        (unsigned long long)checks,(unsigned long long)placed,(unsigned long long)rejected,(unsigned long long)allocations,(unsigned long long)releases,(unsigned long long)physics,(unsigned long long)retained);
    std::printf("DAT1 native search:%llu duplicate/missing/deep headers0; actual Peter+Miles creation-placement-unload:%llu checks0/%llu placements, required component/ref services controlled\n",
        (unsigned long long)sectionChecks,(unsigned long long)installedChecks,(unsigned long long)installedPlacements);
}
