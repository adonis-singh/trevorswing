// Original event policy and binary search, complete retained output/metadata bytes, no patched functions.
#include "msm2/sound_event.h"
#include "msm2/source_pool.h"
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

struct ConduitState {
  std::array<std::byte,0x278> component;
  std::array<std::byte,0x1a8> response;
  std::array<std::array<std::byte,0xd0>,3> actors;
  std::array<std::array<std::byte,0x1a0>,3> sounds;
  std::byte* Component() { return component.data()+8; }
  std::byte* Response() { return response.data()+8; }
  bool operator==(const ConduitState&) const = default;
};
struct ConduitCall {
  uint32_t kind,a,b,c,d,e,f;
  uint64_t pointer;
  std::string name,value,context;
  bool operator==(const ConduitCall&) const = default;
};
struct ConduitEnv : ConduitWwiseResponseEnv {
  ConduitState state;
  std::vector<ConduitCall> calls;
  std::array<std::array<char,40>,4> strings{};
  uint32_t mutation=0,tick=0;
  size_t boundaryErrors=0;
  static uint32_t ActorId(const void* p) {
    return (uint32_t(Get<uint16_t>(p,8)&0x7ff)<<20)|(Get<uint32_t>(p,12)&0xfffff);
  }
  unsigned Actor(const std::byte* actor) {
    for(unsigned i=0;i<3;++i)if(actor==state.actors[i].data())return i;
    ++boundaryErrors;return 0;
  }
  static std::string Text(const char* name) { return name?name:"<null>"; }
  virtual void Effect(uint32_t kind) {
    ++tick;
    auto* p=state.Response();
    if(kind==2&&(mutation&1)) {
      Put<uint32_t>(p,0x14c,Get<uint32_t>(p,0x14c)^tick);
      Put<uint32_t>(p,0x150,Get<uint32_t>(p,0x150)+tick);
      Put<uint32_t>(p,0x178,Get<uint32_t>(p,0x178)^tick);
    }
    if(kind==2&&(mutation&2))for(auto& source:state.sounds)
      Put<uint32_t>(source.data(),0x154,(tick+Get<uint32_t>(source.data(),0x154))%7);
    if(kind==2&&(mutation&4))for(auto& source:state.sounds)for(unsigned j=0;j<6;++j)
      Put<uint32_t>(source.data(),0x48+12*j,Get<uint32_t>(source.data(),0x48+12*j)^tick);
    if(kind==0&&(mutation&8)) {
      Put<std::byte*>(state.Component(),0x10,state.actors[tick%3].data());
      for(auto& actor:state.actors)Put<uint16_t>(actor.data(),0x88,Get<uint16_t>(actor.data(),0x88)^1);
    }
    if(kind==1&&(mutation&16)) {
      Put<uint32_t>(p,0x140,ActorId(state.actors[tick%3].data()));
      Put<uint32_t>(p,0x14c,tick);
    }
    if(kind==3&&(mutation&32)) {
      Put<uint32_t>(p,0x14c,tick+0x100);
      Put<const char*>(p,0x180,strings[tick%4].data());
      Put<const char*>(p,0x168,tick%3?strings[(tick+1)%4].data():nullptr);
    }
    if(kind>=4&&(mutation&64)) {
      for(auto& source:state.sounds)Put<uint32_t>(source.data(),0x154,tick%7);
      Put<uint32_t>(p,0x14c,Get<uint32_t>(p,0x14c)^tick);
    }
  }
  std::byte* ResolveActor(uint32_t id) override {
    calls.push_back({0,id,0,0,0,0,0,0,{},{},{}});
    std::byte* actor=nullptr;
    for(auto& item:state.actors)if(ActorId(item.data())==id)actor=item.data();
    Effect(0);return actor;
  }
  std::byte* ConduitSoundComponent(ConduitComponentRecord record) override {
    boundaryErrors+=record.data()!=state.Component();
    const uint8_t slot=Get<uint8_t>(record.data(),0x234);
    calls.push_back({1,slot,0,0,0,0,0,uint64_t(record.data()),{},{},{}});
    Effect(1);return slot<3?state.sounds[slot].data():nullptr;
  }
  std::byte* ActorSoundComponent(std::byte* actor,bool indexed) override {
    const unsigned i=Actor(actor);
    calls.push_back({1,i,uint32_t(indexed),1,0,0,0,uint64_t(actor),{},{},{}});
    Effect(1);return mutation&128?nullptr:state.sounds[i].data();
  }
  const char* String(std::span<const std::byte,16> field) override {
    const auto* p=state.Response();
    boundaryErrors+=field.data()!=p+0x158&&field.data()!=p+0x168&&field.data()!=p+0x180;
    const char* text=Get<const char*>(field.data(),0);
    calls.push_back({2,uint32_t(field.data()-p),0,0,0,0,0,uint64_t(field.data()),Text(text),{}, {}});
    Effect(2);return text;
  }
  bool HasField(ConduitWwiseResponseRecord record,uint32_t bit) override {
    boundaryErrors+=record.data()!=state.Response()||bit!=0x12;
    const bool has=(Get<uint64_t>(record.data(),8)>>bit)&1;
    calls.push_back({3,bit,uint32_t(has),0,0,0,0,uint64_t(record.data()),{},{},{}});
    Effect(3);return has;
  }
  void Parameter(uint32_t source,uint32_t hash,float value,const char* name,const char* context,
                 float time,uint32_t curve) override {
    boundaryErrors+=std::bit_cast<uint32_t>(time)!=0||curve!=0;
    calls.push_back({4,source,hash,std::bit_cast<uint32_t>(value),std::bit_cast<uint32_t>(time),curve,0,0,Text(name),{},Text(context)});
    Effect(4);
  }
  void State(uint32_t group,uint32_t value,const char* groupName,const char* valueName,const char* context) override {
    calls.push_back({5,group,value,0,0,0,0,0,Text(groupName),Text(valueName),Text(context)});Effect(5);
  }
  void Switch(uint32_t source,uint32_t group,uint32_t value,const char* groupName,const char* valueName,const char* context) override {
    calls.push_back({6,source,group,value,0,0,0,0,Text(groupName),Text(valueName),Text(context)});Effect(6);
  }
  void Trigger(uint32_t source,uint32_t hash,const char* name,const char* context) override {
    calls.push_back({7,source,hash,0,0,0,0,0,Text(name),{},Text(context)});Effect(7);
  }
};

struct ConduitSoundState {
  std::array<std::array<std::byte,0x80>,3> roots;
  std::array<SourceRecord,3> sources;
  std::array<std::byte,0x1e8> original;
  std::array<std::byte,0x68> lookup;
  std::array<uint32_t,8> ids;
  std::array<std::array<std::byte,36>,8> rows;
  std::array<std::array<std::byte,0x70>,4> banks;
  std::array<uint32_t,4> indexes;
  std::array<uint64_t,3> keys;
  bool operator==(const ConduitSoundState& other) const {
    for(unsigned i=0;i<3;++i)if(sources[i].bytes!=other.sources[i].bytes)return false;
    return roots==other.roots&&original==other.original&&lookup==other.lookup&&ids==other.ids&&
      rows==other.rows&&banks==other.banks&&indexes==other.indexes&&keys==other.keys;
  }
};
struct ConduitSoundEnv : ConduitEnv,ConduitSoundResponseEnv {
  ConduitSoundState extra;
  const std::byte** lookupSlot=nullptr;
  size_t actorRoot=0;
  std::byte* ResolveActor(uint32_t id) override { return ConduitEnv::ResolveActor(id); }
  std::byte* ConduitSoundComponent(ConduitComponentRecord c) override { return ConduitEnv::ConduitSoundComponent(c); }
  std::byte* ActorSoundComponent(std::byte* a,bool indexed) override { return ConduitEnv::ActorSoundComponent(a,indexed); }
  void Switch(uint32_t source,uint32_t group,uint32_t value,const char* groupName,const char* valueName,const char* context) override {
    ConduitEnv::Switch(source,group,value,groupName,valueName,context);
  }
  void Effect(uint32_t kind) override {
    ++tick;auto* p=state.Response();
    if(kind==2&&(mutation&1)) {
      Put<uint32_t>(p,0x158,(Get<uint32_t>(p,0x158)+tick)%12);
      Put<uint8_t>(p,0x180,uint8_t(tick&1));
      Put<uint8_t>(state.Component(),0x264,uint8_t((tick>>1)&1));
    }
    if(kind==2&&(mutation&2))for(auto& sound:state.sounds)
      Put<uint32_t>(sound.data(),0x154,(Get<uint32_t>(sound.data(),0x154)+tick)%7);
    if(kind==2&&(mutation&4)) {
      for(auto& sound:state.sounds)for(unsigned i=0;i<6;++i)
        Put<uint32_t>(sound.data(),0x48+i*12,Get<uint32_t>(sound.data(),0x48+i*12)^tick);
      *lookupSlot=tick%3?extra.lookup.data():nullptr;
    }
    if(kind==0&&(mutation&8)) {
      Put<std::byte*>(state.Component(),0x10,state.actors[tick%3].data());
      for(auto& actor:state.actors)Put<uint16_t>(actor.data(),0x88,Get<uint16_t>(actor.data(),0x88)^1);
    }
    if(kind==1&&(mutation&16)) {
      Put<uint32_t>(p,0x16c,tick%5);
      Put<uint32_t>(extra.original.data()+8,0x34,tick%5);
    }
    if(kind==8&&(mutation&32)) {
      auto* root=Get<std::byte*>(state.actors[actorRoot].data(),0);
      if(root)Put<uint32_t>(root,0x30,Get<uint32_t>(root,0x30)^tick);
      for(auto& row:extra.sources)Put<uint32_t>(row.bytes.data(),4,Get<uint32_t>(row.bytes.data(),4)^tick);
    }
    if(kind==6&&(mutation&64))for(auto& sound:state.sounds)Put<uint32_t>(sound.data(),0x154,tick%7);
    if(kind==11&&(mutation&128)) {
      Put<uint32_t>(p,0x158,(Get<uint32_t>(p,0x158)+tick)%12);
      Put<const char*>(p,0x148,strings[tick%4].data());
    }
  }
  const char* String(std::span<const std::byte,16> field) override {
    const auto* p=state.Response();
    boundaryErrors+=field.data()!=p+0x148&&field.data()!=p+0x160&&field.data()!=p+0x170;
    const char* text=Get<const char*>(field.data(),0);
    calls.push_back({2,uint32_t(field.data()-p),0,0,0,0,0,uint64_t(field.data()),Text(text),{},{}});
    Effect(2);return text;
  }
  uint64_t ActorKey(std::byte* actor) override {
    const auto i=Actor(actor);const uint64_t key=extra.keys[i];
    calls.push_back({9,i,0,0,0,0,0,key,{},{},{}});Effect(9);return key;
  }
  bool HasPosition(std::span<const std::byte> field,uint32_t index) override {
    boundaryErrors+=field.data()!=state.Response()+0x48||index!=0;
    const bool valid=Get<uint8_t>(state.Response(),0x40)&1;
    calls.push_back({3,index,uint32_t(valid),0,0,0,0,uint64_t(field.data()),{},{},{}});Effect(3);return valid;
  }
  const std::byte* ActorPosition(std::byte* actor) override {
    const unsigned i=Actor(actor);
    calls.push_back({10,i,0,0,0,0,0,uint64_t(actor),{},{},{}});Effect(10);
    return extra.roots[i].data()+0x30;
  }
  void SetActorPosition(std::byte* root,std::span<const std::byte,12> position) override {
    std::array<std::byte,12> copy;std::memcpy(copy.data(),position.data(),12);
    bool found=false;
    for(unsigned i=0;i<3;++i)if(root==extra.roots[i].data()||root==reinterpret_cast<std::byte*>(extra.sources[i].bytes.data())) {
      found=true;actorRoot=i;
    }
    boundaryErrors+=!found;
    calls.push_back({12,Get<uint32_t>(copy.data(),0),Get<uint32_t>(copy.data(),4),Get<uint32_t>(copy.data(),8),0,0,0,uint64_t(root),{},{},{}});
    std::memcpy(root+0x30,copy.data(),12);Effect(12);
  }
  uint32_t FindLocator(std::byte* sound,uint32_t locator) override {
    calls.push_back({13,locator,0,0,0,0,0,uint64_t(sound),{},{},{}});Effect(13);
    return locator^0x100;
  }
  uint32_t AcquireLocator(std::byte* sound,uint32_t locator,const char* name) override {
    bool found=false;for(auto& item:state.sounds)found|=item.data()==sound;boundaryErrors+=!found;
    calls.push_back({14,locator,Get<uint32_t>(sound,0x154),0,0,0,0,uint64_t(sound),Text(name),{},{}});
    const unsigned count=Get<uint32_t>(sound,0x154);
    if(count<6) {
      Put<uint32_t>(sound,0x48+count*12,locator^0x200);
      Put<uint32_t>(sound,0x4c+count*12,locator);
      Put<uint32_t>(sound,0x154,count+1);
    }
    Effect(14);return locator^0x200;
  }
  SourceRecord* Source(uint32_t handle) override {
    auto* row=&extra.sources[handle%3];
    calls.push_back({15,handle,0,0,0,0,0,uint64_t(row),{},{},{}});Effect(15);return row;
  }
  void QueuePosition(uint32_t key,const std::array<float,4>& info) override {
    calls.push_back({8,key,std::bit_cast<uint32_t>(info[0]),std::bit_cast<uint32_t>(info[1]),std::bit_cast<uint32_t>(info[2]),std::bit_cast<uint32_t>(info[3]),0,0,{},{},{}});
    Effect(8);
  }
  const std::byte* ResolveEventBank(uint64_t identity) override {
    calls.push_back({11,uint32_t(identity),0,0,0,0,0,identity,{},{},{}});Effect(11);
    return identity>=1&&identity<=4?extra.banks[identity-1].data():nullptr;
  }
  SourceEventResult PostEvent(uint32_t handle,uint64_t bank,uint32_t event,const char* name,const char* context,
                             uint64_t callback,uint64_t user,uint16_t token,uint32_t flags) override {
    boundaryErrors+=callback!=0||user!=0||token!=0xffff;
    calls.push_back({16,handle,event,token,flags,0,0,bank,Text(name),{},Text(context)});Effect(16);
    return {tick,uint16_t(tick)};
  }
};
ConduitSoundEnv* conduitSound;
MSABI uint64_t ConduitActorKey(void* actor) { return conduitSound->ActorKey(static_cast<std::byte*>(actor)); }
MSABI bool ConduitPositionPresent(const void* field,uint32_t index) {
  return conduitSound->HasPosition(std::span<const std::byte>(static_cast<const std::byte*>(field),0xc0),index);
}
MSABI const std::byte* ConduitActorPosition(void* actor) { return conduitSound->ActorPosition(static_cast<std::byte*>(actor)); }
MSABI void ConduitActorSetPosition(void* root,const void* position) {
  conduitSound->SetActorPosition(static_cast<std::byte*>(root),std::span<const std::byte,12>(static_cast<const std::byte*>(position),12));
}
MSABI uint32_t* ConduitLocator(void* sound,uint32_t* out,uint32_t locator) {
  *out=conduitSound->FindLocator(static_cast<std::byte*>(sound),locator);return out;
}
MSABI uint32_t* ConduitAcquire(void* sound,uint32_t* out,uint32_t locator,const char* name) {
  *out=conduitSound->AcquireLocator(static_cast<std::byte*>(sound),locator,name);return out;
}
MSABI SourceRecord* ConduitFindSource(uint32_t* handle) { return conduitSound->Source(*handle); }
MSABI void ConduitQueuePosition(void* manager,uint32_t key,const std::array<float,4>* info) {
  extern uint64_t conduitNativeBase;
  conduitSound->boundaryErrors+=uint64_t(manager)!=conduitNativeBase+0xc0de098;
  conduitSound->QueuePosition(key,*info);
}
MSABI uint32_t* ConduitBank(void* manager,uint64_t id) {
  extern uint64_t conduitNativeBase;
  conduitSound->boundaryErrors+=uint64_t(manager)!=conduitNativeBase+0x9f6adc8;
  const auto* bank=conduitSound->ResolveEventBank(id);
  return bank?&conduitSound->extra.indexes[id-1]:nullptr;
}
MSABI void* ConduitPost(void* out,uint32_t handle,uint64_t bank,uint32_t event,const char* name,const char* context,
                       uint64_t callback,uint64_t user,uint16_t token,uint32_t flags) {
  const auto result=conduitSound->PostEvent(handle,bank,event,name,context,callback,user,token,flags);
  Put(out,0,result.status);Put(out,4,result.token);return out;
}
struct ConduitCacheState {
  ConduitState objects;
  std::array<std::array<std::byte,0x30>,3> configs,settings,classes;
  bool operator==(const ConduitCacheState&) const = default;
};
struct ConduitCacheEnv : ConduitSourceCacheEnv {
  ConduitCacheState state;
  std::vector<ConduitCall> calls;
  uint32_t mutation=0,tick=0;
  size_t boundaryErrors=0;
  unsigned Actor(const std::byte* actor) {
    for(unsigned i=0;i<3;++i)if(actor==state.objects.actors[i].data())return i;
    ++boundaryErrors;return 0;
  }
  unsigned Sound(const std::byte* sound) {
    for(unsigned i=0;i<3;++i)if(sound==state.objects.sounds[i].data())return i;
    ++boundaryErrors;return 0;
  }
  void Effect(unsigned kind) {
    ++tick;auto* c=state.objects.Component();
    if((kind==0&&(mutation&1))||(kind==4&&(mutation&8))||(kind==5&&(mutation&16))) {
      Put<std::byte*>(c,0x10,state.objects.actors[tick%3].data());
      Put<uintptr_t>(c,8,uintptr_t(state.configs[tick%3].data())|(tick&1));
    }
    if(kind==1&&(mutation&2))Put<uint32_t>(c,0x258,tick%4);
    if(kind==3&&(mutation&4)) {
      Put<uint8_t>(c,0x264,uint8_t(tick&1));
      auto* owner=Get<std::byte*>(c,0x10);
      Put<uint32_t>(owner,0x10,Get<uint32_t>(owner,0x10)^0x400);
    }
    if(kind==6&&(mutation&32)) {
      Put<uint32_t>(c,0x25c,tick%7);Put<uint8_t>(c,0x260,uint8_t(tick));
    }
    if(kind==7&&(mutation&64)) {
      Put<uint32_t>(c,0x25c,(tick+1)%7);
      for(auto& sound:state.objects.sounds)Put<uint16_t>(sound.data(),0x160,uint16_t(tick));
    }
    if(kind==9&&(mutation&128)) {
      Put<uint8_t>(c,0x260,uint8_t(tick&1));
      for(auto& sound:state.objects.sounds)Put<uint32_t>(sound.data(),0x1c,tick^0xf1234567);
    }
  }
  std::byte* ResolveComponent(std::span<std::byte,4> field) override {
    boundaryErrors+=field.data()!=state.objects.Component()+0x258;
    const uint32_t handle=Get<uint32_t>(field.data(),0);
    calls.push_back({0,handle,0,0,0,0,0,uint64_t(field.data()),{},{},{}});
    Effect(0);return handle<3?state.objects.sounds[handle].data():nullptr;
  }
  const std::byte* ComponentClass(std::byte* component) override {
    const unsigned i=Sound(component);
    calls.push_back({1,i,0,0,0,0,0,uint64_t(component),{},{},{}});
    Effect(1);return state.classes[i].data();
  }
  bool IsSoundSourceClass(const std::byte* info) override {
    unsigned i=0;while(i<3&&info!=state.classes[i].data())++i;
    boundaryErrors+=i==3;if(i==3)i=0;
    const uint8_t match=Get<uint8_t>(info,0);
    calls.push_back({2,i,match,0,0,0,0,uint64_t(info),{},{},{}});
    Effect(2);return match!=0;
  }
  std::byte* ActorSoundComponent(std::byte* actor,bool indexed) override {
    const unsigned i=Actor(actor);const uint8_t target=Get<uint8_t>(actor,0xc0);
    calls.push_back({3,i,uint32_t(indexed),target,0,0,0,uint64_t(actor),{},{},{}});
    Effect(3);return target<3?state.objects.sounds[target].data():nullptr;
  }
  void ConstructPrius(ConduitSoundPrius prius) override {
    for(unsigned i=0;i<prius.size();++i)prius[i]=std::byte(i*11+mutation);
    calls.push_back({4,0,0,0,0,0,0,0,{},{},{}});Effect(4);
  }
  void InitializePrius(ConduitSoundPrius prius) override {
    Put<uint32_t>(prius.data(),0x40,12);Put<uint16_t>(prius.data(),0x14,1);
    calls.push_back({5,0,0,0,0,0,0,0,std::string(reinterpret_cast<const char*>(prius.data()),prius.size()),{},{}});Effect(5);
  }
  std::byte* CreateSoundComponent(std::byte* actor,ConduitSoundPrius prius) override {
    const unsigned i=Actor(actor);const uint8_t target=Get<uint8_t>(actor,0xc1);
    calls.push_back({6,i,target,0,0,0,0,uint64_t(actor),std::string(reinterpret_cast<const char*>(prius.data()),prius.size()),{},{}});
    Effect(6);return target<3?state.objects.sounds[target].data():nullptr;
  }
  void ReleasePrius(ConduitSoundPrius prius) override {
    calls.push_back({7,0,0,0,0,0,0,0,std::string(reinterpret_cast<const char*>(prius.data()),prius.size()),{},{}});
    Put<uint32_t>(prius.data(),0x28,0);Put<uint32_t>(prius.data(),0x38,0);Effect(7);
  }
  void DestroyPrius(ConduitSoundPrius prius) override {
    calls.push_back({8,0,0,0,0,0,0,0,std::string(reinterpret_cast<const char*>(prius.data()),prius.size()),{},{}});Effect(8);
  }
  void AcquireLocator(std::byte* component,uint32_t locator,const char* name) override {
    const unsigned i=Sound(component);const uint32_t count=Get<uint32_t>(component,0x154);
    boundaryErrors+=name!=nullptr;
    calls.push_back({9,i,locator,count,0,0,0,uint64_t(component),{},{},{}});
    if(count<16) {
      Put<uint32_t>(component,0x48+count*12,tick^0x8e001);Put<uint32_t>(component,0x4c+count*12,locator);
      Put<uint32_t>(component,0x154,count+1);
    }
    Effect(9);
  }
};
ConduitCacheEnv* conduitCache;
MSABI std::byte* CacheResolve(void* field) { return conduitCache->ResolveComponent(std::span<std::byte,4>(static_cast<std::byte*>(field),4)); }
MSABI const std::byte* CacheClass(void* component) { return conduitCache->ComponentClass(static_cast<std::byte*>(component)); }
MSABI bool CacheIsSound(const std::byte* info,const void* type) {
  extern uint64_t conduitNativeBase;
  conduitCache->boundaryErrors+=uint64_t(type)!=conduitNativeBase+0xc0db720;
  return conduitCache->IsSoundSourceClass(info);
}
MSABI std::byte* CacheFindSound(void* list,const void* type) {
  extern uint64_t conduitNativeBase;
  conduitCache->boundaryErrors+=uint64_t(type)!=conduitNativeBase+0xc0db720;
  return conduitCache->ActorSoundComponent(static_cast<std::byte*>(list)-0x80,true);
}
MSABI std::byte* CacheFindSoundList(void* list,const void* type) {
  extern uint64_t conduitNativeBase;
  conduitCache->boundaryErrors+=uint64_t(type)!=conduitNativeBase+0xc0db720;
  return conduitCache->ActorSoundComponent(static_cast<std::byte*>(list)-0x58,false);
}
MSABI void* CacheConstruct(std::byte* prius) { conduitCache->ConstructPrius(ConduitSoundPrius(prius,0x60));return prius; }
MSABI bool CacheInitialize(std::byte* prius) { conduitCache->InitializePrius(ConduitSoundPrius(prius,0x60));return true; }
MSABI std::byte* CacheCreate(std::byte* actor,const void* type,std::byte* prius) {
  extern uint64_t conduitNativeBase;
  conduitCache->boundaryErrors+=uint64_t(type)!=conduitNativeBase+0xc0db720;
  return conduitCache->CreateSoundComponent(actor,ConduitSoundPrius(prius,0x60));
}
MSABI void CacheRelease(std::byte* prius) { conduitCache->ReleasePrius(ConduitSoundPrius(prius,0x60)); }
MSABI void CacheDestroy(std::byte* prius) { conduitCache->DestroyPrius(ConduitSoundPrius(prius,0x60)); }
MSABI uint32_t* CacheAcquire(std::byte* component,uint32_t* out,uint32_t locator,const char* name) {
  conduitCache->AcquireLocator(component,locator,name);*out=0x8e001;return out;
}

ConduitEnv* conduit;
uint64_t conduitNativeBase;
MSABI std::byte* ConduitActor(uint32_t* id) { return conduit->ResolveActor(*id); }
MSABI std::byte* ConduitSource(void* c) {
  return conduit->ConduitSoundComponent(ConduitComponentRecord(static_cast<std::byte*>(c),0x268));
}
MSABI std::byte* ConduitFindSound(void* list,void* type) {
  conduit->boundaryErrors+=uint64_t(type)!=conduitNativeBase+0xc0db720;
  return conduit->ActorSoundComponent(static_cast<std::byte*>(list)-0x80,true);
}
MSABI std::byte* ConduitFindSoundList(void* list,void* type) {
  conduit->boundaryErrors+=uint64_t(type)!=conduitNativeBase+0xc0db720;
  return conduit->ActorSoundComponent(static_cast<std::byte*>(list)-0x58,false);
}
MSABI const char* ConduitString(const void* field) {
  return conduit->String(std::span<const std::byte,16>(static_cast<const std::byte*>(field),16));
}
MSABI bool ConduitHasField(void* record,uint32_t bit) {
  return conduit->HasField(ConduitWwiseResponseRecord(static_cast<std::byte*>(record),0x198),bit);
}
MSABI bool ConduitParameter(uint32_t source,uint32_t hash,float value,const char* name,
                            const char* context,float time,uint32_t curve) {
  conduit->Parameter(source,hash,value,name,context,time,curve);return true;
}
MSABI bool ConduitStateCall(uint32_t group,uint32_t value,const char* groupName,const char* valueName,const char* context) {
  conduit->State(group,value,groupName,valueName,context);return true;
}
MSABI bool ConduitSwitch(uint32_t source,uint32_t group,uint32_t value,const char* groupName,const char* valueName,const char* context) {
  conduit->Switch(source,group,value,groupName,valueName,context);return true;
}
MSABI bool ConduitTrigger(uint32_t source,uint32_t hash,const char* name,const char* context) {
  conduit->Trigger(source,hash,name,context);return true;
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
  ConduitEnv conduitEnvironment;conduit=&conduitEnvironment;
  conduitNativeBase=o.exe.base;
  for(unsigned i=0;i<4;++i)for(unsigned j=0;j<39;++j)
    conduit->strings[i][j]=i==0?char('A'+j%26):char(1+(i*71+j*13)%255);
  std::array<const void*,16> responseVtable{};responseVtable[15]=(const void*)&ConduitHasField;
  o.exe.set_import("api-ms-win-crt-string-l1-1-0.dll!tolower",o.crt<const void*>("tolower"));
  o.exe.patch_jump(0x28a8970,(const void*)&ConduitActor);
  std::array<std::byte,12> cacheBody;std::memcpy(cacheBody.data(),o.exe.at(0x29cd3f0),cacheBody.size());
  o.exe.patch_jump(0x29cd3f0,(const void*)&ConduitSource);
  o.exe.patch_jump(0x29bd860,(const void*)&ConduitFindSound);
  o.exe.patch_jump(0x29bea20,(const void*)&ConduitFindSoundList);
  o.exe.patch_jump(0x3098730,(const void*)&ConduitString);
  o.exe.patch_jump(0x2d53300,(const void*)&ConduitParameter);
  o.exe.patch_jump(0x2d53550,(const void*)&ConduitStateCall);
  o.exe.patch_jump(0x2d536a0,(const void*)&ConduitSwitch);
  o.exe.patch_jump(0x2d53810,(const void*)&ConduitTrigger);
  const auto dispatch=o.fn<MSABI void (*)(void*,void*,const char*)>(0x29cc5b0);
  std::array<size_t,8> conduitCalls{};
  size_t dynamicSwitches=0,globalCalls=0,noWrite=0;
  for(unsigned n=0;n<120000;++n) {
    auto& state=conduit->state;
    if(n%4==0) {
      for(auto& b:state.component)b=std::byte(rng());
      for(auto& b:state.response)b=std::byte(rng());
      for(auto& record:state.actors)for(auto& b:record)b=std::byte(rng());
      for(auto& record:state.sounds)for(auto& b:record)b=std::byte(rng());
      for(unsigned i=0;i<3;++i) {
        Put<uint16_t>(state.actors[i].data(),8,uint16_t(1+rng()%0x7ff));
        Put<uint32_t>(state.actors[i].data(),12,i);
      }
    }
    auto* c=state.Component();auto* p=state.Response();
    Put<const void*>(p,0,responseVtable.data());
    for(unsigned i=0;i<3;++i) {
      Put<uint16_t>(state.actors[i].data(),0x88,uint16_t(rng()%2));
      Put<uint32_t>(state.sounds[i].data(),0x154,rng()%7);
      for(unsigned j=0;j<6;++j)Put<uint32_t>(state.sounds[i].data(),0x48+j*12,uint32_t(rng()));
    }
    const unsigned owner=rng()%3;
    Put<std::byte*>(c,0x10,state.actors[owner].data());
    Put<uint8_t>(c,0x234,uint8_t(rng()%4));
    const uint32_t kind=n%6==5?UINT32_MAX:n%6;
    Put<uint32_t>(p,0x148,kind);
    const uint32_t target=(n/6)%3==0?ConduitEnv::ActorId(state.actors[owner].data()):
      (n/6)%3==1?ConduitEnv::ActorId(state.actors[(owner+1)%3].data()):UINT32_MAX;
    Put<uint32_t>(p,0x140,target);
    Put<uint32_t>(p,0x14c,uint32_t(rng()));Put<uint32_t>(p,0x150,uint32_t(rng()));
    Put<uint32_t>(p,0x178,uint32_t(rng()));
    for(const auto at:{0x158,0x168,0x180})
      Put<const char*>(p,at,rng()%7?conduit->strings[rng()%4].data():nullptr);
    //Kind3 must cover owning, foreign and missing targets independently of the six-kind cycle.
    if(kind==3)Put<uint32_t>(p,0x140,n%5<3?ConduitEnv::ActorId(state.actors[owner].data()):target);
    const char* context=n%7?"Conduit fixture":nullptr;
    conduit->mutation=(n/6)%256;conduit->tick=0;conduit->calls.clear();conduit->boundaryErrors=0;
    const auto before=state;
    dispatch(c,p,context);
    const auto expected=state;const auto expectedCalls=conduit->calls;const auto expectedTick=conduit->tick;
    const auto expectedErrors=conduit->boundaryErrors;
    noWrite+=expectedCalls.empty();
    for(const auto& call:expectedCalls) {
      ++conduitCalls[call.kind];dynamicSwitches+=call.kind==3&&call.b;
      globalCalls+=((call.kind==4||call.kind==7)&&call.a==0x8004);
    }
    state=before;conduit->tick=0;conduit->calls.clear();conduit->boundaryErrors=0;
    DispatchConduitWwiseResponse(ConduitComponentRecord(c,0x268),ConduitWwiseResponseRecord(p,0x198),context,*conduit);
    check(state==expected,n,4,"Conduit whole component/event/actor/source/guards");
    check(conduit->calls==expectedCalls&&conduit->tick==expectedTick,n,4,"Conduit service args/order/reloads");
    check(!expectedErrors&&!conduit->boundaryErrors,n,4,"Conduit actual actor/string/source/backend boundaries");
  }
  check(globalCalls>1000&&dynamicSwitches>1000&&noWrite>40000&&conduitCalls[4]>1000&&conduitCalls[5]==20000&&conduitCalls[6]>1000&&conduitCalls[7]>1000,0,4,"Conduit branch coverage");
  std::printf("conduit-wwise:120000 retained entries/%zu resolves/%zu source lookups/%zu strings/%zu field queries/%zu parameters/%zu states/%zu switches/%zu triggers/%zu dynamic switches/%zu global-source calls/%zu no-call entries/360000 checks\n",
    conduitCalls[0],conduitCalls[1],conduitCalls[2],conduitCalls[3],conduitCalls[4],conduitCalls[5],conduitCalls[6],conduitCalls[7],dynamicSwitches,globalCalls,noWrite);
  ConduitSoundEnv soundEnvironment;conduitSound=&soundEnvironment;conduit=&soundEnvironment;
  conduitSound->lookupSlot=&o.exe.ref<const std::byte*>(0x9f740e8);
  for(unsigned i=0;i<4;++i)for(unsigned j=0;j<39;++j)conduitSound->strings[i][j]=i==0?0:char(1+(i*79+j*17)%255);
  o.fn<MSABI void (*)()>(0x294fa0)();
  o.exe.ref<uint64_t>(0x9f6ae00)=uint64_t(conduitSound->extra.banks.data());
  o.exe.ref<uint64_t>(0x9f6ae08)=0x70;
  o.exe.patch_jump(0x28a5390,(const void*)&ConduitActorKey);
  o.exe.patch_jump(0x30461a0,(const void*)&ConduitPositionPresent);
  o.exe.patch_jump(0x378800,(const void*)&ConduitActorPosition);
  o.exe.patch_jump(0x2cf6a30,(const void*)&ConduitActorSetPosition);
  o.exe.patch_jump(0x2d36dd0,(const void*)&ConduitLocator);
  o.exe.patch_jump(0x2d370d0,(const void*)&ConduitAcquire);
  o.exe.patch_jump(0x2d4c6e0,(const void*)&ConduitFindSource);
  o.exe.patch_jump(0x3158560,(const void*)&ConduitQueuePosition);
  o.exe.patch_jump(0x3093c20,(const void*)&ConduitBank);
  o.exe.patch_jump(0x2d51bf0,(const void*)&ConduitPost);
  const auto soundDispatch=o.fn<MSABI void (*)(void*,const void*,void*,const char*)>(0x29cc9a0);
  std::array<size_t,17> soundCalls{};
  size_t aliasedMatrices=0,aliasedEvents=0;
  for(unsigned n=0;n<100000;++n) {
    simd::setcsr(n<50000?0x1f80:0x9fc0);
    auto& state=conduitSound->state;auto& extra=conduitSound->extra;
    if(n%4==0) {
      for(auto& b:state.component)b=std::byte(rng());
      for(auto& b:state.response)b=std::byte(rng());
      for(auto& record:state.actors)for(auto& b:record)b=std::byte(rng());
      for(auto& record:state.sounds)for(auto& b:record)b=std::byte(rng());
      for(auto& record:extra.roots)for(auto& b:record)b=std::byte(rng());
      for(auto& record:extra.sources)for(auto& b:record.bytes)b=uint8_t(rng());
      for(auto& b:extra.original)b=std::byte(rng());
      for(auto& b:extra.lookup)b=std::byte(rng());
      for(auto& record:extra.rows)for(auto& b:record)b=std::byte(rng());
      for(auto& record:extra.banks)for(auto& b:record)b=std::byte(rng());
      for(unsigned i=0;i<3;++i) {
        Put<uint16_t>(state.actors[i].data(),8,uint16_t(1+rng()%0x7ff));
        Put<uint32_t>(state.actors[i].data(),12,i);
      }
    }
    auto* c=state.Component();auto* p=state.Response();
    for(unsigned i=0;i<3;++i) {
      extra.keys[i]=(n/4+i)%2?0x78cf500e:uint64_t(rng());
      std::byte* root=rng()%5?extra.roots[i].data():nullptr;
      if((n+i)%17==0)root=reinterpret_cast<std::byte*>(extra.sources[i].bytes.data()),++aliasedMatrices;
      Put<std::byte*>(state.actors[i].data(),0,root);
      Put<uint16_t>(state.actors[i].data(),0x88,uint16_t(rng()%2));
      Put<uint32_t>(state.sounds[i].data(),0x154,rng()%7);
      for(unsigned j=0;j<6;++j) {
        Put<uint32_t>(state.sounds[i].data(),0x48+j*12,uint32_t(rng()));
        Put<uint32_t>(state.sounds[i].data(),0x4c+j*12,rng()%5);
        const unsigned material=rng()%4;
        Put<uint32_t>(state.sounds[i].data(),0x50+j*12,rng()%3?NameHash(conduitSound->strings[material].data()):uint32_t(rng()));
      }
    }
    const unsigned owner=rng()%3,target=n%4;
    Put<std::byte*>(c,0x10,state.actors[owner].data());
    Put<uint8_t>(c,0x234,uint8_t(rng()%4));Put<uint8_t>(c,0x264,uint8_t(rng()%2));
    Put<uint32_t>(p,0x140,target<3?ConduitEnv::ActorId(state.actors[target].data()):UINT32_MAX);
    Put<const char*>(p,0x148,rng()%7?conduitSound->strings[rng()%4].data():nullptr);
    Put<const char*>(p,0x160,rng()%7?conduitSound->strings[rng()%4].data():nullptr);
    Put<const char*>(p,0x170,rng()%7?conduitSound->strings[rng()%4].data():nullptr);
    Put<uint32_t>(p,0x16c,rng()%5);Put<uint32_t>(p,0x158,rng()%12);Put<uint8_t>(p,0x180,uint8_t(rng()%2));
    Put<uint32_t>(extra.original.data()+8,0x34,rng()%5);
    extra.ids={0,1,2,3,4,5,8,11};
    for(unsigned i=0;i<8;++i)Put<uint64_t>(extra.rows[i].data(),0,rng()%7);
    for(unsigned i=0;i<4;++i)extra.indexes[i]=i;
    Put<uint8_t>(extra.lookup.data(),0,rng()%4?4:3);
    Put<const void*>(extra.lookup.data(),0x30,extra.ids.data());
    Put<const void*>(extra.lookup.data(),0x40,extra.rows.data());
    Put<uint32_t>(extra.lookup.data(),0x48,rng()%9);
    *conduitSound->lookupSlot=rng()%5?extra.lookup.data():nullptr;
    const std::byte* sourceEvent=n%13?extra.original.data()+8:p;
    aliasedEvents+=sourceEvent==p;
    const char* context=n%7?"Conduit sound fixture":nullptr;
    conduitSound->mutation=(n/4)%256;conduitSound->tick=0;conduitSound->calls.clear();conduitSound->boundaryErrors=0;
    const auto before=state;const auto beforeExtra=extra;const auto* beforeLookup=*conduitSound->lookupSlot;
    soundDispatch(c,sourceEvent,p,context);
    const auto expected=state;const auto expectedExtra=extra;const auto* expectedLookup=*conduitSound->lookupSlot;
    const auto expectedCalls=conduitSound->calls;const auto expectedTick=conduitSound->tick;
    const auto expectedErrors=conduitSound->boundaryErrors;
    for(const auto& call:expectedCalls)++soundCalls[call.kind];
    state=before;extra=beforeExtra;*conduitSound->lookupSlot=beforeLookup;
    conduitSound->tick=0;conduitSound->calls.clear();conduitSound->boundaryErrors=0;
    ConduitSoundResponseContext runtime{*conduitSound->lookupSlot,
      std::span<const std::byte,64>(reinterpret_cast<const std::byte*>(o.exe.at(0xa019980)),64)};
    DispatchConduitSoundResponse(ConduitComponentRecord(c,0x268),std::span<const std::byte>(sourceEvent,0x190),
      ConduitSoundResponseRecord(p,0x190),context,runtime,*conduitSound);
    check(state==expected&&extra==expectedExtra&&*conduitSound->lookupSlot==expectedLookup,n,5,"Conduit Sound full records/heap/lookup/guards");
    check(conduitSound->calls==expectedCalls&&conduitSound->tick==expectedTick,n,5,"Conduit Sound source/transform/material/post order");
    check(!expectedErrors&&!conduitSound->boundaryErrors,n,5,"Conduit Sound actual actor/source/queue/resource boundaries");
  }
  check(soundCalls[8]>1000&&soundCalls[13]>1000&&soundCalls[14]>1000&&soundCalls[6]>1000&&soundCalls[16]>1000&&soundCalls[3]>1000&&soundCalls[10]>1000&&aliasedEvents>1000&&aliasedMatrices>1000,
    0,5,"Conduit Sound positive branch/alias coverage");
  std::printf("conduit-sound:100000 retained entries/%zu actor resolves/%zu source lookups/%zu strings/%zu position queries/%zu material switches/%zu position queues/%zu locator finds/%zu locator acquires/%zu bank resolves/%zu posts/%zu matrix aliases/%zu source-event aliases/300001 checks\n",
    soundCalls[0],soundCalls[1],soundCalls[2],soundCalls[3],soundCalls[6],soundCalls[8],soundCalls[13],soundCalls[14],soundCalls[11],soundCalls[16],aliasedMatrices,aliasedEvents);
  ConduitCacheEnv cacheEnvironment;conduitCache=&cacheEnvironment;
  std::memcpy(o.exe.at(0x29cd3f0),cacheBody.data(),cacheBody.size());
  o.exe.patch_jump(0x29bd7b0,(const void*)&CacheResolve);
  o.exe.patch_jump(0x29ba530,(const void*)&CacheIsSound);
  o.exe.patch_jump(0x29bd860,(const void*)&CacheFindSound);
  o.exe.patch_jump(0x29bea20,(const void*)&CacheFindSoundList);
  o.exe.patch_jump(0x2f2b630,(const void*)&CacheConstruct);
  o.exe.patch_jump(0x2f2ff50,(const void*)&CacheInitialize);
  o.exe.patch_jump(0x28a42c0,(const void*)&CacheCreate);
  o.exe.patch_jump(0x2f2ebb0,(const void*)&CacheRelease);
  o.exe.patch_jump(0x2f2b830,(const void*)&CacheDestroy);
  o.exe.patch_jump(0x2d370d0,(const void*)&CacheAcquire);
  const auto sourceCache=o.fn<MSABI std::byte* (*)(void*)>(0x29cd3f0);
  std::array<uintptr_t,10> cacheVtable{};cacheVtable[9]=uintptr_t(&CacheClass);
  std::array<size_t,10> cacheCalls{};size_t fastCached=0,failedCreates=0,configAliases=0;
  for(unsigned n=0;n<100000;++n) {
    simd::setcsr(n<50000?0x1f80:0x9fc0);
    auto& state=conduitCache->state;auto& objects=state.objects;
    if(n%5==0) {
      for(auto& b:objects.component)b=std::byte(rng());
      for(auto& actor:objects.actors)for(auto& b:actor)b=std::byte(rng());
      for(auto& sound:objects.sounds)for(auto& b:sound)b=std::byte(rng());
      for(auto& record:state.configs)for(auto& b:record)b=std::byte(rng());
      for(auto& record:state.settings)for(auto& b:record)b=std::byte(rng());
      for(auto& record:state.classes)for(auto& b:record)b=std::byte(rng());
    }
    auto* c=objects.Component();
    for(unsigned i=0;i<3;++i) {
      Put<uint16_t>(objects.actors[i].data(),0x88,uint16_t(rng()%2));
      Put<uint8_t>(objects.actors[i].data(),0xc0,uint8_t(rng()%5));
      Put<uint8_t>(objects.actors[i].data(),0xc1,uint8_t(rng()%5));
      Put<uint8_t>(state.classes[i].data(),0,uint8_t(rng()%2));
      Put<uintptr_t>(objects.sounds[i].data(),0,uintptr_t(cacheVtable.data()));
      Put<uint32_t>(objects.sounds[i].data(),0x154,rng()%17);
      for(unsigned j=0;j<16;++j)Put<uint32_t>(objects.sounds[i].data(),0x4c+j*12,rng()%7);
      const std::byte* settings=state.settings[i].data();
      if((n+i)%11==0)settings=c+0x240,++configAliases;
      Put<const std::byte*>(state.configs[i].data(),0x10,settings);
    }
    Put<std::byte*>(c,0x10,objects.actors[rng()%3].data());
    Put<uintptr_t>(c,8,uintptr_t(state.configs[rng()%3].data())|(rng()&1));
    Put<uint32_t>(c,0x258,rng()%7);Put<uint32_t>(c,0x25c,rng()%7);
    Put<uint8_t>(c,0x260,uint8_t(rng()));Put<uint8_t>(c,0x264,uint8_t(rng()%2));
    conduitCache->mutation=rng()%256;conduitCache->tick=0;conduitCache->calls.clear();conduitCache->boundaryErrors=0;
    const auto before=state;
    auto* expectedResult=sourceCache(c);const auto expected=state;
    const auto expectedCalls=conduitCache->calls;const auto expectedTick=conduitCache->tick;
    const auto expectedErrors=conduitCache->boundaryErrors;
    for(const auto& call:expectedCalls)++cacheCalls[call.kind];
    fastCached+=expectedCalls.size()==3;failedCreates+=!expectedResult&&expectedCalls.size()>5;
    state=before;conduitCache->tick=0;conduitCache->calls.clear();conduitCache->boundaryErrors=0;
    auto* actual=FindConduitSoundComponent(ConduitComponentRecord(c,0x268),*conduitCache);
    check(state==expected&&actual==expectedResult,n,6,"Conduit cache whole records/returned component/guards");
    check(conduitCache->calls==expectedCalls&&conduitCache->tick==expectedTick,n,6,"Conduit cache registry/DDL/factory/locator order");
    check(!expectedErrors&&!conduitCache->boundaryErrors,n,6,"Conduit cache actual handle/class/config/DDL boundaries");
  }
  check(fastCached>10000&&failedCreates>500&&configAliases>1000&&cacheCalls[9]>1000&&cacheCalls[6]>1000,
    0,6,"Conduit source cache cached/create/failure/locator/alias coverage");
  std::printf("conduit-cache:100000 retained entries/%zu fast cached/%zu component queries/%zu factory calls/%zu failed creates/%zu locator acquires/%zu config aliases/300001 checks\n",
    fastCached,cacheCalls[3],cacheCalls[6],failedCreates,cacheCalls[9],configAliases);
  simd::setcsr(oldCsr);
  std::printf("sound-event-policy+footstep:400000 policy queries/120000 footstep records/60000 loudness entries/%zu matching policies/%zu enabled policies/%zu combined checks/%zu mismatches\n",found,enabled,checks,bad);
  return bad ? 1 : 0;
}
