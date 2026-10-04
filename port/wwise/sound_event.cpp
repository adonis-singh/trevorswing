#include "msm2/sound_event.h"
#include "msm2/assets.h"
#include "msm2/source_pool.h"
#include "tse/simd.h"
#include "event_search.h"
#include <stdexcept>
#include <bit>
#include <cmath>
#include <cstring>

namespace msm2::audio {
namespace {
template<class T> T EventValue(const void* p,size_t at) {
  T value;std::memcpy(&value,static_cast<const std::byte*>(p)+at,sizeof value);return value;
}
template<class T> void EventValue(void* p,size_t at,T value) {
  std::memcpy(static_cast<std::byte*>(p)+at,&value,sizeof value);
}
float SourceFadeRound(float input) {
  //Installed Wine ucrtbase roundf6e2f0: its 2^23 add/sub sequence preserves caller rounding behavior.
  const uint32_t bits=std::bit_cast<uint32_t>(input),exponent=(bits>>23)&0xff;
  if(exponent>149)return input;
  const float magnitude=std::bit_cast<float>(bits&0x7fffffff);
  const float added=simd::add_ss(magnitude,8388608.f);
  if(exponent<=125)return simd::mul_ss(0.f,input);
  const float delta=simd::sub_ss(simd::sub_ss(added,8388608.f),magnitude);
  const auto greater=simd::comi_ss(simd::set_ss(delta),simd::set_ss(.5f));
  float result=simd::add_ss(magnitude,delta);
  if(!greater.cf&&!greater.zf)result=simd::sub_ss(result,1.f);
  else if(!simd::comi_ss(simd::set_ss(-.5f),simd::set_ss(delta)).cf)result=simd::add_ss(result,1.f);
  return std::bit_cast<float>(std::bit_cast<uint32_t>(result)^(bits&0x80000000));
}
}
bool ControlSourceEvent(uint32_t handle,uint32_t event,const char* name,const char* caller,uint32_t type,
                        float seconds,uint16_t instance,SourceActionContext& context,SourceActionEnv& env,
                        wwise::AudioEventRegistryEnv& audio) {
  if(type>=context.operationNames.size())throw std::invalid_argument("unbound native source operation name");
  const char* operation=context.operationNames[type];
  if(!name) {env.Diagnostic({0x37a,caller,operation,nullptr,event});return false;}
  auto* source=FindPoolSource(context.sources,handle);
  if(!source) {env.Diagnostic({0x385,caller,operation,name,handle});return false;}
  const uint32_t action=type==0?1:type==1?2:0;
  const float rounded=SourceFadeRound(simd::mul_ss(seconds,1000.f));
  const uint32_t milliseconds=uint32_t(simd::cvttss_si32(simd::set_ss(rounded)));
  uint32_t playing=0;
  const auto* lookup=context.eventLookup;
  bool external=false;
  if(lookup&&EventValue<uint8_t>(lookup,0)==4) {
    const uint32_t count=EventValue<uint32_t>(lookup,0x48);
    const auto* keys=EventValue<const uint8_t*>(lookup,0x30);
    const int64_t index=FindEventKey(keys,count,4,event); //complete2d543b0 uses canonical308def0 search
    if(index!=-1)external=(EventValue<uint8_t>(EventValue<const std::byte*>(lookup,0x40),size_t(index)*36+0x22)&1)!=0;
  }
  if(external)event=context.externalEvent;
  else if(instance!=0xffff) {
    auto* row=FindSourceInstance(context.instances,source,instance);
    if(!row)return false;
    const auto* p=row->bytes.data();
    const bool instanceExternal=(EventValue<uint8_t>(p,0x10)&4)!=0;
    playing=EventValue<uint32_t>(p,0xc);
    if(instanceExternal)event=context.externalEvent;
  }
  env.Diagnostic({0,caller,operation,name,0});
  const uint32_t status=wwise::QueueAudioEventAction(context.eventRegistry,context.commands,event,action,
    reinterpret_cast<uint64_t>(source),milliseconds,4,playing,audio);
  if(status!=1)env.Diagnostic({0x3b2,caller,operation,name,status});
  return status==1;
}
void InitializeFootstepAudioFields(FootstepEventRecord event) {
  auto* p=event.data();
  EventValue<uint64_t>(p,0x1c8,1);
  EventValue<uint64_t>(p,0x1c0,0);
  EventValue<uint32_t>(p,0x1d0,UINT32_MAX);
  EventValue<uint64_t>(p,8,EventValue<uint64_t>(p,8)&UINT64_C(0xffffffffff07ffff));
  EventValue<uint64_t>(p,0x18,EventValue<uint64_t>(p,0x18)|UINT64_C(0xf80000));
}
void PrepareFootstepAudioEvent(FootstepEventRecord event,const uint16_t& footstepTypeId,
                              const uint32_t& localHeroActor) {
  auto* p=event.data();
  const auto* type=EventValue<const std::byte*>(p,0x130);
  if(!type)return;
  const uint16_t id=footstepTypeId;
  while(EventValue<uint16_t>(type,0)!=id) {
    type=EventValue<const std::byte*>(type,0x18);
    if(!type)return;
  }
  const uint32_t foot=EventValue<uint32_t>(p,0x1c0);
  if(foot==0)EventValue<uint32_t>(p,0x144,0x6c8e2082);
  else if(foot==1)EventValue<uint32_t>(p,0x144,0x96811de1);
  if(EventValue<uint32_t>(p,0x2c)!=localHeroActor)return;
  EventValue<uint8_t>(p,0x160,1);
  EventValue<uint32_t>(p,0x148,0x3e4ccccd);
  EventValue<uint64_t>(p,8,EventValue<uint64_t>(p,8)|UINT64_C(0x1400));
  EventValue<uint64_t>(p,0x18,EventValue<uint64_t>(p,0x18)|UINT64_C(0x1400));
}
void ApplyGroundMaterialLoudness(GroundMaterialLoudnessRecord record,GroundMaterialLoudnessEnv& env) {
  auto* p=record.data();
  if(!EventValue<const std::byte*>(p,0x50))return;
  auto* source=env.ResolveComponent(std::span<std::byte,4>(p+0x48,4));
  if(!source)return;
  const auto* config=EventValue<const std::byte*>(p,0x50);
  float value=0;
  uint32_t i=0;
  while(i<EventValue<uint32_t>(config,0x38)) {
    const auto* rows=env.MaterialRows(std::span<const std::byte,16>(config+0x30,16));
    config=EventValue<const std::byte*>(p,0x50);
    if(EventValue<uint32_t>(rows,size_t(i)*16+8)==EventValue<uint32_t>(p,0x70)) {
      rows=env.MaterialRows(std::span<const std::byte,16>(config+0x30,16));
      value=EventValue<float>(rows,size_t(i)*16+12);
      break;
    }
    ++i;
  }
  env.Parameter(source,0x3af373a3,value,"Footstep_Material_Loudness_Reduction",
                "GroundMaterialLoudnessTracker::UpdateFootstepLoudnessRTPC",0,0);
}
void UpdateGroundMaterialLoudness(GroundMaterialLoudnessRecord record,GroundMaterialLoudnessEnv& env) {
  auto* p=record.data();
  const auto* ground=env.ResolveComponent(std::span<std::byte,4>(p+0x4c,4));
  if(!ground||!EventValue<uint8_t>(ground,0x45f))return;
  const uint32_t material=EventValue<uint32_t>(ground,0x420);
  if(material==EventValue<uint32_t>(p,0x70))return;
  EventValue<uint32_t>(p,0x70,material);
  ApplyGroundMaterialLoudness(record,env);
}
void UpdateGroundMaterialLoudnessBatch(std::span<std::byte*> records,GroundMaterialLoudnessEnv& env) {
  if(records.size()>INT32_MAX)throw std::invalid_argument("native loudness batch exceeds int32 count");
  for(auto* record:records) {
    const uint8_t flags=EventValue<uint8_t>(record,0x25);
    if((flags&3)==1)UpdateGroundMaterialLoudness(GroundMaterialLoudnessRecord(record,0x78),env);
  }
}

void DispatchConduitWwiseResponse(ConduitComponentRecord component,ConduitWwiseResponseRecord response,
                                 const char* context,ConduitWwiseResponseEnv& env) {
  auto* p=response.data();
  auto* c=component.data();
  const uint32_t kind=EventValue<uint32_t>(p,0x148);
  if(kind==0||kind>4)return; //2d53110 is a complete no-op returning true.
  if(kind==2) {
    const char* groupName=env.String(std::span<const std::byte,16>(p+0x168,16));
    const char* valueName=env.String(std::span<const std::byte,16>(p+0x158,16));
    const uint32_t value=EventValue<uint32_t>(p,0x14c);
    const uint32_t group=EventValue<uint32_t>(p,0x150);
    env.State(group,value,groupName,valueName,context);
    return;
  }
  const uint32_t target=EventValue<uint32_t>(p,0x140);
  if(kind==3) {
    const auto* owner=EventValue<const std::byte*>(c,0x10);
    const uint32_t ownerId=(uint32_t(EventValue<uint16_t>(owner,8)&0x7ff)<<20)|
                           (EventValue<uint32_t>(owner,0xc)&0xfffff);
    if(target!=ownerId)return;
  }
  auto* actor=env.ResolveActor(target);
  uint32_t value=0;
  const char* valueName=nullptr;
  if(kind==3) {
    value=EventValue<uint32_t>(p,0x14c);
    valueName=env.String(std::span<const std::byte,16>(p+0x158,16));
    if(env.HasField(response,0x12)) {
      valueName=env.String(std::span<const std::byte,16>(p+0x180,16));
      value=NameHash(valueName);
    }
  }
  if(!actor) {
    if(kind==3)return;
    const uint32_t idBeforeString=kind==4?EventValue<uint32_t>(p,0x14c):0;
    const char* name=env.String(std::span<const std::byte,16>(p+0x158,16));
    if(kind==4)env.Trigger(0x8004,idBeforeString,name,context);
    else env.Parameter(0x8004,EventValue<uint32_t>(p,0x14c),EventValue<float>(p,0x178),name,context,0,0);
    return;
  }
  auto* source=actor==EventValue<std::byte*>(c,0x10)?env.ConduitSoundComponent(component):
    env.ActorSoundComponent(actor,EventValue<uint16_t>(actor,0x88)!=0);
  if(!source)return;
  for(uint32_t i=0;i<EventValue<uint32_t>(source,0x154);++i) {
    if(kind==3) {
      const uint32_t group=EventValue<uint32_t>(p,0x150);
      const uint32_t handle=EventValue<uint32_t>(source,0x48+size_t(i)*12);
      const char* groupName=env.String(std::span<const std::byte,16>(p+0x168,16));
      env.Switch(handle,group,value,groupName,valueName,context);
    } else {
      const char* name=env.String(std::span<const std::byte,16>(p+0x158,16));
      const uint32_t id=EventValue<uint32_t>(p,0x14c);
      const uint32_t handle=EventValue<uint32_t>(source,0x48+size_t(i)*12);
      if(kind==4)env.Trigger(handle,id,name,context);
      else env.Parameter(handle,id,EventValue<float>(p,0x178),name,context,0,0);
    }
  }
}

std::byte* FindConduitSoundComponent(ConduitComponentRecord component,ConduitSourceCacheEnv& env) {
  auto* c=component.data();
  auto* cached=env.ResolveComponent(std::span<std::byte,4>(c+0x258,4));
  if(cached&&env.IsSoundSourceClass(env.ComponentClass(cached)))return cached;
  auto* owner=EventValue<std::byte*>(c,0x10);
  auto* sound=env.ActorSoundComponent(owner,EventValue<uint16_t>(owner,0x88)!=0);
  if(!sound) {
    if(!EventValue<uint8_t>(c,0x264))return nullptr;
    owner=EventValue<std::byte*>(c,0x10);
    if(EventValue<uint32_t>(owner,0x10)&0x400)return nullptr;
    EventValue<uint8_t>(c,0x265,1);
    std::array<std::byte,0x60> storage;
    ConduitSoundPrius prius(storage);
    env.ConstructPrius(prius);
    env.InitializePrius(prius);
    const auto* config=EventValue<const std::byte*>(c,8);
    config=reinterpret_cast<const std::byte*>(uintptr_t(config)&~uintptr_t(1));
    const auto* settings=config?EventValue<const std::byte*>(config,0x10):nullptr;
    if(!settings)throw std::invalid_argument("native Conduit source creation requires its owning config");
    EventValue<uint8_t>(prius.data(),0x15,EventValue<uint8_t>(settings,0x24));
    sound=env.CreateSoundComponent(EventValue<std::byte*>(c,0x10),prius);
    env.ReleasePrius(prius);
    env.DestroyPrius(prius);
    if(!sound)return nullptr;
  }
  const uint32_t locator=EventValue<uint32_t>(c,0x25c);
  const uint32_t count=EventValue<uint32_t>(sound,0x154);
  uint32_t i=0;
  while(i<count&&EventValue<uint32_t>(sound,0x4c+size_t(i)*12)!=locator)++i;
  if(i==count)env.AcquireLocator(sound,locator,nullptr);
  const uint16_t flags=EventValue<uint16_t>(sound,0x160);
  EventValue<uint16_t>(sound,0x160,EventValue<uint8_t>(c,0x260)?flags|1:flags&0xfffe);
  EventValue(c,0x258,EventValue<uint32_t>(sound,0x1c));
  return sound;
}

void DispatchConduitSoundResponse(ConduitComponentRecord component,std::span<const std::byte> sourceEvent,
                                 ConduitSoundResponseRecord response,const char* context,
                                 ConduitSoundResponseContext& runtime,ConduitSoundResponseEnv& env) {
  if(sourceEvent.size()<0x38)throw std::invalid_argument("Conduit source event header is incomplete");
  auto* c=component.data();auto* p=response.data();
  auto* owner=EventValue<std::byte*>(c,0x10);
  auto* actor=env.ResolveActor(EventValue<uint32_t>(p,0x140));
  std::byte* sound=nullptr;
  uint32_t handle=0x8001;
  if(actor&&env.ActorKey(actor)==0x78cf500e) {
    const bool positioned=env.HasPosition(std::span<const std::byte>(p+0x48,0xc0),0);
    const std::byte* position;
    std::array<std::byte,12> responsePosition;
    if(positioned) {
      //Native2ffe480 consumes all three values before writing its temporary.
      const auto z=EventValue<uint32_t>(p,0x90),y=EventValue<uint32_t>(p,0x8c),x=EventValue<uint32_t>(p,0x88);
      EventValue(responsePosition.data(),4,y);EventValue(responsePosition.data(),8,z);EventValue(responsePosition.data(),0,x);
      position=responsePosition.data();
    } else position=env.ActorPosition(owner);
    if(auto* root=EventValue<std::byte*>(actor,0))env.SetActorPosition(root,std::span<const std::byte,12>(position,12));
    sound=env.ActorSoundComponent(actor,EventValue<uint16_t>(actor,0x88)!=0);
    if(sound) {
      handle=env.FindLocator(sound,EventValue<uint32_t>(p,0x16c));
      const auto* matrix=EventValue<const std::byte*>(actor,0);
      if(!matrix)matrix=runtime.identity.data();
      auto* record=env.Source(handle);
      if(!record)throw std::invalid_argument("native Conduit proxy locator has no live SourceRecord");
      auto* row=record->bytes.data();
      std::array<float,4> info;
      EventValue(info.data(),0,EventValue<uint64_t>(matrix,0x30));
      EventValue(info.data(),8,EventValue<uint32_t>(matrix,0x38));
      EventValue(info.data(),12,EventValue<uint32_t>(row,0x60));
      env.QueuePosition(EventValue<uint32_t>(row,0x54),info);
      const float dy=simd::sub_ss(EventValue<float>(matrix,0x34),EventValue<float>(row,4));
      const float dz=simd::sub_ss(EventValue<float>(matrix,0x38),EventValue<float>(row,8));
      const float dx=simd::sub_ss(EventValue<float>(matrix,0x30),EventValue<float>(row,0));
      EventValue(row,0x24,dx);EventValue(row,0x28,dy);EventValue(row,0x2c,dz);
      EventValue(row,0,EventValue<uint64_t>(matrix,0x30));
      EventValue(row,8,EventValue<uint32_t>(matrix,0x38));
      EventValue(row,0xc,EventValue<uint64_t>(matrix,0x10));
      EventValue(row,0x14,EventValue<uint32_t>(matrix,0x18));
      EventValue(row,0x18,EventValue<uint64_t>(matrix,0x20));
      EventValue(row,0x20,EventValue<uint32_t>(matrix,0x28));
      EventValue<uint16_t>(sound,0x160,EventValue<uint16_t>(sound,0x160)|0x40);
    }
  } else {
    sound=env.ConduitSoundComponent(component);
    if(sound) {
      const char* name=nullptr;
      uint32_t locator;
      if(EventValue<uint32_t>(p,0x16c)) {
        name=env.String(std::span<const std::byte,16>(p+0x160,16));
        locator=EventValue<uint32_t>(p,0x16c);
      } else locator=EventValue<uint32_t>(sourceEvent.data(),0x34);
      const uint32_t count=EventValue<uint32_t>(sound,0x154);
      bool found=false;
      for(uint32_t i=0;i<count;++i)if(EventValue<uint32_t>(sound,0x4c+size_t(i)*12)==locator) {
        handle=EventValue<uint32_t>(sound,0x48+size_t(i)*12);found=true;break;
      }
      if(!found)handle=env.AcquireLocator(sound,locator,name);
    }
  }
  const char* material=env.String(std::span<const std::byte,16>(p+0x170,16));
  if(material&&*material&&sound) {
    const uint32_t hash=NameHash(material);
    for(uint32_t i=0;i<EventValue<uint32_t>(sound,0x154);++i) {
      if(EventValue<uint32_t>(sound,0x50+size_t(i)*12)==hash)continue;
      env.Switch(EventValue<uint32_t>(sound,0x48+size_t(i)*12),0xe6640542,hash,"material",material,context);
      if(i<EventValue<uint32_t>(sound,0x154))EventValue(sound,0x50+size_t(i)*12,hash);
    }
  }
  const uint32_t event=EventValue<uint32_t>(p,0x158);
  if(!event)return;
  uint32_t flags=EventValue<uint8_t>(p,0x180)?1:0;
  if(sound)flags|=((uint32_t(EventValue<uint16_t>(sound,0x160))>>5)&1)<<11;
  if(!EventValue<uint8_t>(c,0x264)&&!sound)return;
  uint64_t bankId=0;
  const auto* lookup=runtime.eventLookup;
  if(lookup&&EventValue<uint8_t>(lookup,0)==4) {
    const auto* ids=EventValue<const uint8_t*>(lookup,0x30);
    const auto index=FindEventKey(ids,EventValue<uint32_t>(lookup,0x48),4,event);
    if(index>=0)bankId=EventValue<uint64_t>(EventValue<const std::byte*>(lookup,0x40),size_t(index)*36);
  }
  //29a2fe0 is a complete no-op, but native argument construction still queries the authored name here.
  env.String(std::span<const std::byte,16>(p+0x148,16));
  const auto* bank=bankId?env.ResolveEventBank(bankId):nullptr;
  const char* name=env.String(std::span<const std::byte,16>(p+0x148,16));
  env.PostEvent(handle,uint64_t(bank),EventValue<uint32_t>(p,0x158),name,context,0,0,0xffff,flags);
}

std::optional<SourceSoundEvent> BindAuthoredSoundEvent(const assets::AnimEvent& authored) {
  const auto fields=authored.Sound();
  if(!fields)return {};
  SourceSoundEvent out;
  out.kind=authored.type==0xb3badb74?SourceEventKind::Dialog:SourceEventKind::Sound;
  out.id=fields->id.value_or(0);out.useNpcVersion=fields->useNpcVersion.value_or(false);
  if(const auto* action=authored.payload.find("Action")) {
    uint32_t hash;
    if(action->kind==assets::ConfigNode::Kind::String&&action->type==0x0a)hash=action->stringHash;
    else if(action->kind==assets::ConfigNode::Kind::Number&&(action->type==2||action->type==0x0b))hash=uint32_t(action->bits);
    else throw std::invalid_argument("unsupported authored sound action serialization");
    //Native descriptor832d5b0 hash table9fd8ee0;30bcfd0 returns the first matching index or-1.
    constexpr uint32_t actions[]={0x87e724f8,0x9d933326,0xbe3f2db4,0x6038ecf4};
    out.action=UINT32_MAX;
    for(uint32_t i=0;i<4;++i)if(actions[i]==hash) { out.action=i;break; }
  }
  if(const auto* initiator=authored.payload.find("EventInitiator"))out.initiator=initiator->text.c_str();
  if(const auto* locator=authored.payload.find("TriggerLocator")) {
    out.locator=locator->stringHash;out.locatorName=locator->text.c_str();
  }
  return out;
}
bool ReadEventPlayPolicy(std::span<const EventPolicyRow> rows, const std::byte* resources,
                         uint32_t event, EventPlayPolicy& out) {
  if (rows.size() > 0xffff) throw std::invalid_argument("native sound policy row count exceeds uint16");
  const int64_t index=FindEventKey(reinterpret_cast<const uint8_t*>(rows.data()),uint32_t(rows.size()),16,event);
  if (index<0) return false;
  const auto& row=rows[index];
  out.resource = resources && row.resourceOffset ? resources + uint32_t(row.resourceOffset) * 4 : nullptr;
  out.flags = row.flags;
  if (!(row.flags & 0x80)) return false;
  out.kind = row.flags & 0x200 ? 2 : 1 | ((row.flags >> 9) & 2);
  out.sourceType = (row.flags >> 11) & 1;
  out.distanceFlags = ((row.flags >> 14) & 1) | ((row.flags >> 12) & 2);
  out.maxDistance = 0 < row.maxDistance ? row.maxDistance : 1e30f;
  return true;
}

void PostSourceEvent(SourceEventResult& result,uint32_t handle,const std::byte* requestedBank,uint32_t event,
                     const char* name,const char* caller,uint64_t callback,uint64_t user,uint16_t initialInstance,
                     uint32_t callFlags,SourcePostContext& runtime,SourcePostEnv& env,SourceInstanceEnv& instanceEnv,
                     wwise::AudioEventPostEnv& audioEnv,wwise::ExternalAudioCookieEnv& cookieEnv) {
  const bool external=uintptr_t(requestedBank)==0x1274b991;
  const auto* bank=external?nullptr:requestedBank;
  SourcePostDiagnostic detail{SourcePostNotice::MissingName,0x1b8,caller,name};
  detail.event=event;detail.source=handle;detail.external=external;
  const auto notice=[&](SourcePostNotice kind,uint32_t line,const char* bankName=nullptr) {
    detail.kind=kind;detail.line=line;detail.bankName=bankName;env.Diagnostic(detail);
  };
  if(!name) {
    notice(SourcePostNotice::MissingName,0x1b8,bank?EventValue<const char*>(bank,0x10):"NULL");
    result.status=1;result.token=0xffff;return;
  }
  uint16_t index=initialInstance;bool posted=false;
  const auto early=[&] {
    if(callback)env.Callback(callback,bank,event,handle,index,user,0,0);
  };
  const auto fail=[&] {
    early();
    if(index!=0xffff)ReleaseSourceInstance(runtime.instances,index,instanceEnv);
    result.token=posted?index:0xffff;result.status=posted?0:1;
  };
  auto* source=FindPoolSource(runtime.sources,handle);
  if(!source) {notice(SourcePostNotice::InvalidSource,0x1ec);fail();return;}
  auto* p=source->bytes.data();detail.sourceName=EventValue<const char*>(p,0x40);
  SourceInstanceRecord* instance;
  if(index!=0xffff) {
    if(index>=runtime.instanceCapacity||!runtime.instanceRows)
      throw std::invalid_argument("native preallocated source instance is unavailable");
    instance=runtime.instanceRows+index;
    EventValue<uint32_t>(instance->bytes.data(),0x10,EventValue<uint32_t>(instance->bytes.data(),0x10)&~2u);
  } else {
    instance=AcquireSourceInstance(runtime.instances,*source,callFlags,caller,instanceEnv);
    if(!instance) {detail.sourceName=EventValue<const char*>(p,0x40);notice(SourcePostNotice::NoInstance,0x201);fail();return;}
    const intptr_t difference=std::bit_cast<intptr_t>(uintptr_t(instance)-uintptr_t(runtime.instanceRows));
    index=uint16_t(difference>>5);
  }
  auto* q=instance->bytes.data();EventPlayPolicy policy;
  if(external) {
    if(!env.ExternalPolicy(event,policy)) {
      detail.sourceName=EventValue<const char*>(p,0x40);notice(SourcePostNotice::InvalidExternalEvent,0x210);fail();return;
    }
  } else {
    if(!bank) {detail.sourceName=EventValue<const char*>(p,0x40);notice(SourcePostNotice::NullBank,0x21c);fail();return;}
    if(EventValue<uint8_t>(bank,0x43)==2||EventValue<uint8_t>(bank,0x43)==5||
       EventValue<uint8_t>(bank,0)==5||EventValue<uint8_t>(bank,0)==0) {
      const char* bankName=EventValue<const char*>(bank,0x10);
      detail.wwiseStatus=env.WwiseLoadStatus(EventValue<uint8_t>(bank,0x43));
      detail.assetStatus=env.AssetLoadStatus(EventValue<uint8_t>(bank,0));
      detail.sourceName=EventValue<const char*>(p,0x40);notice(SourcePostNotice::BankError,0x221,bankName);fail();return;
    }
    if(EventValue<uint8_t>(bank,0x43)!=3) {
      notice(SourcePostNotice::Delayed,0,EventValue<const char*>(bank,0x10));
      EventValue<uint32_t>(q,0x10,EventValue<uint32_t>(q,0x10)|2);
      SourceDelayedEvent request;request.bank=bank;request.event=event;request.source=handle;
      request.callback=callback;request.user=user;request.instance=index;request.flags=callFlags;
      const bool delayed=env.Delay(request);
      if(!delayed)ReleaseSourceInstance(runtime.instances,index,instanceEnv);
      result.token=index;result.status=uint32_t(delayed)+1;return;
    }
    const auto* rows=EventValue<const EventPolicyRow*>(bank,0x50);
    if(!ReadEventPlayPolicy({rows,size_t(rows?EventValue<uint16_t>(bank,0x3a):0)},EventValue<const std::byte*>(bank,0x48),event,policy)) {
      const char* bankName=EventValue<const char*>(bank,0x10);detail.sourceName=EventValue<const char*>(p,0x40);
      notice(SourcePostNotice::InvalidEvent,0x261,bankName);fail();return;
    }
  }
  EventValue<uint32_t>(q,0x10,EventValue<uint32_t>(q,0x10)&~0x10u);
  const uint32_t flags=runtime.flags;
  const bool disabled=(policy.kind==1&&(flags&0x100))||(policy.kind==2&&(flags&0x200))||
                      (policy.kind==3&&(flags&0x400))||(policy.sourceType&&(flags&0x800));
  const bool duplicate=policy.kind==3&&env.DialogPlaying(event);
  if(disabled||duplicate) {
    if(policy.kind>=runtime.kindNames.size())throw std::invalid_argument("native source event kind name unavailable");
    detail.sourceName=EventValue<const char*>(p,0x40);detail.kindName=runtime.kindNames[policy.kind];detail.disabled=disabled;
    notice(SourcePostNotice::Suppressed,0);early();ReleaseSourceInstance(runtime.instances,index,instanceEnv);
    result.token=index;result.status=disabled?3:0;return;
  }
  const int64_t words=int64_t(std::bit_cast<int32_t>(runtime.callbackCapacity+63u))>>6;
  uint32_t slot=UINT32_MAX;
  for(int64_t word=0;word<words;++word) {
    const uint64_t free=~runtime.callbackMask[word];
    if(free) {
      const uint32_t bit=std::countl_zero(free);
      runtime.callbackMask[word]|=UINT64_C(0x8000000000000000)>>bit;
      slot=(uint32_t(word)<<6)+bit;break;
    }
  }
  const uint16_t callbackIndex=uint16_t(slot);
  if(callbackIndex==0xffff) {
    detail.sourceName=EventValue<const char*>(p,0x40);notice(SourcePostNotice::NoCallback,0x2a1);fail();return;
  }
  auto* record=runtime.callbacks[callbackIndex].bytes.data();
  EventValue<uint32_t>(record,0,event);EventValue<uint16_t>(record,4,index);EventValue<uint8_t>(record,6,policy.kind);
  EventValue<uint32_t>(record,8,handle);EventValue<uint64_t>(record,0x18,callback);EventValue<uint64_t>(record,0x20,user);
  EventValue<uint8_t>(record,0x28,uint8_t(external));EventValue(record,0x10,bank);++runtime.callbackCount;
  const uint32_t postFlags=((callFlags|0x1000)>>12)|((callFlags&0x20)?0x100008:0)|
                           (policy.kind==3?0x7f00:0)|((callFlags&0x40)<<15);
  uint32_t playing=0;
  if(!external) {
    detail.sourceName=EventValue<const char*>(p,0x40);notice(SourcePostNotice::Posting,0);
    playing=wwise::PostAudioEvent(runtime.audio,event,uint64_t(source),postFlags,runtime.instanceCallback,
                                 uint64_t(instance),0,{},0,audioEnv,cookieEnv);
  } else if(!(runtime.flags&0x800)) {
    std::array<uint8_t,32> descriptor{};
    EventValue<uint32_t>(descriptor.data(),0,runtime.externalCodec);EventValue<uint32_t>(descriptor.data(),4,1);
    EventValue<uint32_t>(descriptor.data(),0x1c,event);
    detail.sourceName=EventValue<const char*>(p,0x40);notice(SourcePostNotice::PostingExternal,0);
    playing=wwise::PostAudioEvent(runtime.audio,runtime.externalEvent,uint64_t(source),postFlags,runtime.instanceCallback,
                                 uint64_t(instance),1,descriptor,0,audioEnv,cookieEnv);
    EventValue<uint32_t>(q,0x10,EventValue<uint32_t>(q,0x10)|4);
  }
  posted=playing!=0;
  uint8_t trackFlags=posted?0:0x80;
  const char* bankName="ExternalSource";
  if(bank) {
    const auto* rows=EventValue<const uint8_t*>(bank,0x50);const uint32_t count=EventValue<uint16_t>(bank,0x3a);
    const int64_t row=FindEventKey(rows,count,16,event);
    if(row>=0&&(EventValue<uint16_t>(rows,size_t(row)*16+6)&0x1000))trackFlags|=1;
    bankName=EventValue<const char*>(bank,0x10);
  }
  env.Track(handle,bankName,name,policy.maxDistance,trackFlags);
  if(!playing) {detail.sourceName=EventValue<const char*>(p,0x40);notice(SourcePostNotice::FailedPost,0x2d8);fail();return;}
  if(simd::comi_ss(simd::set_ss(policy.maxDistance),simd::set_ss(0)).cf) {
    detail.distance=policy.maxDistance;notice(SourcePostNotice::NegativeDistance,0x2e1,bank?EventValue<const char*>(bank,0x10):"\"ExternalSource\"");
  }
  EventValue<uint32_t>(q,0x10,EventValue<uint32_t>(q,0x10)|((policy.distanceFlags&2)<<2));
  EventValue<uint32_t>(q,0xc,playing);EventValue<uint32_t>(q,8,event);EventValue<uint8_t>(q,0,policy.kind);
  EventValue<uint16_t>(q,6,callbackIndex);EventValue<float>(q,0x18,policy.maxDistance);
  const float prior=EventValue<float>(p,0x60);
  const float radius=EventValue<uint16_t>(p,0x6e)==1?policy.maxDistance:
    simd::cvtss_f32(simd::max_ss(simd::set_ss(prior),simd::set_ss(policy.maxDistance)));
  if(!simd::comi_ss(simd::set_ss(prior),simd::set_ss(radius)).zf)
    SetSourceRadius(runtime.instances.manager,*source,radius,instanceEnv);
  if(policy.kind==3)env.RegisterDialog(event,name,true);
  if(!(callFlags&0x800)&&runtime.pauseFrame==runtime.frame) {
    notice(SourcePostNotice::Pause,0);env.Pause(handle,event,name,"PostEvent automatic pause",0,0,0xffff);
  }
  result.status=0;result.token=index;
}

bool IsSourceDialogCallback(uint32_t type) {
  return type==0x100||type==0x200||type==0x400||type==0x800||type==0x1000||type==0x2000||type==0x4000;
}
void DispatchSourceInstanceCallback(uint32_t type,std::span<const uint8_t> info,
                                    SourceInstanceCallbackContext& context,SourceInstanceCallbackEnv& env) {
  if(type!=1&&type!=0x80&&type!=8) {
    if(IsSourceDialogCallback(type))env.DialogCallback(type,info);
    return;
  }
  if(info.size()<8)throw std::invalid_argument("native instance callback requires its actual payload");
  const auto* instance=EventValue<const uint8_t*>(info.data(),0);
  if(!instance)return;
  const uint16_t index=EventValue<uint16_t>(instance,6);
  if(index==0xffff)return;
  if(!context.callbackMask)throw std::invalid_argument("native callback bitmap is unbound");
  if(!(context.callbackMask[index>>6]&(UINT64_C(0x8000000000000000)>>(index&63))))return;
  std::array<uint16_t,2> message{index,0};
  if(type==0x80)message[0]|=0x1000;
  else if(type==8) {
    if(info.size()<0x1c)throw std::invalid_argument("native duration callback requires its actual duration");
    message[0]|=0x2000;message[1]=env.EncodeDuration(EventValue<float>(info.data(),0x18));
  }
  env.QueueCallback(message);
}

void DrainSourceInstanceCallbacks(SourceCallbackConsumerContext& context,SourceCallbackConsumerEnv& queue,
                                  SourcePostEnv& env,SourceInstanceEnv& instances,
                                  wwise::AudioEventPostEnv& audio,wwise::ExternalAudioCookieEnv& cookies) {
  auto& runtime=context.post;
  while(const auto* message=queue.PeekCallback()) {
    const uint16_t duration=(*message)[1],packed=(*message)[0];
    queue.ConsumeCallback();
    const uint32_t index=packed&0xfff,type=packed>>12,word=index>>6;
    const uint64_t bit=UINT64_C(0x8000000000000000)>>(packed&63);
    if(!runtime.callbackMask)throw std::invalid_argument("native callback consumer bitmap is unbound");
    if(!(runtime.callbackMask[word]&bit))continue;
    if(!runtime.callbacks)throw std::invalid_argument("native callback consumer rows are unbound");
    auto* row=runtime.callbacks[index].bytes.data();
    if(type==0) {
      const uint16_t instanceIndex=EventValue<uint16_t>(row,4);
      if(instanceIndex>=runtime.instanceCapacity||!runtime.instanceRows)
        throw std::invalid_argument("native callback consumer instance is unavailable");
      auto* instance=runtime.instanceRows[instanceIndex].bytes.data();
      const uint32_t flags=EventValue<uint32_t>(instance,0x10);
      if(flags&0x10) {
        EventValue<uint32_t>(instance,0x10,flags|2);
        const bool external=EventValue<uint8_t>(row,0x28)&1;
        const auto* bank=EventValue<const std::byte*>(row,0x10);
        const uint32_t event=EventValue<uint32_t>(instance,8);
        EventPlayPolicy policy;
        bool ready;
        if(external)ready=env.ExternalPolicy(event,policy);
        else {
          if(!bank)throw std::invalid_argument("native looping callback requires its actual bank");
          const auto* policies=EventValue<const EventPolicyRow*>(bank,0x50);
          ready=ReadEventPlayPolicy({policies,size_t(policies?EventValue<uint16_t>(bank,0x3a):0)},
                                    EventValue<const std::byte*>(bank,0x48),event,policy);
        }
        if(ready) {
          SourceEventResult ignored;
          PostSourceEvent(ignored,EventValue<uint32_t>(row,8),external?reinterpret_cast<const std::byte*>(0x1274b991):bank,
                          EventValue<uint32_t>(instance,8),reinterpret_cast<const char*>(policy.resource),
                          "Bank Reload - Looping Event Repost",EventValue<uint64_t>(row,0x18),EventValue<uint64_t>(row,0x20),
                          EventValue<uint16_t>(row,4),0,runtime,env,instances,audio,cookies);
        }
      } else ReleaseSourceInstance(runtime.instances,instanceIndex,instances);
      const uint32_t count=context.completionCount;
      for(uint32_t i=0;i<count;++i) {
        auto* record=context.completions[i].bytes.data();
        if(EventValue<uint16_t>(record,0)==EventValue<uint16_t>(row,4)) {
          EventValue<uint16_t>(record,0,uint16_t(0xffff));break;
        }
      }
      if(EventValue<uint8_t>(row,6)==3)env.RegisterDialog(EventValue<uint32_t>(row,0),nullptr,false);
      runtime.callbackMask[word]&=~bit;--runtime.callbackCount;
    }
    const uint64_t callback=EventValue<uint64_t>(row,0x18);
    if(callback)env.Callback(callback,EventValue<const std::byte*>(row,0x10),EventValue<uint32_t>(row,0),
                            EventValue<uint32_t>(row,8),EventValue<uint16_t>(row,4),EventValue<uint64_t>(row,0x20),type,duration);
  }
}

const char* WwiseBankStatusName(uint8_t status) {
  constexpr const char* names[]={"None","Loading","Load Error","Loaded","Unloading","Unload Error","Unloaded"};
  return status<7?names[status]:"Unknown";
}
void DrainSourceDelayedEvents(SourceDelayedConsumerContext& context,SourcePostEnv& env,SourceInstanceEnv& instances,
                              wwise::AudioEventPostEnv& audio,wwise::ExternalAudioCookieEnv& cookies) {
  auto& runtime=context.post;
  while(auto* bytes=wwise::PeekSourceMessage(context.queue,40)) {
    auto* request=reinterpret_cast<SourceDelayedEvent*>(bytes);
    const auto* bank=request->bank;
    if(!bank)throw std::invalid_argument("native delayed event bank is unbound");
    if(EventValue<uint8_t>(bank,0x43)==3) {
      SourceEventResult ignored;
      PostSourceEvent(ignored,request->source,request->bank,request->event,context.emptyName,context.emptyName,
                      request->callback,request->user,request->instance,request->flags,runtime,env,instances,audio,cookies);
      wwise::ConsumeSourceMessage(context.queue,40);
      const uint32_t count=context.pauseCount;
      if(count) {
        if(!context.pauseEvents||!context.pauseSources)throw std::invalid_argument("native delayed pause lists are unbound");
        const uint32_t source=request->source;
        auto* sources=context.pauseSources;auto* events=context.pauseEvents;
        for(uint32_t index=0;index<count;++index) {
          if(sources[index]!=source)continue;
          const uint32_t event=request->event;
          if(events[index]!=event)continue;
          if(int32_t(index)<0)break;
          if(!env.Pause(source,event,context.emptyName,context.emptyName,2,0,0xffff)) {
            const uint32_t live=context.pauseCount;
            if(live<context.pauseCapacity) {
              context.pauseEvents[live]=event;context.pauseSources[live]=source;++context.pauseCount;
            }
          }
          const uint32_t live=context.pauseCount;
          if(int32_t(index)<=int32_t(live)) {
            const int64_t last=int32_t(live-1);
            context.pauseEvents[int32_t(index)]=context.pauseEvents[last];
            context.pauseSources[int32_t(index)]=context.pauseSources[last];--context.pauseCount;
          }
          break;
        }
      }
    } else if(EventValue<uint8_t>(request->bank,0x43)==2||EventValue<uint8_t>(request->bank,0x43)==5||
              EventValue<uint8_t>(request->bank,0)==5||EventValue<uint8_t>(request->bank,0)==0) {
      const auto* source=FindPoolSource(runtime.sources,request->source);
      const char* sourceName=source?EventValue<const char*>(source->bytes.data(),0x40):"<unknown source>";
      const char* wwiseStatus=WwiseBankStatusName(EventValue<uint8_t>(bank,0x43));
      const char* bankName=EventValue<const char*>(bank,0x10);
      const char* assetStatus=env.AssetLoadStatus(EventValue<uint8_t>(bank,0));
      SourcePostDiagnostic detail{SourcePostNotice::BankError,0x7a6,context.emptyName,context.emptyName};
      detail.sourceName=sourceName;detail.bankName=bankName;detail.assetStatus=assetStatus;detail.wwiseStatus=wwiseStatus;
      env.Diagnostic(detail);
      if(request->callback)env.Callback(request->callback,request->bank,request->event,request->source,
                                      request->instance,request->user,0,0);
      ReleaseSourceInstance(runtime.instances,uint32_t(int32_t(int16_t(request->instance))),instances);
      wwise::ConsumeSourceMessage(context.queue,40);
      const uint32_t count=context.pauseCount;
      if(count) {
        if(!context.pauseEvents||!context.pauseSources)throw std::invalid_argument("native delayed pause lists are unbound");
        const uint32_t sourceID=request->source;
        auto* sources=context.pauseSources;auto* events=context.pauseEvents;
        for(uint32_t index=0;index<count;++index) {
          if(sources[index]!=sourceID||events[index]!=request->event)continue;
          if(int32_t(index)<0)break;
          if(int32_t(index)<=int32_t(count)) {
            const int64_t last=int32_t(count-1);
            events[int32_t(index)]=events[last];
            context.pauseSources[int32_t(index)]=context.pauseSources[last];--context.pauseCount;
          }
          break;
        }
      }
    } else {
      std::array<uint8_t,40> held;std::memcpy(held.data(),bytes,held.size());
      wwise::ConsumeSourceMessage(context.queue,40);
      const void* message=held.data();const uint64_t size=held.size();
      wwise::CopySourceMessages(context.queue,&message,&size,1);return;
    }
  }
}

SourceEventResult DispatchSourceEvent(SourceEventContext& context, const SourceSoundEvent& event,
                                      uint64_t callback, uint64_t user, uint8_t postFlag, SourceEventEnv& env) {
  SourceEventResult result;
  if (event.kind != SourceEventKind::Sound && event.kind != SourceEventKind::Dialog) return result;
  auto& locators = context.locators;
  if (locators.entries.size() < 16 || locators.count > 16)
    throw std::invalid_argument("invalid source event locator storage");
  const bool npc = event.useNpcVersion && !env.IsHero(env.ActorId());
  uint32_t id = event.id;
  const SourceEventMetadata* row = context.metadataReady ? env.FindEventMetadata(id) : nullptr;
  bool special = false;
  if (npc) {
    if (!row) env.NpcUnavailable(id,event.initiator,true);
    else if (row->npcIndex == -1) env.NpcUnavailable(id,event.initiator,false);
    else {
      const auto mapped = env.NpcVersion(row->npcIndex);
      id = mapped.id;
      row = mapped.metadata;
    }
  }
  const SourceEventAsset* asset = nullptr;
  if (row) {
    special = row->flags & 1;
    if (!special && row->asset) asset = env.ResolveEventAsset(row->asset);
  }
  uint32_t source = 0x8001;
  for (const auto& entry : locators.entries.first(locators.count))
    if (entry.locator == event.locator) source = entry.source; //native event scan uses last match
  bool acquired = false;
  if (!source || (source & 0x7fff) == 0x7fff || (source & 0x8000)) {
    source = env.AcquireEventSource(event.locator,event.locatorName);
    acquired = true;
  }
  const char emptyEventName[] = {0}; //native caller passes a local empty C string, not an output flag.
  if (event.action >= 1 && event.action <= 3) {
    result.status = uint32_t(env.ControlEvent(event.action,source,id,emptyEventName,event.initiator,0,0xffff)) ^ 1;
    return result;
  }
  if (event.action != 0 || id == 0) return result;
  EventPlayPolicy policy{};
  if (asset && ReadEventPlayPolicy(asset->rows,asset->resources,id,policy)) {
    special = policy.sourceType; //native replaces the metadata flag even for kind2/3
    if (policy.kind == 1 && !(policy.distanceFlags & 2)) {
      bool inRange = false;
      if (const auto* position = env.SourcePosition(source)) {
        const float dx = (*position)[0] - context.listenerPosition[0];
        const float dy = (*position)[1] - context.listenerPosition[1];
        const float dz = (*position)[2] - context.listenerPosition[2];
        const float distance2 = (dy * dy + dx * dx) + dz * dz;
        inRange = policy.maxDistance * policy.maxDistance >= distance2;
      }
      if (!inRange) {
        if (acquired) {
          for (uint32_t i = 0; i < locators.count; ++i) {
            if (locators.entries[i].locator != event.locator) continue;
            env.ClearSourceSwitches(locators.entries[i].source);
            env.DestroySource(locators.entries[i].source);
            --locators.count;
            locators.entries[i] = locators.entries[locators.count];
            if (!locators.count) context.sharedSlot = -1;
            break;
          }
        }
        return result;
      }
    }
  }
  const uint64_t metadata = special ? 0x1274b991 : asset ? asset->identity : 0;
  const uint32_t flags = ((uint32_t(context.flags) & 0x20) << 6) | (uint32_t(postFlag) << 5);
  return env.PostEvent(source,metadata,id,emptyEventName,event.initiator,callback,user,0xffff,flags);
}
}  // namespace msm2::audio
