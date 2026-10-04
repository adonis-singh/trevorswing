#include "msm2/source_pool.h"
#include "tse/simd.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace msm2::audio {
namespace {
template<class T> T Get(const void* p,size_t at) { T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+at,sizeof v);return v; }
template<class T> void Put(void* p,size_t at,T v) { std::memcpy(static_cast<uint8_t*>(p)+at,&v,sizeof v); }
void CopyPair(void* out,size_t to,const void* input,size_t from) { Put(out,to,Get<uint64_t>(input,from)); }
std::array<float,3> Basis(std::span<const float,16> root,size_t at,std::array<float,3> fallback,bool front) {
  const float x=root[at],y=root[at+1],z=root[at+2];
  //Native UCOMISS/JNE treats unordered as equal on all three zero-axis checks.
  const auto equalZero=[](float a) { return simd::comi_ss(simd::set_ss(a),simd::set_ss(0)).zf; };
  if (equalZero(x) && equalZero(y) && equalZero(z)) return fallback;
  const float length=simd::sqrt_ss(simd::add_ss(simd::add_ss(simd::mul_ss(x,x),simd::mul_ss(y,y)),simd::mul_ss(z,z)));
  const float inverse=simd::div_ss(1,length);
  return {simd::mul_ss(x,inverse),simd::mul_ss(y,inverse),front?simd::mul_ss(inverse,z):simd::mul_ss(z,inverse)};
}
}
SourceRecord* FindPoolSource(const SourcePool& pool,uint32_t handle) {
  const uint32_t index=handle&0x7fff;
  if (!handle || index==0x7fff || (handle&0x8000)) return nullptr;
  if (index>=pool.slots.size()) throw std::invalid_argument("source handle is outside native slots");
  const auto& slot=pool.slots[index];
  return ((uint32_t(slot.generation)^(handle>>16))&0xffff7fff) ? nullptr : slot.source;
}
void InitializeSourceRecord(SourceRecord& record,std::span<const float,16> root,const char* name) {
  auto* p=record.bytes.data();const auto* matrix=root.data();
  Put(p,0x6c,uint32_t(0xffff));Put(p,0x50,uint64_t(UINT64_MAX));Put(p,0x40,name);Put(p,0x64,1.f);
  CopyPair(p,0,matrix,0x30);Put(p,8,Get<uint32_t>(matrix,0x38));
  CopyPair(p,0xc,matrix,0x20);Put(p,0x14,Get<uint32_t>(matrix,0x28));
  CopyPair(p,0x18,matrix,0x10);Put(p,0x20,Get<uint32_t>(matrix,0x18));
  Put(p,0x24,uint64_t(0));Put(p,0x2c,uint32_t(0));
  CopyPair(p,0x30,p,0);Put(p,0x38,Get<uint32_t>(p,8));
  Put(p,0x58,uint64_t(0));Put(p,0x48,uint64_t(0));Put(p,0x72,uint32_t(0xffff));
  Put(p,0x60,uint32_t(0));Put(p,0x70,uint16_t(0x401));Put(p,0x68,uint32_t(0));
}
bool CreatePoolSource(SourcePool& pool,uint32_t& handle,std::span<const float,16> root,const char* name,
                      uint32_t flags,uint32_t owner,SourcePoolEnv& env) {
  if (!pool.free) { handle=0x8002;return false; }
  const auto slotAddress=reinterpret_cast<uintptr_t>(pool.free),base=reinterpret_cast<uintptr_t>(pool.slots.data());
  if (slotAddress<base || (slotAddress-base)%16 || (slotAddress-base)/16>=pool.slots.size())
    throw std::invalid_argument("source free slot is outside native storage");
  const uint16_t index=uint16_t((uint32_t(slotAddress)-uint32_t(base))>>4);
  if (index>=pool.records.size() || index>=pool.status.size() || pool.propertyCount>64 ||
      (pool.propertyCount && pool.propertyReset.size()<64))
    throw std::invalid_argument("incomplete native source pool storage");
  SourceSlot* slot=pool.free;pool.free=slot->next;
  auto& record=pool.records[index];slot->source=&record;slot->index=index;
  handle=((uint32_t(slot->generation)&0x7fff)<<16)|(uint32_t(index)&0x7fff);
  ++pool.active;
  InitializeSourceRecord(record,root,name);Put(record.bytes.data(),0x68,owner);
  if (pool.propertyCount) {
    uint64_t mask=pool.propertyMask;
    while (mask) {
      const uint32_t property=std::countl_zero(mask);
      if (pool.propertyReset[property]) env.ResetProperty(property,index);
      env.InitializeProperty(property,index,handle);
      mask^=uint64_t(1)<<(63-property);
    }
  }
  const int32_t status=env.RegisterSource(record,name);
  const auto* p=record.bytes.data();
  env.QueueSource(record,0,{Get<float>(p,0),Get<float>(p,4),Get<float>(p,8),Get<float>(p,0x60)});
  const auto up=Basis(root,4,{0,1,0},false),front=Basis(root,8,{0,0,1},true);
  env.QueuePosition(Get<uint32_t>(p,0x54),{root[12],root[13],root[14],Get<float>(p,0x60)});
  const float dy=simd::sub_ss(root[13],Get<float>(p,4)),dz=simd::sub_ss(root[14],Get<float>(p,8)),dx=simd::sub_ss(root[12],Get<float>(p,0));
  Put(record.bytes.data(),0x24,dx);Put(record.bytes.data(),0x28,dy);Put(record.bytes.data(),0x2c,dz);
  //Read the translated pair before writing, retaining native matrix/source alias behavior.
  CopyPair(record.bytes.data(),0,root.data(),0x30);Put(record.bytes.data(),8,Get<uint32_t>(root.data(),0x38));
  Put(record.bytes.data(),0xc,front);Put(record.bytes.data(),0x18,up);
  pool.status[index]=0;
  if (status!=1) env.RegistrationFailed(name,status);
  if (flags&2) env.SetDefaultListener(record,1);
  return status==1;
}
bool DestroyPoolSource(SourcePool& pool,SourceReleaseState& state,uint32_t handle,SourceReleaseEnv& env) {
  if (handle==0x8001) return true;
  const uint16_t index=uint16_t(handle&0x7fff),generation=uint16_t((handle>>16)&0x7fff);
  if (!handle || index==0x7fff || (handle&0x8000)) return false;
  if (index>=pool.slots.size()) throw std::invalid_argument("source handle is outside native slots");
  auto& slot=pool.slots[index];
  if (slot.generation!=generation) return false;
  auto* record=slot.source;
  if (!record) throw std::invalid_argument("source slot has no live record");
  if (Get<uint16_t>(record->bytes.data(),0x6c)!=0xffff) {
    slot.generation=uint16_t(slot.generation|0x8000);return true;
  }
  return ReleasePoolSource(pool,state,index,env);
}
bool ReleasePoolSource(SourcePool& pool,SourceReleaseState& state,uint32_t index,SourceReleaseEnv& env) {
  if (index>=pool.slots.size()) throw std::invalid_argument("source index is outside native slots");
  auto& slot=pool.slots[index];auto* record=slot.source;
  if (!record) throw std::invalid_argument("source slot has no live record");
  if (index>=state.keys.size() || pool.propertyCount>64)
    throw std::invalid_argument("incomplete native source release storage");
  if (pool.propertyCount) {
    uint64_t mask=pool.propertyMask;
    while (mask) {
      const uint32_t property=std::countl_zero(mask);
      env.ReleaseProperty(property,index,*record);
      mask^=uint64_t(1)<<(63-property);
    }
  }
  env.ClearSource(*record,0,0);
  env.QueueRelease(Get<uint32_t>(slot.source->bytes.data(),0x54));
  const int32_t status=env.UnregisterSource(*slot.source);
  if (status!=1) env.UnregistrationFailed(Get<const char*>(slot.source->bytes.data(),0x40),status);
  slot.next=pool.free;slot.index=0x7fff;--pool.active;pool.free=&slot;
  state.keys[index]=UINT64_MAX;
  const uint16_t first=Get<uint16_t>(record->bytes.data(),0x72);
  if (first!=0xffff) {
    uint16_t at=first;
    size_t traversed=0;
    for (;;) {
      if (at>=state.links.size() || ++traversed>state.links.size())
        throw std::invalid_argument("invalid native source release link chain");
      const uint16_t next=Get<uint16_t>(state.links[at].bytes.data(),0x34);
      if (next==0xffff) break;
      at=next;
    }
    Put(state.links[at].bytes.data(),0x34,state.freeLink);state.freeLink=first;
    Put(record->bytes.data(),0x72,uint32_t(0xffff));
  }
  slot.generation=std::max<uint16_t>(1,uint16_t((uint32_t(slot.generation)+1)&0x7fff));
  return status==1;
}
namespace {
uint32_t InstanceWords(const void* manager,size_t field) {
  const uint32_t count=Get<uint32_t>(manager,field);
  if(count>64 && field==0x390) throw std::invalid_argument("native instance property bitmap exceeds inline storage");
  return uint32_t(std::bit_cast<int32_t>(count+63u)>>6);
}
uint16_t SourceOffset(const SourceRecord& source,const SourceRecord* base) {
  const auto difference=std::bit_cast<intptr_t>(reinterpret_cast<uintptr_t>(&source)-reinterpret_cast<uintptr_t>(base));
  return uint16_t(difference/120);
}
template<class F> void InstanceProperties(SourceInstanceContext& context,SourceRecord& source,F&& call) {
  const auto* manager=context.manager.data();const uint32_t words=InstanceWords(manager,0x390);
  for(uint32_t word=0;word<words;++word) {
    uint64_t mask=Get<uint64_t>(manager,0x380+size_t(word)*8);
    while(mask) {
      const uint32_t bit=std::countl_zero(mask),index=word*64+bit;
      auto* property=Get<uint8_t**>(manager,0x388)[index];
      auto* row=Get<uint8_t*>(property,8)+uint64_t(SourceOffset(source,context.propertySourceBase))*Get<uint64_t>(property,0x10);
      call(property,row);mask^=uint64_t(0x8000000000000000)>>(bit&63);
    }
  }
}
SourceInstanceRecord* Instance(const void* manager,uint32_t index) {
  return Get<SourceInstanceRecord*>(manager,0x348)+index;
}
void ClearActiveBuffer(const void* manager,int32_t index) {
  std::array<uint8_t,0x108> zero{};
  std::memcpy(Get<uint8_t*>(manager,0x330)+intptr_t(index)*0x108,zero.data(),zero.size());
}
}
SourceInstanceRecord* FindSourceInstance(SourceInstanceContext& context,const SourceRecord* source,uint16_t target) {
  if(!source)return nullptr;
  const auto* manager=context.manager.data();
  uint16_t index=Get<uint16_t>(source->bytes.data(),0x6c);
  while(index!=0xffff) {
    const bool valid=index<Get<uint32_t>(manager,0x340);
    if(index==target)return valid?Instance(manager,index):nullptr;
    if(!valid)throw std::invalid_argument("source instance chain is outside native storage");
    index=Get<uint16_t>(Instance(manager,index)->bytes.data(),0x1e);
  }
  return nullptr;
}
SourceInstanceRecord* AcquireSourceInstance(SourceInstanceContext& context,SourceRecord& source,uint32_t flags,
                                          const char* caller,SourceInstanceEnv& env) {
  auto* manager=context.manager.data();auto* p=source.bytes.data();
  const uint16_t index=Get<uint16_t>(manager,0x356);
  if(index==0xffff) {
    env.AllocationFailed(0x34b,caller,Get<uint32_t>(manager,0x340),Get<const char*>(p,0x40));return nullptr;
  }
  auto* instance=Instance(manager,index);auto* q=instance->bytes.data();
  Put(manager,0x356,Get<uint16_t>(q,0x1e));
  Put(q,0x1c,uint32_t(0xffffffff));Put(q,4,uint32_t(0xffffffff));Put(q,0x18,uint32_t(0));
  Put(q,0,uint8_t(0));Put(q,8,uint32_t(0));Put(q,0xc,uint32_t(0xffffffff));
  Put(q,1,uint16_t(0));Put(q,3,uint8_t(0));Put(q,0x10,flags);Put(q,0x14,flags);Put(q,0x18,uint32_t(0));
  Put(q,4,SourceOffset(source,Get<SourceRecord*>(manager,0x38)));
  Put(q,0x1e,Get<uint16_t>(p,0x6c));Put(manager,0x350,Get<uint32_t>(manager,0x350)+1);
  const uint16_t next=Get<uint16_t>(q,0x1e);
  if(next!=0xffff) Put(Instance(manager,next)->bytes.data(),0x1c,index);
  else {
    const uint32_t words=InstanceWords(manager,0x358);
    auto* occupied=Get<uint64_t*>(manager,0x360);
    Put(manager,0x35c,Get<uint32_t>(manager,0x35c)+1);
    uint32_t active=UINT32_MAX;
    for(uint32_t word=0;word<words;++word) {
      const uint64_t available=~occupied[word];
      if(available) { active=word*64+uint32_t(std::countl_zero(available));break; }
    }
    if(active==UINT32_MAX) {
      env.AllocationFailed(0x364,caller,Get<uint32_t>(manager,0x358),Get<const char*>(p,0x40));
      ReleaseSourceInstance(context,index,env);return nullptr;
    }
    Put(p,0x70,uint16_t(Get<uint16_t>(p,0x70)|2));Put(p,0x50,active);
    Get<uint64_t*>(manager,0x360)[active>>6]|=uint64_t(0x8000000000000000)>>(active&63);
    Get<uint16_t*>(manager,0x368)[active]=Get<uint16_t>(q,4);
    ClearActiveBuffer(manager,std::bit_cast<int32_t>(active));
    auto* actor=env.Actor(*reinterpret_cast<uint32_t*>(p+0x68));
    if(actor) {
      auto* component=env.SoundSourceComponent(actor,Get<uint16_t>(actor,0x88)>0);
      if(component) Put(component,0x160,uint16_t(Get<uint16_t>(component,0x160)&0xffbf));
    }
  }
  InstanceProperties(context,source,[&](uint8_t* property,uint8_t* row){env.AddInstance(property,source,row,*instance);});
  Put(p,0x6e,uint16_t(Get<uint16_t>(p,0x6e)+1));Put(p,0x6c,index);return instance;
}
void ReleaseSourceInstance(SourceInstanceContext& context,uint32_t index,SourceInstanceEnv& env) {
  auto* manager=context.manager.data();auto* instance=Instance(manager,index);auto* q=instance->bytes.data();
  const uint16_t sourceIndex=Get<uint16_t>(q,4),previous=Get<uint16_t>(q,0x1c),next=Get<uint16_t>(q,0x1e);
  auto& source=Get<SourceRecord*>(manager,0x38)[sourceIndex];auto* p=source.bytes.data();
  InstanceProperties(context,source,[&](uint8_t* property,uint8_t* row){env.RemoveInstance(property,source,row,*instance);});
  if(previous==0xffff) Put(p,0x6c,next);
  else Put(Instance(manager,previous)->bytes.data(),0x1e,next);
  if(Get<uint16_t>(q,0x1e)!=0xffff) Put(Instance(manager,next)->bytes.data(),0x1c,previous);
  Put(q,0x1c,uint32_t(0xffffdead));Put(q,0,uint8_t(0));Put(q,4,uint32_t(0xffffffff));
  Put(q,8,uint32_t(0));Put(q,0xc,uint32_t(0xffffffff));Put(q,0x10,uint64_t(0));Put(q,0x18,uint32_t(0));
  Put(q,1,uint16_t(0));Put(q,3,uint8_t(0));Put(q,0x1e,Get<uint16_t>(manager,0x356));
  Put(manager,0x350,Get<uint32_t>(manager,0x350)-1);Put(manager,0x356,uint16_t(index));
  Put(p,0x6e,uint16_t(Get<uint16_t>(p,0x6e)-1));
  if(Get<uint16_t>(p,0x6c)==0xffff) {
    ClearActiveBuffer(manager,Get<int32_t>(p,0x50));
    const int32_t active=Get<int32_t>(p,0x50);
    Get<uint64_t*>(manager,0x360)[active>>6]&=~(uint64_t(0x8000000000000000)>>(uint32_t(active)&63));
    Put(p,0x50,uint32_t(0xffffffff));Put(manager,0x35c,Get<uint32_t>(manager,0x35c)-1);
    InstanceProperties(context,source,[&](uint8_t* property,uint8_t* row){env.DeactivateSource(property,source,row);});
  }
  if(Get<SourceSlot*>(manager,0x40)[sourceIndex].generation&0x8000 && Get<uint16_t>(p,0x6c)==0xffff) {
    env.ReleaseSource(context.manager,sourceIndex);return;
  }
  float radius=0;uint16_t head=Get<uint16_t>(p,0x6c);auto* instances=Get<SourceInstanceRecord*>(manager,0x348);
  while(head!=0xffff) {
    const auto* row=instances[head].bytes.data();
    radius=simd::cvtss_f32(simd::max_ss(simd::set_ss(Get<float>(row,0x18)),simd::set_ss(radius)));
    head=Get<uint16_t>(row,0x1e);
  }
  SetSourceRadius(context.manager,source,radius,env);
}
void SetSourceRadius(SourceInstanceManager manager,SourceRecord& source,float radius,SourceInstanceEnv& env) {
  auto* p=source.bytes.data();
  std::array<float,4> info{Get<float>(p,0),Get<float>(p,4),Get<float>(p,8),0};
  radius=simd::cvtss_f32(simd::min_ss(simd::set_ss(radius),simd::set_ss(16383.5f)));
  info[3]=radius;env.Position(manager.data()+0x58,Get<uint32_t>(p,0x54),info);
  Put(p,0x60,radius);
}
void CreateActorSource(ActorSoundSource& component,uint32_t& handle,SourcePool& pool,
                       const ActorSourceProperties& properties,ActorSourceEnv& env) {
  if (!component.actor) throw std::invalid_argument("actor sound source has no native owner");
  const auto* actor=component.actor;
  const char* name=actor->name;
  std::array<float,16> root={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}; //native initialized a019980
  if (actor->root) root=actor->root->matrix;
  if (actor->root && !actor->root->normalized) {
    std::array<float,16> scratch;
    const auto normalized=env.NormalizeTransform(*actor->root,scratch);
    std::memcpy(root.data(),normalized.data(),sizeof root);
  }
  actor=component.actor; //native rereads actor after the normalization service
  if (!actor) throw std::invalid_argument("actor sound source lost its native owner");
  const uint32_t owner=((uint32_t(actor->generation)&0x7ff)<<20)|(actor->index&0xfffff);
  CreatePoolSource(pool,handle,root,name,7,owner,env);
  auto* source=FindPoolSource(pool,handle);
  if (!source) return;
  Put(source->bytes.data(),0x70,uint16_t((((component.flags&0x80)|1)<<3)|((component.flags>>4)&0xf0)));
  const auto at=reinterpret_cast<uintptr_t>(source),base=reinterpret_cast<uintptr_t>(pool.records.data());
  if (at<base || (at-base)%sizeof(SourceRecord) || (at-base)/sizeof(SourceRecord)>=pool.records.size())
    throw std::invalid_argument("actor source is outside native record storage");
  const uint16_t slot=uint16_t((at-base)/sizeof(SourceRecord));
  const auto row=[slot](const SourcePropertyTable& table,size_t required) {
    if (slot && table.stride>SIZE_MAX/slot) throw std::invalid_argument("native source property stride overflow");
    const size_t offset=slot*table.stride;
    if (offset>table.bytes.size() || required>table.bytes.size()-offset)
      throw std::invalid_argument("incomplete native actor source property table");
    return table.bytes.data()+offset;
  };
  auto* flags=row(properties.flags48,0x4c);
  Put(flags,0x48,Get<uint32_t>(flags,0x48)|((component.flags>>4)&1));
  auto* flag=row(properties.flag4,5);
  Put(flag,4,uint8_t((component.flags>>12)&1));
  auto* activity=row(properties.activity,0x10);
  const uint32_t bits=Get<uint32_t>(activity,0)|((component.flags>>3)&1);
  Put(activity,0,bits);Put(activity,4,component.value);
  if (bits&0x40) return;
  if (component.sharedSlot==-1) {
    const uint32_t slot=env.AllocateSharedSlot();
    Put(activity,0xc,slot);component.sharedSlot=std::bit_cast<int32_t>(slot);
  } else {
    Put(activity,0xc,component.sharedSlot);
    env.RetainSharedSlot(component.sharedSlot);
  }
}
uint32_t AllocateSharedSourceSlot(SourceSharedSlots& state) {
  if (state.occupied.size()>UINT32_MAX) throw std::invalid_argument("native shared source word count overflow");
  auto* words=state.occupied.data();const auto count=uint32_t(state.occupied.size());
  for(uint32_t word=0;word<count;++word) {
    const uint64_t free=~words[word];
    if(!free)continue;
    const uint32_t slot=(word<<6)+uint32_t(std::countl_zero(free));
    if(slot==UINT32_MAX)return slot;
    if(slot>=state.records.size()||slot>=state.references.size())
      throw std::invalid_argument("incomplete native shared source storage");
    words[slot>>6]|=uint64_t(0x8000000000000000)>>(slot&63);
    for(size_t at=0;at<16;at+=4)Put(state.records[slot].bytes.data(),at,uint32_t(0));
    state.references[slot]=1;return slot;
  }
  return UINT32_MAX;
}
void RetainSharedSourceSlot(SourceSharedSlots& state,int32_t slot) {
  if(slot<0||uint32_t(slot)>=state.references.size())throw std::invalid_argument("invalid native shared source retain index");
  ++state.references[uint32_t(slot)];
}
void ReleaseSharedSourceSlot(SourceSharedSlots& state,int32_t slot) {
  if(slot==-1)return;
  if(slot<0||uint32_t(slot)>=state.references.size())throw std::invalid_argument("invalid native shared source release index");
  if(--state.references[uint32_t(slot)])return;
  if(uint32_t(slot)>=state.records.size()||uint32_t(slot)>>6>=state.occupied.size())
    throw std::invalid_argument("incomplete native shared source release storage");
  state.occupied[uint32_t(slot)>>6]&=~(uint64_t(0x8000000000000000)>>(uint32_t(slot)&63));
  for(size_t at=0;at<16;at+=4)Put(state.records[uint32_t(slot)].bytes.data(),at,uint32_t(0));
}
}  // namespace msm2::audio
