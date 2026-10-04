#include "msm2/sound_event.h"
#include "msm2/assets.h"
#include "msm2/source_pool.h"
#include "tse/simd.h"
#include "event_search.h"
#include <stdexcept>
#include <cstring>

namespace msm2::audio {
namespace {
template<class T> T EventValue(const void* p,size_t at) {
  T value;std::memcpy(&value,static_cast<const std::byte*>(p)+at,sizeof value);return value;
}
template<class T> void EventValue(void* p,size_t at,T value) {
  std::memcpy(static_cast<std::byte*>(p)+at,&value,sizeof value);
}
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
