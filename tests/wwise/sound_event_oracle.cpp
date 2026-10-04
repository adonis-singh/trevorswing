// Original event policy and binary search, complete retained output/metadata bytes, no patched functions.
#include "msm2/sound_event.h"
#include "oracle.h"
#include "tse/simd.h"
#include <algorithm>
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
template<class T> void Put(void* p, size_t at, T v) { std::memcpy(static_cast<std::byte*>(p) + at, &v, sizeof v); }
template<class T> T Get(const void* p,size_t at) { T v;std::memcpy(&v,static_cast<const std::byte*>(p)+at,sizeof v);return v; }
struct LoudnessState {
  std::array<std::array<std::byte,0x88>,4> trackers;
  std::array<std::array<std::byte,0x480>,4> contacts;
  std::array<std::array<std::byte,0x48>,4> configs;
  std::array<std::array<std::byte,12*16>,4> rows;
  std::array<std::array<std::byte,8>,4> sources;
  std::byte* Record(unsigned i) { return trackers[i].data()+8; }
  bool operator==(const LoudnessState&) const = default;
};
struct LoudnessCall {
  uint32_t kind,handle,value,material,count;
  uint64_t pointer;
  bool operator==(const LoudnessCall&) const = default;
};
struct LoudnessEnv : GroundMaterialLoudnessEnv {
  LoudnessState state;
  std::vector<LoudnessCall> calls;
  uint32_t mutation=0,tick=0;
  size_t boundaryErrors=0;
  unsigned Owner(const std::byte* pointer) {
    for(unsigned i=0;i<4;++i)if(pointer==state.Record(i)+0x48||pointer==state.Record(i)+0x4c)return i;
    ++boundaryErrors;return 0;
  }
  unsigned Config(const std::byte* pointer) {
    for(unsigned i=0;i<4;++i)if(pointer==state.configs[i].data()+0x30)return i;
    ++boundaryErrors;return 0;
  }
  std::byte* ResolveComponent(std::span<std::byte,4> field) override {
    const unsigned owner=Owner(field.data());
    auto* record=state.Record(owner);
    const uint32_t handle=Get<uint32_t>(field.data(),0);
    const bool ground=field.data()==record+0x4c;
    calls.push_back({ground?0u:1u,handle,0,Get<uint32_t>(record,0x70),0,uint64_t(field.data())});
    ++tick;
    if(mutation&1)Put<uint32_t>(record,0x70,handle%7);
    if((mutation&2)&&!ground)Put<const std::byte*>(record,0x50,state.configs[(tick+owner)%4].data());
    if(mutation&4)Put<uint32_t>(field.data(),0,handle^0x20);
    if(handle&0x80)return nullptr;
    return ground?state.contacts[handle%4].data():state.sources[handle%4].data();
  }
  const std::byte* MaterialRows(std::span<const std::byte,16> field) override {
    const unsigned config=Config(field.data());
    calls.push_back({2,config,0,0,Get<uint32_t>(state.configs[config].data(),0x38),uint64_t(field.data())});
    ++tick;
    if(mutation&8) {
      const unsigned owner=(tick+mutation)%4;
      Put<const std::byte*>(state.Record(owner),0x50,state.configs[(config+1)%4].data());
      Put<uint32_t>(state.Record(owner),0x70,tick%7);
    }
    if(mutation&16)Put<uint32_t>(state.configs[config].data(),0x38,tick%13);
    return state.rows[config].data();
  }
  void Parameter(std::byte* source,uint32_t hash,float value,const char* name,
                 const char* context,float time,uint32_t curve) override {
    boundaryErrors+=hash!=0x3af373a3||std::strcmp(name,"Footstep_Material_Loudness_Reduction")||
      std::strcmp(context,"GroundMaterialLoudnessTracker::UpdateFootstepLoudnessRTPC")||
      std::bit_cast<uint32_t>(time)!=0||curve!=0;
    bool valid=false;for(const auto& item:state.sources)valid|=source==item.data();
    boundaryErrors+=!valid;
    calls.push_back({3,hash,std::bit_cast<uint32_t>(value),0,0,uint64_t(source)});
    ++tick;
    if(mutation&32)Put<uint32_t>(state.Record(tick%4),0x70,tick%7);
    if(mutation&64)Put<uint8_t>(state.Record(tick%4),0x25,uint8_t(tick%4));
  }
};
LoudnessEnv* loudness;
MSABI std::byte* ResolveLoudness(void* field) {
  return loudness->ResolveComponent(std::span<std::byte,4>(static_cast<std::byte*>(field),4));
}
MSABI const std::byte* LoudnessRows(const void* field) {
  return loudness->MaterialRows(std::span<const std::byte,16>(static_cast<const std::byte*>(field),16));
}
MSABI void LoudnessParameter(void* source,uint32_t hash,float value,const char* name,
                            const char* context,float time,uint32_t curve) {
  loudness->Parameter(static_cast<std::byte*>(source),hash,value,name,context,time,curve);
}
}
int main() {
  auto& o = ts::Oracle::get();
  const auto policy = o.fn<MSABI bool (*)(void*, EventPlayPolicy*, uint32_t)>(0x2d331e0);
  std::mt19937 rng(0x2d331e0);
  std::array<std::byte, 0x40000> resources{};
  size_t checks = 0, bad = 0, found = 0, enabled = 0;
  const auto check = [&](bool good, unsigned n, unsigned step, const char* what) {
    ++checks;
    if (!good && bad++ < 12) std::printf("case%u step%u %s differs\n", n, step, what);
  };
  const auto oldCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned n = 0; n < 25000; ++n) {
      std::array<std::byte, 0x68> metadata;
      for (auto& b : metadata) b = std::byte(rng());
      std::array<EventPolicyRow, 129> rows;
      for (auto& row : rows) row = {uint32_t(rng() % 256), uint16_t(rng()), uint16_t(rng()),
                                    std::bit_cast<float>(uint32_t(rng())), uint32_t(rng())};
      std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.event < b.event; });
      const uint16_t count = rng() % 130;
      const bool hasRows = rng() % 5, hasResources = rng() % 3;
      Put(metadata.data(),0x3a,count);
      Put(metadata.data(),0x48,hasResources ? resources.data() : nullptr);
      Put(metadata.data(),0x50,hasRows ? rows.data() : nullptr);
      const auto beforeMetadata = metadata;
      alignas(8) std::array<std::byte, sizeof(EventPlayPolicy) + 16> expected;
      for (auto& b : expected) b = std::byte(rng());
      alignas(8) auto actual = expected;
      for (unsigned step = 0; step < 8; ++step) {
        const uint32_t event = step % 2 && count ? rows[rng() % count].event : rng() % 300;
        if (count && step < 4) {
          // Exercise enabled/disabled, NaN/zero/subnormal and absent resources with retained output.
          const uint16_t index = rng() % count;
          rows[index].flags = step == 0 ? 0 : uint16_t((rng() & 0x7fff) | 0x80);
          rows[index].resourceOffset = step == 1 ? 0 : uint16_t(rng());
          rows[index].maxDistance = step == 2 ? std::bit_cast<float>(0x7fc12345u)
                                           : std::bit_cast<float>(uint32_t(rng()) & 0x807fffffu);
        }
        const auto beforeCallRows = rows;
        bool a = policy(metadata.data(),reinterpret_cast<EventPlayPolicy*>(expected.data()+8),event);
        bool b = ReadEventPlayPolicy(hasRows ? std::span<const EventPolicyRow>(rows).first(count) : std::span<const EventPolicyRow>{},
                                    hasResources ? resources.data() : nullptr,event,*reinterpret_cast<EventPlayPolicy*>(actual.data()+8));
        enabled += a;
        found += hasRows && std::any_of(rows.begin(),rows.begin()+count,[&](const auto& row) { return row.event == event; });
        check(a == b && expected == actual,n,step,"return/retained output/guards");
        check(metadata == beforeMetadata && std::memcmp(rows.data(),beforeCallRows.data(),sizeof rows)==0,n,step,"metadata/row immutability");
      }
    }
  }
  //Full original Footstep defaults and prequeue hook, actual borrowed chain and aliased live IDs.
  const auto defaults=o.fn<MSABI void (*)(void*)>(0x2f5f3d0);
  const auto prepare=o.fn<MSABI void (*)(void*)>(0xc40a20);
  const auto oldType=o.exe.ref<uint64_t>(0xc13e3d8);
  const auto oldHero=o.exe.ref<uint32_t>(0x99c92c0);
  alignas(8) std::array<std::byte,0x1d8+16> storage;
  alignas(8) std::array<std::array<std::byte,32>,8> types;
  std::array<size_t,5> heroOffsets={0x2c,0x144,0x1c0,0x1c4,8};
  size_t matchedTypes=0,localSenders=0,left=0,right=0,idAliases=0,retained=0;
  for(unsigned n=0;n<100000;++n) {
    for(auto& b:storage)b=std::byte(rng());
    for(auto& type:types)for(auto& b:type)b=std::byte(rng());
    auto* event=storage.data()+8;
    uint16_t typeId=uint16_t(rng());
    const uint32_t actor=uint32_t(rng());
    uint32_t hero=(n%3==0)?actor:uint32_t(rng());
    const unsigned count=rng()%9;
    for(unsigned i=0;i<count;++i) {
      Put<uint16_t>(types[i].data(),0,uint16_t(typeId+1+i));
      Put<const std::byte*>(types[i].data(),0x18,i+1<count?types[i+1].data():nullptr);
    }
    const bool matching=count&&n%4!=0;
    if(matching)Put<uint16_t>(types[rng()%count].data(),0,typeId);
    Put<const std::byte*>(event,0x130,count?types[0].data():nullptr);
    Put<uint32_t>(event,0x2c,actor);
    const uint32_t foot=n%5<2?n%5:uint32_t(rng());
    Put<uint32_t>(event,0x1c0,foot);
    uint16_t* actualType=&typeId;
    if(n%7==0) {
      actualType=reinterpret_cast<uint16_t*>(event+0x1c4);
      Put<uint16_t>(event,0x1c4,typeId);++idAliases;
    }
    uint32_t* actualHero=&hero;
    if(n%5==0) { actualHero=reinterpret_cast<uint32_t*>(event+heroOffsets[(n/5)%heroOffsets.size()]);++idAliases; }
    const auto before=storage;
    const auto beforeTypes=types;
    o.exe.ref<uint64_t>(0xc13e3d8)=uint64_t(actualType);
    o.exe.ref<uint32_t>(0x99c92c0)=*actualHero;
    prepare(event);
    const auto expected=storage;
    matchedTypes+=matching;left+=matching&&foot==0;right+=matching&&foot==1;
    localSenders+=Get<uint8_t>(event,0x160)==1&&matching;
    retained+=expected==before;
    storage=before;
    PrepareFootstepAudioEvent(FootstepEventRecord(event,0x1d8),*actualType,o.exe.ref<uint32_t>(0x99c92c0));
    check(storage==expected,n,0,"Footstep prequeue whole record/guards");
    check(types==beforeTypes,n,0,"Footstep type chain unchanged");
    //Retain the prequeue's output for the subtype defaults call, including nonzero masks/reserved words.
    const auto defaultsBefore=storage;
    defaults(event);const auto expectedDefaults=storage;
    storage=defaultsBefore;
    InitializeFootstepAudioFields(FootstepEventRecord(event,0x1d8));
    check(storage==expectedDefaults,n,1,"Footstep defaults/retained fields/guards");
  }
  //Actual global hero cell can overlap the event's written locator/masks: compare read ordering.
  const std::array<size_t,5> writtenOffsets={0x144,0x148,0x160,8,0x18};
  for(unsigned n=0;n<20000;++n) {
    const size_t offset=writtenOffsets[n%writtenOffsets.size()];
    auto* event=reinterpret_cast<std::byte*>(&o.exe.ref<uint32_t>(0x99c92c0))-offset;
    auto* region=event-8;
    std::array<std::byte,0x1d8+16> saved,before,expected;
    std::memcpy(saved.data(),region,saved.size());
    for(auto& b:before)b=std::byte(rng());
    std::memcpy(region,before.data(),before.size());
    uint16_t typeId=uint16_t(rng());
    Put<uint16_t>(types[0].data(),0,typeId);
    Put<const std::byte*>(types[0].data(),0x18,nullptr);
    Put<const std::byte*>(event,0x130,types[0].data());
    const uint32_t foot=n%3;
    Put<uint32_t>(event,0x1c0,foot);
    const uint32_t locator=foot==0?0x6c8e2082:foot==1?0x96811de1:uint32_t(rng());
    Put<uint32_t>(event,0x2c,n%2?locator:uint32_t(rng()));
    o.exe.ref<uint64_t>(0xc13e3d8)=uint64_t(&typeId);
    std::memcpy(before.data(),region,before.size());
    prepare(event);
    std::memcpy(expected.data(),region,expected.size());
    std::memcpy(region,before.data(),before.size());
    PrepareFootstepAudioEvent(FootstepEventRecord(event,0x1d8),typeId,o.exe.ref<uint32_t>(0x99c92c0));
    check(std::memcmp(region,expected.data(),expected.size())==0,n,2,"Footstep live hero alias/order/guards");
    std::memcpy(region,saved.data(),saved.size());
  }
  o.exe.ref<uint64_t>(0xc13e3d8)=oldType;
  o.exe.ref<uint32_t>(0x99c92c0)=oldHero;
  std::printf("footstep-prequeue:100000 retained records/%zu matching types/%zu left/%zu right/%zu local sender results/%zu ID aliases/%zu no-write records/300000 checks\n",matchedTypes,left,right,localSenders,idAliases,retained);
  LoudnessEnv environment;loudness=&environment;
  o.exe.patch_jump(0x29bd7b0,(const void*)&ResolveLoudness);
  o.exe.patch_jump(0x3098730,(const void*)&LoudnessRows);
  o.exe.patch_jump(0x2d38870,(const void*)&LoudnessParameter);
  const auto refresh=o.fn<MSABI void (*)(void*)>(0x3c94d0);
  const auto apply=o.fn<MSABI void (*)(void*)>(0x3c9a20);
  const auto batch=o.fn<MSABI void (*)(std::byte**,int32_t)>(0x3c96d0);
  size_t resolutionCalls=0,rowCalls=0,parameterCalls=0,sourceMisses=0,contactMisses=0;
  for(unsigned n=0;n<60000;++n) {
    auto& state=environment.state;
    for(auto& record:state.trackers)for(auto& b:record)b=std::byte(rng());
    for(auto& record:state.contacts)for(auto& b:record)b=std::byte(rng());
    for(auto& record:state.configs)for(auto& b:record)b=std::byte(rng());
    for(auto& record:state.rows)for(auto& b:record)b=std::byte(rng());
    for(auto& record:state.sources)for(auto& b:record)b=std::byte(rng());
    for(unsigned i=0;i<4;++i) {
      auto* record=state.Record(i);
      Put<uint32_t>(record,0x48,i|(rng()%5==0?0x80:0));
      Put<uint32_t>(record,0x4c,i|(rng()%5==0?0x80:0));
      Put<const std::byte*>(record,0x50,rng()%4?state.configs[i].data():nullptr);
      Put<uint8_t>(record,0x25,uint8_t(rng()));
      Put<uint32_t>(record,0x70,rng()%7);
      Put<uint8_t>(state.contacts[i].data(),0x45f,uint8_t(rng()%4));
      Put<uint32_t>(state.contacts[i].data(),0x420,rng()%7);
      Put<uint32_t>(state.configs[i].data(),0x38,rng()%13);
      for(unsigned j=0;j<12;++j) {
        Put<uint32_t>(state.rows[i].data(),j*16+8,rng()%7);
        Put<uint32_t>(state.rows[i].data(),j*16+12,uint32_t(rng()));
      }
    }
    environment.mutation=n%128;environment.tick=0;environment.calls.clear();environment.boundaryErrors=0;
    const auto before=state;
    std::array<std::byte*,5> records={state.Record(0),state.Record(1),state.Record(2),state.Record(3),nullptr};
    const unsigned count=(n/3)%5;
    if(n%3==0)refresh(records[0]);
    else if(n%3==1)apply(records[0]);
    else batch(records.data(),n%17==0?-1:int32_t(count));
    const auto expected=state;const auto expectedCalls=environment.calls;const auto expectedTick=environment.tick;
    const auto expectedErrors=environment.boundaryErrors;
    for(const auto& call:expectedCalls) {
      resolutionCalls+=call.kind<2;rowCalls+=call.kind==2;parameterCalls+=call.kind==3;
      contactMisses+=call.kind==0&&(call.handle&0x80);sourceMisses+=call.kind==1&&(call.handle&0x80);
    }
    state=before;environment.tick=0;environment.calls.clear();environment.boundaryErrors=0;
    if(n%3==0)UpdateGroundMaterialLoudness(GroundMaterialLoudnessRecord(records[0],0x78),environment);
    else if(n%3==1)ApplyGroundMaterialLoudness(GroundMaterialLoudnessRecord(records[0],0x78),environment);
    else UpdateGroundMaterialLoudnessBatch(std::span(records).first(n%17==0?0:count),environment);
    check(state==expected,n,3,"loudness whole tracker/contact/config/rows/source/guards");
    check(environment.calls==expectedCalls&&environment.tick==expectedTick,n,3,"loudness service args/order/reloads");
    check(!expectedErrors&&!environment.boundaryErrors,n,3,"loudness actual registry/config/parameter boundaries");
  }
  std::printf("ground-material-loudness:60000 retained entries/20000 each root/%zu resolves/%zu row reads/%zu parameters/%zu contact misses/%zu sound misses/180000 checks\n",resolutionCalls,rowCalls,parameterCalls,contactMisses,sourceMisses);
  simd::setcsr(oldCsr);
  std::printf("sound-event-policy+footstep:400000 policy queries/120000 footstep records/60000 loudness entries/%zu matching policies/%zu enabled policies/%zu combined checks/%zu mismatches\n",found,enabled,checks,bad);
  return bad ? 1 : 0;
}
