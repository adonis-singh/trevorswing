// Full native2d37b10 retains metadata/NPC lookup, policy, locator acquisition and cleanup; external engine services controlled.
#include "msm2/sound_event.h"
#include "oracle.h"
#include "tse/simd.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p, size_t at, T v) { std::memcpy(static_cast<std::byte*>(p)+at,&v,sizeof v); }
template<class T> T Get(const void* p, size_t at) { T v; std::memcpy(&v,static_cast<const std::byte*>(p)+at,sizeof v); return v; }
struct Call {
  uint32_t kind, source, event, flag, time, token, count;
  uint64_t metadata, callback, user;
  std::string name;
  std::string eventName{};
  bool operator==(const Call&) const = default;
};
struct Tables {
  std::array<uint32_t,8> ids{0,1,2,3,4,0x7fffffff,0x80000000,0xffffffff};
  std::array<SourceEventMetadata,8> rows;
  std::array<std::array<std::byte,36>,8> nativeRows;
  std::array<std::array<std::byte,0x68>,8> nativeAssets;
  std::array<std::array<EventPolicyRow,8>,8> policies;
  std::array<SourceEventAsset,8> assets;
  std::array<uint32_t,8> assetIndexes{0,1,2,3,4,5,6,7};
  std::array<std::byte,0x68> metadata{};
};
struct Env : SourceEventEnv, SourceLocatorEnv {
  Tables* tables;
  SourceLocators* locators;
  uint32_t actor, createdSource, status;
  uint16_t token;
  bool hero, positionAvailable, controlResult;
  std::array<float,3> position;
  std::vector<Call> calls;
  size_t nameErrors=0;
  uint32_t ActorId() override { return actor; }
  bool IsHero(uint32_t id) override {
    calls.push_back({0,id,0,0,0,0,locators->count,0,0,0,{}}); return hero;
  }
  const SourceEventMetadata* FindEventMetadata(uint32_t id) override {
    for (size_t i=0;i<tables->ids.size();++i) if (tables->ids[i]==id) return &tables->rows[i];
    return nullptr;
  }
  SourceNpcEvent NpcVersion(int32_t i) override { return {tables->ids.at(i),&tables->rows.at(i)}; }
  void NpcUnavailable(uint32_t id,const char* name,bool missing) override {
    calls.push_back({1,0,id,uint32_t(missing),0,0,locators->count,0,0,0,name});
  }
  const SourceEventAsset* ResolveEventAsset(uint64_t asset) override {
    calls.push_back({2,0,0,0,0,0,locators->count,asset,0,0,{}});
    return asset && asset<=8 ? &tables->assets[asset-1] : nullptr;
  }
  uint32_t AcquireEventSource(uint32_t locator,const char*) override { return AcquireLocator(*locators,locator,*this); }
  void CreateSource(uint32_t& source) override {
    calls.push_back({3,source,createdSource,0,0,0,locators->count,0,0,0,{}}); source=createdSource;
  }
  // This fixture supplies empty caches; native init still runs its original context builder.
  void InitializeSwitches(uint32_t) override {}
  void InitializeParameters(uint32_t) override {}
  const std::array<float,3>* SourcePosition(uint32_t source) override {
    calls.push_back({4,source,0,0,0,0,locators->count,0,0,0,{}});
    return positionAvailable ? &position : nullptr;
  }
  void ClearSourceSwitches(uint32_t source) override {
    calls.push_back({5,source,0,0,0,0,locators->count,0,0,0,{}});
  }
  void DestroySource(uint32_t source) override {
    calls.push_back({6,source,0,0,0,0,locators->count,0,0,0,{}});
  }
  bool ControlEvent(uint32_t action,uint32_t source,uint32_t event,const char* eventName,const char* name,float time,uint16_t tok) override {
    nameErrors+=!eventName||(eventName&&eventName[0]);
    Call call{7+action,source,event,0,std::bit_cast<uint32_t>(time),tok,locators->count,0,0,0,name};
    call.eventName=eventName?eventName:"<null>";calls.push_back(call);return controlResult;
  }
  SourceEventResult PostEvent(uint32_t source,uint64_t meta,uint32_t event,const char* eventName,const char* name,
                             uint64_t callback,uint64_t user,uint16_t tok,uint32_t flags) override {
    nameErrors+=!eventName||(eventName&&eventName[0]);
    Call call{11,source,event,0,flags,tok,locators->count,meta,callback,user,name};
    call.eventName=eventName?eventName:"<null>";calls.push_back(call);return {status,token};
  }
};
Env* nativeEnv;
void* nativeComponent;
size_t badBoundary=0;
uint64_t nativeBase;
void Sync() { nativeEnv->locators->count=Get<uint32_t>(nativeComponent,0x154); }
MSABI uint32_t* ActorId(void* component,uint32_t* out) {
  badBoundary += component!=nativeComponent; *out=nativeEnv->ActorId(); return out;
}
MSABI bool IsHero(void* manager,uint32_t* actor,uint32_t flag) {
  badBoundary += uint64_t(manager)!=nativeBase+0xc0bd340 || flag!=0; Sync();return nativeEnv->IsHero(*actor);
}
MSABI void Warning(const char*,uint32_t line,const char*,uint32_t id,const char* name) {
  Sync(); badBoundary += line!=0x323 && line!=0x329; nativeEnv->NpcUnavailable(id,name,line==0x323);
}
MSABI uint32_t* Resolve(void* manager,uint64_t asset) {
  badBoundary += uint64_t(manager)!=nativeBase+0x9f6adc8; Sync();
  const auto* found=nativeEnv->ResolveEventAsset(asset);
  return found ? &nativeEnv->tables->assetIndexes[asset-1] : nullptr;
}
MSABI uint32_t* Create(void* component,uint32_t* out) {
  badBoundary += component!=nativeComponent; Sync(); nativeEnv->CreateSource(*out); return out;
}
MSABI const void* Position(uint32_t* source) { Sync();return nativeEnv->SourcePosition(*source); }
MSABI void Clear(void* component,uint32_t source) { badBoundary += component!=nativeComponent; Sync();nativeEnv->ClearSourceSwitches(source); }
MSABI void Destroy(void* manager,uint32_t source) {
  badBoundary += uint64_t(manager)!=nativeBase+0xc0de040; Sync();nativeEnv->DestroySource(source);
}
MSABI bool Pause(uint32_t s,uint32_t e,const char* eventName,const char* n,float t,uint16_t tok) { Sync();return nativeEnv->ControlEvent(1,s,e,eventName,n,t,tok); }
MSABI bool Resume(uint32_t s,uint32_t e,const char* eventName,const char* n,float t,uint16_t tok) { Sync();return nativeEnv->ControlEvent(2,s,e,eventName,n,t,tok); }
MSABI bool Stop(uint32_t s,uint32_t e,const char* eventName,const char* n,float t,uint16_t tok) { Sync();return nativeEnv->ControlEvent(3,s,e,eventName,n,t,tok); }
MSABI void* Post(void* out,uint32_t s,uint64_t meta,uint32_t e,const char* eventName,const char* name,uint64_t cb,uint64_t u,uint16_t tok,uint32_t flags) {
  Sync();const auto result=nativeEnv->PostEvent(s,meta,e,eventName,name,cb,u,tok,flags);
  Put(out,0,result.status); Put(out,4,result.token);Put(out,6,uint16_t(0x8193)); return out;
}
}
int main() {
  auto& o=ts::Oracle::get();nativeBase=o.exe.base;
  o.exe.set_import("vcruntime140.dll!memcpy",o.crt<const void*>("memcpy"));
  o.exe.patch_jump(0x29ba730,(const void*)&ActorId);
  o.exe.patch_jump(0x2ceb930,(const void*)&IsHero);
  o.exe.patch_jump(0x2d2d430,(const void*)&Warning);
  o.exe.patch_jump(0x3093c20,(const void*)&Resolve);
  o.exe.patch_jump(0x2d37330,(const void*)&Create);
  o.exe.patch_jump(0x2d4c6e0,(const void*)&Position);
  o.exe.patch_jump(0x2d38220,(const void*)&Clear);
  o.exe.patch_jump(0x2d4eff0,(const void*)&Destroy);
  o.exe.patch_jump(0x2d51bc0,(const void*)&Pause);
  o.exe.patch_jump(0x2d52e30,(const void*)&Resume);
  o.exe.patch_jump(0x2d53b40,(const void*)&Stop);
  o.exe.patch_jump(0x2d51bf0,(const void*)&Post);
  const auto dispatch=o.fn<MSABI void* (*)(void*,void*,void*,uint64_t,uint64_t,uint8_t)>(0x2d37b10);
  o.exe.ref<uint64_t>(0xc141cf8)=0x3609711f;
  o.exe.ref<uint64_t>(0xc141d08)=0xb3badb74;
  std::mt19937 rng(0x2d37b10);
  size_t checks=0,bad=0,calls=0,posts=0,positions=0,removals=0;
  const auto check=[&](bool good,unsigned n,unsigned step,const char* what) {
    ++checks;if(!good && bad++<12)std::printf("case%u step%u %s differs\n",n,step,what);
  };
  const auto oldCsr=simd::getcsr();
  for(unsigned mode=0;mode<2;++mode) {
    simd::setcsr(mode?0x9fc0:0x1f80);
    for(unsigned n=0;n<10000;++n) {
      Tables tables;
      for(size_t i=0;i<8;++i) {
        tables.rows[i]={uint64_t(rng()%12),rng()%3 ? int32_t(rng()%8) : -1,uint8_t(rng())};
        auto& row=tables.nativeRows[i];for(auto& b:row)b=std::byte(rng());
        Put(row.data(),0,tables.rows[i].asset);Put(row.data(),0x1c,tables.rows[i].npcIndex);Put(row.data(),0x22,tables.rows[i].flags);
        auto& asset=tables.nativeAssets[i];for(auto& b:asset)b=std::byte(rng());
        for(size_t j=0;j<8;++j) tables.policies[i][j]={tables.ids[j],uint16_t(rng()%16),uint16_t(rng()),
                                       float(rng()%100)/8,uint32_t(rng())};
        const uint16_t count=rng()%9;const bool hasRows=rng()%4;
        Put(asset.data(),0x3a,count);Put(asset.data(),0x48,static_cast<const std::byte*>(nullptr));
        Put(asset.data(),0x50,hasRows?tables.policies[i].data():nullptr);
        tables.assets[i]={uint64_t(asset.data()),hasRows?std::span<const EventPolicyRow>(tables.policies[i]).first(count):std::span<const EventPolicyRow>{},nullptr};
      }
      Put(tables.metadata.data(),0x30,tables.ids.data());Put(tables.metadata.data(),0x40,tables.nativeRows.data());
      Put(tables.metadata.data(),0x48,uint32_t(8));
      o.exe.ref<void*>(0x9f740e8)=tables.metadata.data();
      o.exe.ref<void*>(0x9f6ae00)=tables.nativeAssets.data();o.exe.ref<uint64_t>(0x9f6ae08)=0x68;
      alignas(16) std::array<std::byte,0x1d8> a,b;
      for(auto& x:a)x=std::byte(rng());
      std::array<std::byte,0xc0> actor{};Put(actor.data(),0xb8,"Peter");Put(a.data(),0x10,actor.data());
      Put(a.data(),0x174,uint32_t(0));Put(a.data(),0x184,uint32_t(0));
      const uint32_t count=rng()%17;Put(a.data(),0x154,count);
      for(size_t i=0;i<16;++i) {
        const uint32_t handle=rng()%3 ? uint32_t(rng())&~0x8000u : 0x8001;
        Put(a.data(),0x48+i*12,handle);Put(a.data(),0x4c+i*12,uint32_t(rng()%6));
      }
      b=a;
      SourceLocators sa{std::span(reinterpret_cast<SourceLocator*>(a.data()+0x48),16),count};
      SourceLocators sb{std::span(reinterpret_cast<SourceLocator*>(b.data()+0x48),16),count};
      Env na,nb;na.tables=nb.tables=&tables;na.locators=&sa;nb.locators=&sb;nativeEnv=&na;nativeComponent=a.data();
      int32_t sharedSlot=Get<int32_t>(b.data(),0x18c);
      for(unsigned step=0;step<12;++step) {
        na.calls.clear();nb.calls.clear();
        na.hero=nb.hero=rng()%2;na.actor=nb.actor=rng();na.controlResult=nb.controlResult=rng()%2;
        na.createdSource=nb.createdSource=rng()%4 ? uint32_t(rng())&~0x8000u : 0x8001;
        na.status=nb.status=rng();na.token=nb.token=rng();
        na.positionAvailable=nb.positionAvailable=rng()%4;
        for(auto& x:na.position)x=float(int32_t(rng()%401)-200)/16;nb.position=na.position;
        std::array<float,3> listener{float(int32_t(rng()%401)-200)/16,0,0};
        bool ready=rng()%4;
        const bool sound=rng()%3;SourceSoundEvent event;
        event.kind=sound ? SourceEventKind(rng()%2+1) : SourceEventKind::Other;
        event.action=step%6;event.id=rng()%4 ? tables.ids[rng()%8] : rng();
        event.locator=rng()%8;event.useNpcVersion=rng()%2;event.initiator="Hero movement";event.locatorName="foot_l";
        if (step%6==0 && n%2==0) {
          // Dedicated retained distance cases: exact threshold, adjacent floats, missing source, NaN and bypass flags.
          ready=true;event.kind=SourceEventKind::Sound;event.id=1;event.locator=7;event.useNpcVersion=false;
          tables.rows[1].asset=2;tables.rows[1].flags=0;
          Put(tables.nativeRows[1].data(),0,uint64_t(2));Put(tables.nativeRows[1].data(),0x22,uint8_t(0));
          auto& row=tables.policies[1][1];row.maxDistance=1;row.flags=0x80|((n%4==0)?0x800:0);
          const unsigned edge=(n/2)%10;
          row.flags|=edge==8?0x200:edge==9?0x2000:0;
          Put(tables.nativeAssets[1].data(),0x3a,uint16_t(8));Put(tables.nativeAssets[1].data(),0x50,tables.policies[1].data());
          tables.assets[1].rows=tables.policies[1];
          listener={0,0,0};na.positionAvailable=nb.positionAvailable=edge!=3;na.position={1,0,0};
          if(edge==1)na.position[0]=std::bit_cast<float>(0x3f7fffffu);
          if(edge==2)na.position[0]=std::bit_cast<float>(0x3f800001u);
          if(edge==4)na.position[0]=std::bit_cast<float>(0x7fc12345u);
          if(edge==5)na.position[0]=std::bit_cast<float>(0x7f7fffffu);
          if(edge==6)na.position[2]=1;
          if(edge==7)na.position[0]=0;
          nb.position=na.position;
          if(step==0 && sa.count && n%4==0) {
            sa.entries[0].locator=sb.entries[0].locator=7;
            sa.entries[0].source=sb.entries[0].source=0;
            if(sa.count>1) {
              sa.entries[sa.count-1].locator=sb.entries[sb.count-1].locator=7;
              sa.entries[sa.count-1].source=sb.entries[sb.count-1].source=0x8001;
            }
          }
        }
        Put(o.exe.at(0xc0dbe3c),0,listener);tables.metadata[0]=std::byte(ready?4:3);
        alignas(16) std::array<std::byte,0x190> nativeEvent;
        for(auto& x:nativeEvent)x=std::byte(rng());
        Put(nativeEvent.data(),0x130,event.kind==SourceEventKind::Sound?uint64_t(0x3609711f):event.kind==SourceEventKind::Dialog?uint64_t(0xb3badb74):uint64_t(0x12345678));
        Put(nativeEvent.data(),0x138,event.action);Put(nativeEvent.data(),0x150,event.initiator);
        Put(nativeEvent.data(),0x160,event.id);Put(nativeEvent.data(),0x168,event.locatorName);
        Put(nativeEvent.data(),0x174,event.locator);Put(nativeEvent.data(),0x178,uint8_t(event.useNpcVersion));
        const auto beforeEvent=nativeEvent;
        const auto beforeMetadata=tables.metadata;const auto beforeRows=tables.nativeRows;const auto beforeAssets=tables.nativeAssets;
        std::array<uint32_t,4> output{0x11223344,0x55667788,0x99aabbcc,0xddeeff00};
        const uint64_t cb=(uint64_t(rng())<<32)|rng(),user=(uint64_t(rng())<<32)|rng();const uint8_t flag=rng();
        const auto* result=dispatch(a.data(),output.data(),nativeEvent.data(),cb,user,flag);
        SourceEventContext context{sb,Get<uint16_t>(b.data(),0x160),sharedSlot,ready,listener};
        const auto actual=DispatchSourceEvent(context,event,cb,user,flag,nb);
        Put(b.data(),0x154,sb.count);Put(b.data(),0x18c,sharedSlot);
        check(result==output.data() && output[0]==actual.status && uint16_t(output[1])==actual.token && output[2]==0x99aabbcc && output[3]==0xddeeff00,n,step,"return/status/token/guards");
        check(a==b,n,step,"complete component/locator rows/guards");
        check(na.calls==nb.calls&&!na.nameErrors&&!nb.nameErrors,n,step,"ordered native services/empty event-name C string");
        check(nativeEvent==beforeEvent && tables.metadata==beforeMetadata && tables.nativeRows==beforeRows && tables.nativeAssets==beforeAssets,n,step,"event/metadata immutability");
        calls+=na.calls.size();for(const auto& c:na.calls){posts+=c.kind==11;positions+=c.kind==4;removals+=c.kind==6;}
      }
    }
  }
  simd::setcsr(oldCsr);check(badBoundary==0,0,0,"native boundary arguments");
  std::printf("source-event:240000 retained dispatches/%zu calls/%zu posts/%zu position queries/%zu removals/%zu checks/%zu mismatches\n",calls,posts,positions,removals,checks,bad);
  return bad?1:0;
}
