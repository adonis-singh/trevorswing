#include "msm2/wwise_position.h"

#include <bit>
#include <cstring>
#include <stdexcept>

#include "tse/simd.h"

namespace msm2::wwise {
namespace {
template<class T> T Get(const uint8_t* record, size_t at) {
  T value; std::memcpy(&value, record + at, sizeof value); return value;
}
template<class T> void Put(uint8_t* record, size_t at, T value) {
  std::memcpy(record + at, &value, sizeof value);
}
void CopyPositionChunk(uint8_t* destination, const uint8_t* source) {
  std::array<uint8_t, 16> chunk;
  std::memcpy(chunk.data(), source, chunk.size());
  std::memcpy(destination, chunk.data(), chunk.size());
}
struct ObjectNodeLink {uint8_t* node;uint8_t* link;};
ObjectNodeLink FindObjectNodeLink(const uint8_t* registry,uint64_t key) {
  const uint32_t count=Get<uint32_t>(registry,0x30);
  if(!count)return {};
  auto* link=Get<uint8_t*>(registry,0x28)+uint64_t(uint32_t(key)%count)*8;
  auto* node=Get<uint8_t*>(link,0);
  while(node&&Get<uint64_t>(node,8)!=key) {link=node;node=Get<uint8_t*>(node,0);}
  return {node,link};
}
uint8_t* FindObjectNode(const uint8_t* registry,uint64_t key) {return FindObjectNodeLink(registry,key).node;}
using simd::add_ss;
using simd::sub_ss;
using simd::mul_ss;
using simd::div_ss;
constexpr float F(uint32_t bits) { return std::bit_cast<float>(bits); }
float Abs(float x) { return F(std::bit_cast<uint32_t>(x) & 0x7fffffffu); }
float Neg(float x) { return F(std::bit_cast<uint32_t>(x) ^ 0x80000000u); }
bool Below(float x, float y) { return simd::comi_ss(simd::set_ss(x), simd::set_ss(y)).cf; }
bool Equal(float x, float y) { return simd::comi_ss(simd::set_ss(x), simd::set_ss(y)).zf; }
float Min(float x, float y) { return simd::cvtss_f32(simd::min_ss(simd::set_ss(x), simd::set_ss(y))); }
float Max(float x, float y) { return simd::cvtss_f32(simd::max_ss(simd::set_ss(x), simd::set_ss(y))); }
SoundPosition Position(const AttenuationRay& ray) {
  SoundPosition out;
  std::memcpy(&out, ray.geometry, sizeof out);
  return out;
}
std::array<float, 3> Delta(const std::array<double, 3>& a, const std::array<double, 3>& b) {
  std::array<float, 3> out;
  for (unsigned i = 0; i < 3; ++i)
    out[i] = simd::cvtss_f32(simd::cvtpd_ps(simd::set_sd(simd::sub_sd(a[i], b[i]))));
  return out;
}
float Dot(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return add_ss(add_ss(mul_ss(a[1], b[1]), mul_ss(a[0], b[0])), mul_ss(a[2], b[2]));
}
float Length(const std::array<float, 3>& a) { return simd::sqrt_ss(Dot(a, a)); }
// Native shared polynomial constants 0x8c1b1c4..1dc; operation order is significant near |x|=1.
float AnglePolynomial(float x) {
  float p = sub_ss(mul_ss(x, F(0x42a8a11b)), F(0x4372b84f));
  p = add_ss(mul_ss(p, x), F(0x43836812));
  p = sub_ss(mul_ss(p, x), F(0x43031cc3));
  p = add_ss(mul_ss(p, x), F(0x41ed4ad5));
  p = sub_ss(mul_ss(p, x), F(0x3fb9d5d7));
  return mul_ss(p, x);
}
float ConeAngle(float x) {
  x = Max(Min(x, 1), -1);
  float a = sub_ss(F(0x3fc4dba2), AnglePolynomial(Abs(x)));
  return Below(x, 0) ? sub_ss(F(0x40490fdb), a) : a;
}
}  // namespace

void SetListenerPosition(AudioListener& listener, const SoundPosition& position) {
  listener.position = position.position;
  listener.front = listener.basis[2] = position.front;
  listener.basis[1] = position.up;
  const auto& f = position.front;
  const auto& u = position.up;
  listener.basis[0] = {sub_ss(mul_ss(f[2], u[1]), mul_ss(f[1], u[2])),
                       sub_ss(mul_ss(f[0], u[2]), mul_ss(u[0], f[2])),
                       sub_ss(mul_ss(u[0], f[1]), mul_ss(f[0], u[1]))};
}

void UpdateEmitterPositions(std::span<uint8_t, 0x80> emitter, const uint8_t* positions,
                            uint32_t count, uint8_t type, AudioObjectPositionEnv& env) {
  auto* record = emitter.data();
  bool copy = true;
  if (count != Get<uint16_t>(record, 0x38)) {
    if (auto* old = Get<uint8_t*>(record, 0x20)) {
      Put(record, 0x38, uint16_t(0));
      env.FreePositions(old);
      Put(record, 0x20, static_cast<uint8_t*>(nullptr));
    }
    if (count) {
      const uint64_t bytes = uint64_t(count) * 0x38;
      auto* allocation = env.AllocatePositions(bytes);
      if (!allocation) copy = false;
      else {
        std::memset(allocation, 0, size_t(bytes));
        Put(record, 0x20, allocation);
        Put(record, 0x38, uint16_t(count));
      }
    }
  }
  if (copy) {
    for (uint32_t i = 0; i < Get<uint16_t>(record, 0x38); ++i) {
      const size_t offset = size_t(i) * 0x38;
      auto* output = Get<uint8_t*>(record, 0x20) + offset;
      CopyPositionChunk(output, positions + offset);
      CopyPositionChunk(output + 0x10, positions + offset + 0x10);
      CopyPositionChunk(output + 0x20, positions + offset + 0x20);
      Put(Get<uint8_t*>(record, 0x20), offset + 0x30, Get<uint32_t>(positions, offset + 0x30));
    }
  }
  record[0x3a] ^= (record[0x3a] ^ type) & 7;
  if (Get<uint32_t>(record, 0x68)) env.RefreshEmitter(record + 0x50);
  Put(record, 0x7c, Get<uint32_t>(record, 0x7c) | 1u);
}

uint32_t UpdateListenerPosition(std::span<uint8_t, 0xa0> listener, const SoundPosition* position,
                                AudioObjectPositionEnv& env) {
  auto* record = listener.data();
  auto* source = reinterpret_cast<const uint8_t*>(position);
  CopyPositionChunk(record + 0x60, source);
  CopyPositionChunk(record + 0x70, source + 0x10);
  CopyPositionChunk(record + 0x80, source + 0x20);
  const uint32_t upX = Get<uint32_t>(record, 0x6c);
  const float fy = Get<float>(source, 4), fz = Get<float>(source, 8);
  const float fx = Get<float>(source, 0), ux = Get<float>(source, 0xc);
  const float uy = Get<float>(source, 0x10), uz = Get<float>(source, 0x14);
  Put(record, 0x48, upX);
  Put(record, 0x4c, Get<uint32_t>(record, 0x70));
  Put(record, 0x50, Get<uint32_t>(record, 0x74));
  Put(record, 0x54, Get<uint32_t>(record, 0x60));
  Put(record, 0x58, Get<uint32_t>(record, 0x64));
  Put(record, 0x5c, Get<uint32_t>(record, 0x68));
  Put(record, 0x3c, sub_ss(mul_ss(fz, uy), mul_ss(fy, uz)));
  Put(record, 0x44, sub_ss(mul_ss(ux, fy), mul_ss(fx, uy)));
  Put(record, 0x40, sub_ss(mul_ss(fx, uz), mul_ss(ux, fz)));
  auto* owner = Get<uint8_t*>(record, 8);
  env.RefreshListener(Get<uint64_t>(owner, 0x58));
  return 1;
}

uint32_t UpdateAudioObjectPositions(std::span<uint8_t, 0x38> registry, uint64_t object,
                                   const uint8_t* positions, uint32_t count, uint8_t type,
                                   uint8_t flags, AudioObjectPositionEnv& env) {
  auto* node=FindObjectNode(registry.data(),object);
  if (!node) return 2;
  // The entry's object pointer remains live across required acquire/refresh callbacks.
  if (flags & 1) {
    auto* owner = Get<uint8_t*>(node, 0x10);
    auto* emitter = flags & 4 ? env.AcquireEmitter(owner) : Get<uint8_t*>(owner, 8);
    if (emitter) UpdateEmitterPositions(std::span<uint8_t, 0x80>(emitter, 0x80), positions, count, type, env);
  }
  if ((flags & 2) && count) {
    auto* owner = Get<uint8_t*>(node, 0x10);
    auto* listener = flags & 4 ? env.AcquireListener(owner) : Get<uint8_t*>(owner, 0x20);
    if (listener) UpdateListenerPosition(std::span<uint8_t, 0xa0>(listener, 0xa0),
                                        reinterpret_cast<const SoundPosition*>(positions), env);
  }
  return 1;
}

namespace {
uint8_t* AcquirePositionComponent(std::span<uint8_t, 0x60> owner, bool listener,
                                  AudioPositionComponentEnv& env) {
  const size_t offset = listener ? 0x20 : 8;
  if (auto* cached = Get<uint8_t*>(owner.data(), offset)) return cached;
  auto* allocation = env.AllocateComponent(listener ? 0xa0 : 0x80);
  if (!allocation) return nullptr;
  auto* component = env.ConstructComponent(allocation, listener);
  if (!component) return nullptr;
  Put(owner.data(), offset, component);
  Put(component, 8, owner.data());
  if (env.InitializeComponent(component, Get<uint64_t>(owner.data(), 0x58)) == 1) return component;
  env.DestroyComponent(component);
  env.FreeComponent(component);
  Put(owner.data(), offset, static_cast<uint8_t*>(nullptr));
  return nullptr;
}
}
uint8_t* AcquireEmitterComponent(std::span<uint8_t, 0x60> owner, AudioPositionComponentEnv& env) {
  return AcquirePositionComponent(owner, false, env);
}
uint8_t* AcquireListenerComponent(std::span<uint8_t, 0x60> owner, AudioPositionComponentEnv& env) {
  return AcquirePositionComponent(owner, true, env);
}

namespace {
void RegisterPositionComponent(uint8_t* component, AudioPositionComponentClass context) {
  Put(component, 8, static_cast<uint8_t*>(nullptr));
  Put(component, 0, context.baseVtable);
  Put(component, 0x18, Get<uint8_t*>(context.list.data(), 8));
  Put(component, 0x10, static_cast<uint8_t*>(nullptr));
  if (!Get<uint8_t*>(context.list.data(), 0x10)) Put(context.list.data(), 0x10, component);
  else Put(Get<uint8_t*>(context.list.data(), 8), 0x10, component);
  Put(context.list.data(), 0, Get<uint32_t>(context.list.data(), 0) + 1u);
  Put(context.list.data(), 8, component);
}
}
uint8_t* ConstructEmitterComponent(std::span<uint8_t, 0x80> component,
                                   AudioPositionComponentClass context) {
  auto* record = component.data();
  RegisterPositionComponent(record, context);
  Put(record, 0x7c, Get<uint32_t>(record, 0x7c) | 1u);
  Put(record, 0, context.vtable);
  record[0x3a] &= 0xf8;
  for (size_t offset : {0x20u, 0x28u, 0x30u, 0x40u, 0x48u, 0x60u, 0x68u, 0x70u})
    Put(record, offset, uint64_t(0));
  Put(record, 0x38, uint16_t(0));
  Put(record, 0x78, uint32_t(0x3f800000));
  return record;
}
uint8_t* ConstructListenerComponent(std::span<uint8_t, 0xa0> component,
                                    AudioPositionComponentClass context) {
  auto* record = component.data();
  RegisterPositionComponent(record, context);
  Put(record, 0, context.vtable);
  Put(record, 0x38, uint32_t(0));
  Put(record, 0x90, uint32_t(0x3f800000));
  record[0x94] = 1;
  for (size_t offset : {0x20u, 0x28u, 0x30u, 0x98u}) Put(record, offset, uint64_t(0));
  // Native default transform 0x8c1b180..1a0: front(0,0,1), up(0,1,0), world(0,0,0).
  const std::array<uint32_t, 12> transform{0,0,0x3f800000,0,0x3f800000,0,0,0,0,0,0,0};
  std::memcpy(record + 0x60, transform.data(), sizeof transform);
  Put(record, 0x48, Get<uint32_t>(record, 0x6c));
  Put(record, 0x4c, Get<uint32_t>(record, 0x70));
  Put(record, 0x50, Get<uint32_t>(record, 0x74));
  Put(record, 0x54, Get<uint32_t>(record, 0x60));
  Put(record, 0x58, Get<uint32_t>(record, 0x64));
  Put(record, 0x5c, Get<uint32_t>(record, 0x68));
  Put(record, 0x3c, uint32_t(0x3f800000));
  Put(record, 0x40, uint32_t(0x80000000));
  Put(record, 0x44, uint32_t(0));
  return record;
}

uint32_t InitializeListenerComponent(std::span<uint8_t, 0xa0> component, AudioObjectPositionEnv& env) {
  auto* owner = Get<uint8_t*>(component.data(), 8);
  auto* emitter = Get<uint8_t*>(owner, 8);
  if (emitter && Get<uint16_t>(emitter, 0x38)) {
    UpdateListenerPosition(component, Get<const SoundPosition*>(emitter, 0x20), env);
    Put(component.data(), 0x90, Get<uint32_t>(emitter, 0x78));
    owner = Get<uint8_t*>(component.data(), 8);
    env.RefreshListener(Get<uint64_t>(owner, 0x58));
  }
  return 1;
}

void ResetEmitterPositionStorage(std::span<uint8_t, 0x20> positions, AudioPositionLifetimeEnv& env) {
  auto* record=positions.data();
  if(auto* buffer=Get<uint8_t*>(record,0)) {
    Put(record,0x18,uint16_t(0));env.FreePositionResource(5,buffer);
    Put(record,0,static_cast<uint8_t*>(nullptr));
  }
  auto* row=Get<uint8_t*>(record,8);
  while(reinterpret_cast<uintptr_t>(row)!=reinterpret_cast<uintptr_t>(Get<uint8_t*>(record,8))+
                                           uint64_t(Get<uint32_t>(record,0x10))*0x18) {
    if(auto* buffer=Get<uint8_t*>(row,8)) {
      Put(row,0x10,0u);env.FreePositionResource(0,buffer);
      Put(row,8,static_cast<uint8_t*>(nullptr));Put(row,0x14,0u);
    }
    row+=0x18;
  }
  if(auto* rows=Get<uint8_t*>(record,8)) {
    Put(record,0x10,0u);env.FreePositionResource(0,rows);
    Put(record,8,static_cast<uint8_t*>(nullptr));Put(record,0x14,0u);
  }
}
namespace {
void UnlinkPositionComponent(uint8_t* record,AudioPositionComponentClass context,const void* destroyedVtable) {
  Put(record,0,context.baseVtable);
  if(auto* next=Get<uint8_t*>(record,0x10))Put(next,0x18,Get<uint8_t*>(record,0x18));
  auto* previous=Get<uint8_t*>(record,0x18);
  auto* next=Get<uint8_t*>(record,0x10);
  if(record==Get<uint8_t*>(context.list.data(),0x10))Put(context.list.data(),0x10,next);
  else Put(previous,0x10,next);
  if(record==Get<uint8_t*>(context.list.data(),8))Put(context.list.data(),8,previous);
  Put(context.list.data(),0,Get<uint32_t>(context.list.data(),0)-1u);
  Put(record,0,destroyedVtable);
}
}
void DestroyEmitterPositionComponent(std::span<uint8_t, 0x80> component,AudioPositionComponentClass context,
                                     const void* destroyedVtable,AudioPositionLifetimeEnv& env) {
  auto* record=component.data();Put(record,0,context.vtable);
  if(auto* buffer=Get<uint8_t*>(record,0x40)) {
    Put(record,0x48,0u);env.FreePositionResource(0,buffer);
    Put(record,0x40,static_cast<uint8_t*>(nullptr));Put(record,0x4c,0u);
  }
  if(auto* buffer=Get<uint8_t*>(record,0x60)) {
    Put(record,0x68,0u);
    if(buffer!=record+0x50)env.FreePositionResource(4,buffer);
    Put(record,0x60,static_cast<uint8_t*>(nullptr));Put(record,0x6c,0u);
  }
  ResetEmitterPositionStorage(std::span<uint8_t,0x20>(record+0x20,0x20),env);
  UnlinkPositionComponent(record,context,destroyedVtable);
}
uint8_t* DestroyListenerPositionComponent(std::span<uint8_t, 0xa0> component,uint32_t flags,
                                         AudioPositionComponentClass context,const void* destroyedVtable,
                                         AudioPositionLifetimeEnv& env) {
  auto* record=component.data();Put(record,0,context.vtable);
  if(auto* probe=Get<uint8_t*>(record,0x98)) {
    auto* owner=Get<uint8_t*>(record,8);
    env.RemoveDistanceProbe(Get<uint8_t*>(probe,8),Get<uint64_t>(owner,0x58));
    probe=Get<uint8_t*>(record,0x98);
    ReleaseAudioVoiceContext(std::span<uint8_t,0x68>(probe,0x68),env);
    Put(record,0x98,static_cast<uint8_t*>(nullptr));
    owner=Get<uint8_t*>(record,8);env.RefreshRemovedListener(Get<uint64_t>(owner,0x58));
  }
  if(auto* buffer=Get<uint8_t*>(record,0x20)) {
    env.FreePositionResource(4,buffer);Put(record,0x20,static_cast<uint8_t*>(nullptr));
  }
  UnlinkPositionComponent(record,context,destroyedVtable);
  if(flags&1)env.DeleteListenerAllocation(record,0xa0);
  return record;
}

uint8_t* DestroyEmitterPositionAllocation(uint8_t* components,uint32_t flags,AudioPositionComponentClass context,
                                          const void* destroyedVtable,AudioEmitterAllocationEnv& env) {
  if(flags&2) {
    auto* header=components-0x10;uint64_t count=Get<uint64_t>(header,0);
    uintptr_t end=reinterpret_cast<uintptr_t>(components)+count*0x80;
    while(count) {
      end-=0x80;DestroyEmitterPositionComponent(std::span<uint8_t,0x80>(reinterpret_cast<uint8_t*>(end),0x80),context,destroyedVtable,env);
      --count;
    }
    if(flags&1)env.DeleteEmitterAllocation(header,Get<uint64_t>(header,0)*0x80+0x10,true);
    return header;
  }
  DestroyEmitterPositionComponent(std::span<uint8_t,0x80>(components,0x80),context,destroyedVtable,env);
  if(flags&1)env.DeleteEmitterAllocation(components,0x80,false);
  return components;
}

uint8_t* FindAudioObject(std::span<const uint8_t,0x38> registry,uint64_t object) {
  auto* node=FindObjectNode(registry.data(),object);
  return node?Get<uint8_t*>(node,0x10):nullptr;
}
namespace {
struct SortedAudioKey {const uint64_t* slot;bool found;};
SortedAudioKey FindSortedAudioKey(const uint8_t* keys,uint64_t object) {
  const auto* data=Get<const uint64_t*>(keys,0x10);
  uint32_t remaining=Get<uint32_t>(keys,0x18),begin=0;
  while(remaining) {
    const uint32_t middle=begin+(remaining>>1);
    const auto* slot=reinterpret_cast<const uint64_t*>(reinterpret_cast<uintptr_t>(data)+
                           int64_t(std::bit_cast<int32_t>(middle))*8);
    const uint64_t value=Get<uint64_t>(reinterpret_cast<const uint8_t*>(slot),0);
    if(value==object)return {slot,true};
    if(value<object) {begin=middle+1;--remaining;}
    remaining>>=1;
  }
  return {reinterpret_cast<const uint64_t*>(reinterpret_cast<uintptr_t>(data)+
                int64_t(std::bit_cast<int32_t>(begin))*8),false};
}
uint8_t* AudioKeyEnd(uint8_t* data,uint32_t count) {
  return reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(data)+uint64_t(count)*8);
}
}
const uint64_t* FindAudioListenerKey(std::span<const uint8_t,0x20> keys,uint64_t object) {
  const auto result=FindSortedAudioKey(keys.data(),object);
  return result.found?result.slot:nullptr;
}
uint64_t* FindAudioPositionDirtyKey(AudioPositionDirtyKeys keys,uint64_t object,bool& found) {
  const auto result=FindSortedAudioKey(keys.data(),object);found=result.found;
  return const_cast<uint64_t*>(result.slot);
}
bool GrowAudioPositionDirtyKeys(AudioPositionDirtyKeys keys,uint32_t additional,AudioPositionDirtyEnv& env) {
  auto* record=keys.data();const uint32_t count=Get<uint32_t>(record,0x18);
  const uint32_t capacity=Get<uint32_t>(record,0x1c)+additional;
  const uint64_t bytes=uint64_t(capacity)*8;auto* buffer=record;
  if(bytes>8) {
    auto* old=Get<uint8_t*>(record,0x10);
    if(old==record) {
      buffer=env.AllocateDirtyKeys(bytes);
      if(!buffer)return false;
      std::memcpy(buffer,record,uint32_t(count*8));
    } else buffer=env.ReallocateDirtyKeys(old,bytes);
  }
  if(!buffer)return false;
  Put(record,0x10,buffer);Put(record,0x1c,capacity);return true;
}
uint64_t* MarkAudioListenerPositionDirty(AudioPositionDirtyKeys keys,uint64_t object,bool& found,
                                        AudioPositionDirtyEnv& env) {
  auto* record=keys.data();auto* slot=FindAudioPositionDirtyKey(keys,object,found);
  if(found)return slot;
  const uint32_t count=Get<uint32_t>(record,0x18),capacity=Get<uint32_t>(record,0x1c);
  uint32_t index=0;
  const bool insertion=slot!=nullptr;
  if(insertion)index=uint32_t((reinterpret_cast<intptr_t>(slot)-
                    reinterpret_cast<intptr_t>(Get<uint8_t*>(record,0x10)))>>3);
  if(count>=capacity&&!GrowAudioPositionDirtyKeys(keys,capacity?capacity+(capacity>>1):1,env))return nullptr;
  if(count>=Get<uint32_t>(record,0x1c))return nullptr;
  if(insertion) {
    auto* destination=AudioKeyEnd(Get<uint8_t*>(record,0x10),index);
    const uint32_t liveCount=Get<uint32_t>(record,0x18);
    if(index<liveCount)std::memmove(destination+8,destination,uint32_t((liveCount-index)*8));
    Put(record,0x18,Get<uint32_t>(record,0x18)+1u);
    slot=reinterpret_cast<uint64_t*>(AudioKeyEnd(Get<uint8_t*>(record,0x10),index));
  } else {
    const uint32_t liveCount=Get<uint32_t>(record,0x18);Put(record,0x18,liveCount+1u);
    slot=reinterpret_cast<uint64_t*>(AudioKeyEnd(Get<uint8_t*>(record,0x10),liveCount));
  }
  if(slot)Put(reinterpret_cast<uint8_t*>(slot),0,object);
  return slot;
}
bool MergeAudioEmitterPositionDirtyKeys(AudioPositionDirtyKeys keys,std::span<const uint8_t,0x20> subscriptions,
                                        AudioPositionDirtyEnv& env) {
  auto* record=keys.data();const auto* source=subscriptions.data();
  auto* left=Get<uint8_t*>(record,0x10);auto* right=Get<uint8_t*>(source,0x10);
  const uint32_t oldCount=Get<uint32_t>(record,0x18);uint32_t shared=0;
  const auto* leftEnd=AudioKeyEnd(left,oldCount);
  const auto* rightEnd=AudioKeyEnd(right,Get<uint32_t>(source,0x18));
  while(left!=leftEnd&&right!=rightEnd) {
    const auto a=Get<uint64_t>(left,0),b=Get<uint64_t>(right,0);
    if(a==b) {++shared;left+=8;right+=8;}
    else if(a<b)left+=8;else right+=8;
  }
  const uint32_t count=oldCount-shared+Get<uint32_t>(source,0x18);
  uint64_t inlineKey=0;uint8_t* allocation=nullptr;
  if(count) {
    if(uint64_t(count)*8<=8)allocation=reinterpret_cast<uint8_t*>(&inlineKey);
    else {allocation=env.ReallocateDirtyKeys(nullptr,uint64_t(count)*8);if(!allocation)return false;}
  }
  auto* output=allocation;left=Get<uint8_t*>(record,0x10);right=Get<uint8_t*>(source,0x10);
  for(;;) {
    const auto* liveRightEnd=AudioKeyEnd(Get<uint8_t*>(source,0x10),Get<uint32_t>(source,0x18));
    const auto* liveLeftEnd=AudioKeyEnd(Get<uint8_t*>(record,0x10),Get<uint32_t>(record,0x18));
    if(right==liveRightEnd) {
      if(left==liveLeftEnd)break;
      Put(output,0,Get<uint64_t>(left,0));left+=8;
    } else if(left==liveLeftEnd||Get<uint64_t>(left,0)>Get<uint64_t>(right,0)) {
      Put(output,0,Get<uint64_t>(right,0));right+=8;
    } else {
      const uint64_t value=Get<uint64_t>(left,0);left+=8;
      Put(output,0,value);if(value==Get<uint64_t>(right,0))right+=8;
    }
    output+=8;
  }
  if(auto* old=Get<uint8_t*>(record,0x10)) {
    Put(record,0x18,0u);if(old!=record)env.FreeDirtyKeys(old);Put(record,0x1c,0u);
  }
  if(allocation==reinterpret_cast<uint8_t*>(&inlineKey)) {Put(record,0,inlineKey);allocation=record;}
  Put(record,0x10,allocation);Put(record,0x18,count);Put(record,0x1c,count);return true;
}

namespace {
uint32_t AudioEmitterPointerHash(const uint8_t* emitter) {
  uint32_t hash=uint32_t(reinterpret_cast<uintptr_t>(emitter));
  hash=(hash^(hash>>16))*0x85ebca6bu;hash=(hash^(hash>>13))*0xc2b2ae35u;
  return hash^(hash>>16);
}
uint32_t GrowPositionBuckets(std::span<uint8_t,0x10> buckets,uint32_t minimum,AudioObjectBucketEnv& env,bool emitters) {
  auto* record=buckets.data();const uint32_t next=NextAudioBucketCountAbove(minimum);
  if(!next)return 2;
  const uint32_t oldCount=Get<uint32_t>(record,8),oldCapacity=Get<uint32_t>(record,0xc);
  auto* oldBuckets=Get<uint8_t*>(record,0);
  Put(record,0,uint64_t(0));Put(record,8,uint64_t(0));
  auto* allocation=env.AllocateObjectBuckets(uint64_t(next)*8);
  if(!allocation) {
    if(auto* current=Get<uint8_t*>(record,0)) {Put(record,8,0u);env.FreeObjectResource(0,current);}
    Put(record,0,oldBuckets);Put(record,8,oldCount);Put(record,0xc,oldCapacity);return 2;
  }
  Put(record,0,allocation);Put(record,0xc,next);uint32_t capacity=next;
  for(uint32_t remaining=next;remaining;--remaining) {
    const uint32_t count=Get<uint32_t>(record,8);
    if(uint64_t(count)<capacity) {
      Put(record,8,count+1);
      const uintptr_t slot=reinterpret_cast<uintptr_t>(Get<uint8_t*>(record,0))+uint64_t(count)*8;
      if(slot) {Put(reinterpret_cast<uint8_t*>(slot),0,uint64_t(0));capacity=Get<uint32_t>(record,0xc);}
    }
  }
  for(uint32_t i=0;i<oldCount;++i) {
    auto* node=Get<uint8_t*>(oldBuckets,uint64_t(i)*8);
    while(node) {
      uint32_t index;uint8_t* following;const size_t link=emitters?0x70:0;
      if(emitters) {following=Get<uint8_t*>(node,link);index=AudioEmitterPointerHash(node)%next;}
      else {index=Get<uint32_t>(node,8)%Get<uint32_t>(record,8);following=Get<uint8_t*>(node,link);}
      auto* current=Get<uint8_t*>(record,0);
      Put(node,link,Get<uint8_t*>(current,uint64_t(index)*8));
      current=Get<uint8_t*>(record,0);Put(current,uint64_t(index)*8,node);node=following;
    }
  }
  if(oldBuckets)env.FreeObjectResource(0,oldBuckets);
  return 1;
}
}
uint32_t GrowAudioObjectRegistry(std::span<uint8_t,0x10> buckets,uint32_t minimum,AudioObjectBucketEnv& env) {
  return GrowPositionBuckets(buckets,minimum,env,false);
}
uint32_t GrowActiveAudioEmitterRegistry(std::span<uint8_t,0x10> buckets,uint32_t minimum,AudioObjectBucketEnv& env) {
  return GrowPositionBuckets(buckets,minimum,env,true);
}
uint32_t RegisterAudioObject(AudioObjectRegistrationContext& context,uint64_t object,AudioObjectRegistryEnv& env) {
  auto* registry=context.registry.data();auto* node=FindObjectNode(registry,object);
  auto* owner=node?Get<uint8_t*>(node,0x10):nullptr;
  if(!node) {
    owner=env.AllocateObject(0x78);
    if(!owner)return 2;
    ConstructAudioVoiceContext(std::span<uint8_t,0x68>(owner,0x68),object,context.voiceVtable);
    Put(owner,0x68,uint64_t(0));Put(owner,0,context.objectVtable);Put(owner,0x70,uint64_t(0));
    const uint32_t count=Get<uint32_t>(registry,0x30);bool grow=!count;
    if(count) {
      const auto numerator=simd::cvtsi64_ss(simd::setzero_ps(),int64_t(Get<uint32_t>(registry,0x38)));
      const auto denominator=simd::cvtsi64_ss(simd::setzero_ps(),int64_t(count));
      const auto cmp=simd::comi_ss(simd::div_ss(numerator,denominator),simd::set_ss(.9f));grow=!cmp.cf&&!cmp.zf;
    }
    if(grow)GrowAudioObjectRegistry(std::span<uint8_t,0x10>(registry+0x28,0x10),count,env);
    const uint32_t current=Get<uint32_t>(registry,0x30);
    if(current) {
      const uint32_t index=uint32_t(object)%current;
      node=FindObjectNode(registry,object);
      if(!node) {
        node=env.AllocateObjectNode();
        if(node) {
          auto* buckets=Get<uint8_t*>(registry,0x28);
          Put(node,0,Get<uint8_t*>(buckets,uint64_t(index)*8));Put(node,8,object);
          buckets=Get<uint8_t*>(registry,0x28);Put(buckets,uint64_t(index)*8,node);
          Put(registry,0x38,Get<uint32_t>(registry,0x38)+1u);
        }
      }
      if(node)Put(node,0x10,owner);
    }
  }
  bool success=false;
  if(node&&owner) {
    if(Get<uint8_t*>(owner,8))success=true;
    else if(auto* emitter=env.AcquireEmitter(owner)) {
      auto* row=context.defaultPosition.data();
      const std::array<uint32_t,4> zero{};
      std::memcpy(row+0x18,zero.data(),0x10);Put(row,8,0x3f800000u);
      Put(row,0x28,uint64_t(0));Put(row,0xc,uint64_t(0x3f80000000000000ull));
      Put(row,0,uint64_t(0));Put(row,0x14,0u);Put(row,0x30,0x3ff3fu);
      UpdateEmitterPositions(std::span<uint8_t,0x80>(emitter,0x80),row,1,0,env);success=true;
    }
    for(auto* audio=context.audioContexts;audio;audio=Get<uint8_t*>(audio,0x10))
      if(env.UsesListener(audio+0xc0,object)&&env.AcquireListener(owner))success=true;
    if(success)return 1;
  }
  if(owner) {env.DestroyObject(owner);env.FreeObjectResource(4,owner);}
  if(node) {
    const uint32_t count=Get<uint32_t>(registry,0x30);
    if(count) {
      const uint32_t index=uint32_t(object)%count;auto* buckets=Get<uint8_t*>(registry,0x28);
      auto* current=Get<uint8_t*>(buckets,uint64_t(index)*8);uint8_t* previous=nullptr;
      while(current&&Get<uint64_t>(current,8)!=object) {previous=current;current=Get<uint8_t*>(current,0);}
      if(current) {
        if(previous)Put(previous,0,Get<uint8_t*>(current,0));else Put(buckets,uint64_t(index)*8,Get<uint8_t*>(current,0));
        env.FreeObjectResource(0,current);Put(registry,0x38,Get<uint32_t>(registry,0x38)-1u);
      }
    }
  }
  return 2;
}

void DestroyAudioObject(std::span<uint8_t,0x78> object,const void* objectVtable,const void* voiceVtable,
                         const void*& observerManager,AudioObjectLifetimeEnv& env) {
  auto* record=object.data();Put(record,0,objectVtable);
  std::array<uint8_t,48> info{};
  Put(info.data(),0,record);Put(info.data(),8,0u);Put(info.data(),0x10,0u);
  Put(info.data(),0x18,uint8_t(0xff));Put(info.data(),0x20,uint8_t(0xff));Put(info.data(),0x28,uint64_t(0));
  DrainAudioObservers(object.subspan<0x68,0xc>(),info,observerManager,env);
  if(auto* observers=Get<uint8_t*>(object.data(),0x68)) {
    Put(record,0x70,0u);env.FreeObjectObserverList(observers);
    Put(record,0x68,static_cast<uint8_t*>(nullptr));Put(record,0x74,0u);
  }
  DestroyAudioVoiceContext(object.first<0x68>(),voiceVtable,env);
}

namespace {
void ReleaseUnregisteredAudioObject(uint8_t* object,AudioObjectRemovalEnv& env) {
  const uint32_t count=Get<uint32_t>(object,0x60)-1u;
  Put(object,0x60,count);Put(object,0x64,uint8_t(0));
  if(!count)env.RetireVoiceContext(object);
  if(Get<uint32_t>(object,0x60)==0) {env.DestroyVoiceContext(object,0);env.FreeVoiceContext(object);}
}
}
void RemoveAudioObject(AudioObjectRegistry registry,uint64_t object,AudioObjectRemovalEnv& env) {
  const auto found=FindObjectNodeLink(registry.data(),object);
  if(!found.node)return;
  auto* owner=Get<uint8_t*>(found.node,0x10);
  Put(found.link,0,Get<uint8_t*>(found.node,0));env.FreeObjectNode(found.node);
  Put(registry.data(),0x38,Get<uint32_t>(registry.data(),0x38)-1u);
  ReleaseUnregisteredAudioObject(owner,env);
}
void RemoveUnretainedAudioObjects(AudioObjectRegistry registry,uint8_t* retained,AudioObjectRemovalEnv& env) {
  auto* table=registry.data()+0x28;const uint32_t count=Get<uint32_t>(table,8);
  if(!count)return;
  auto* buckets=Get<uint8_t*>(table,0);uint32_t bucket=0;
  auto* node=Get<uint8_t*>(buckets,0);uint8_t* previous=nullptr;
  while(!node&&++bucket<count)node=Get<uint8_t*>(buckets,uint64_t(bucket)*8);
  while(node) {
    const uint64_t key=Get<uint64_t>(node,8);auto* owner=Get<uint8_t*>(node,0x10);
    if(key==UINT64_MAX-1||(retained&&env.UsesListener(retained,key))) {
      previous=node;node=Get<uint8_t*>(node,0);
      while(!node&&++bucket<Get<uint32_t>(table,8)) {
        previous=nullptr;buckets=Get<uint8_t*>(table,0);
        node=Get<uint8_t*>(buckets,uint64_t(bucket)*8);
      }
      continue;
    }
    ReleaseUnregisteredAudioObject(owner,env);
    auto* following=Get<uint8_t*>(node,0);uint32_t nextBucket=bucket;
    auto* next=following;auto* nextPrevious=previous;
    if(!next) {
      const uint32_t currentCount=Get<uint32_t>(table,8);
      while(++nextBucket<currentCount) {
        nextPrevious=nullptr;buckets=Get<uint8_t*>(table,0);
        next=Get<uint8_t*>(buckets,uint64_t(nextBucket)*8);
        if(next)break;
      }
    }
    if(previous)Put(previous,0,following);
    else Put(Get<uint8_t*>(table,0),uint64_t(bucket)*8,following);
    env.FreeObjectNode(node);Put(table,0x10,Get<uint32_t>(table,0x10)-1u);
    bucket=nextBucket;node=next;previous=nextPrevious;
  }
}

uint8_t* RetainAudioObject(std::span<const uint8_t,0x38> registry,uint64_t object,AudioObjectRetainEnv& env) {
  auto* node=FindObjectNode(registry.data(),object);if(!node)return nullptr;
  auto* context=Get<uint8_t*>(node,0x10);const uint32_t before=Get<uint32_t>(context,0x60);
  if(before<=1&&Get<uint8_t>(context,0x64)!=0) {
    const uint32_t count=before+1;Put(context,0x60,count);
    if(count>1||Get<uint8_t>(context,0x64)==0)env.ReviveVoiceContext(context);
  } else Put(context,0x60,before+1);
  return Get<uint8_t*>(node,0x10);
}
uint32_t AddActiveAudioEmitter(ActiveAudioEmitterRegistry registry,std::span<const uint8_t,0x20> context,AudioObjectBucketEnv& env) {
  auto* emitter=Get<uint8_t*>(context.data(),8);if(!emitter)return 1;
  auto* record=registry.data();uint32_t count=Get<uint32_t>(record,8);bool grow=!count;
  if(count) {
    const auto numerator=simd::cvtsi64_ss(simd::setzero_ps(),int64_t(Get<uint32_t>(record,0x10)));
    const auto denominator=simd::cvtsi64_ss(simd::setzero_ps(),int64_t(count));
    const auto cmp=simd::comi_ss(simd::div_ss(numerator,denominator),simd::set_ss(.9f));grow=!cmp.cf&&!cmp.zf;
  }
  if(grow) {GrowActiveAudioEmitterRegistry(registry.first<0x10>(),count,env);count=Get<uint32_t>(record,8);}
  if(!count)return 1;
  const uint32_t hash=AudioEmitterPointerHash(emitter),index=hash%count;
  auto* first=Get<uint8_t*>(Get<uint8_t*>(record,0),uint64_t(index)*8);
  for(auto* current=first;current;current=Get<uint8_t*>(current,0x70))
    if(AudioEmitterPointerHash(current)==hash)return 1;
  Put(emitter,0x70,first);Put(Get<uint8_t*>(record,0),uint64_t(index)*8,emitter);
  Put(record,0x10,Get<uint32_t>(record,0x10)+1u);return 1;
}
void RetireActiveAudioEmitter(ActiveAudioEmitterRegistry registry,std::span<const uint8_t,0x20> context) {
  auto* emitter=Get<uint8_t*>(context.data(),8);if(!emitter)return;
  if(auto* component=Get<uint8_t*>(context.data(),0x18))Put(component,0x48,uint16_t(0));
  auto* record=registry.data();const uint32_t count=Get<uint32_t>(record,8);if(!count)return;
  const uint32_t hash=AudioEmitterPointerHash(emitter),index=hash%count;
  auto* bucket=Get<uint8_t*>(record,0)+uint64_t(index)*8;
  auto* current=Get<uint8_t*>(bucket,0);uint8_t* previous=nullptr;
  while(current&&AudioEmitterPointerHash(current)!=hash) {previous=current;current=Get<uint8_t*>(current,0x70);}
  if(!current)return;
  if(previous)Put(previous,0x70,Get<uint8_t*>(current,0x70));else Put(bucket,0,Get<uint8_t*>(current,0x70));
  Put(record,0x10,Get<uint32_t>(record,0x10)-1u);
}

float PositionRay(const AudioListener& listener, float emitterScaling, bool sameObject, AttenuationRay& ray) {
  const auto emitter = Position(ray);
  const auto delta = Delta(emitter.position, listener.position);
  const float length = Length(delta);
  float distance = length;
  if (listener.distanceProbe)
    distance = Length(Delta(emitter.position, listener.probePosition.value_or(listener.position)));
  if (length > 0) {
    ray.angle = ConeAngle(Neg(div_ss(Dot(delta, emitter.front), length)));
    ray.listenerAngle = ConeAngle(div_ss(Dot(delta, listener.front), length));
  } else ray.angle = ray.listenerAngle = 0;
  float scale = listener.scaling;
  if (!sameObject) scale = mul_ss(scale, emitterScaling);
  std::memcpy(ray.filters + 8, &scale, sizeof scale);  // ray +0x60
  return ray.distance = div_ss(distance, scale);
}

std::array<float, 2> ListenerAngles(const AudioListener& listener, const AttenuationRay& ray) {
  const auto delta = Delta(Position(ray).position, listener.position);
  const float distance = listener.distanceProbe ? Length(delta) : ray.distance;
  if (!(distance > 0)) return {0, 0};
  const float x = Dot(delta, listener.basis[0]);
  float y = Dot(delta, listener.basis[1]);
  const float z = Dot(delta, listener.basis[2]);
  float azimuth;
  if (Equal(z, 0)) {
    if (Equal(x, 0)) {
      if (Equal(y, 0)) return {0, 0};
      return {0, y > 0 ? F(0x3fc90fdb) : F(0xbfc90fdb)};
    }
    azimuth = x > 0 ? F(0x3fc90fdb) : F(0xbfc90fdb);
  } else {
    const float ratio = div_ss(x, z);
    if (Below(Abs(ratio), 1)) {
      azimuth = div_ss(ratio, add_ss(mul_ss(mul_ss(ratio, F(0x3e8f5c29)), ratio), 1));
      if (Below(z, 0)) azimuth = Below(x, 0) ? sub_ss(azimuth, F(0x40490fdb))
                                                          : add_ss(azimuth, F(0x40490fdb));
    } else {
      azimuth = sub_ss(F(0x3fc90fdb), div_ss(ratio, add_ss(mul_ss(ratio, ratio), F(0x3e8f5c29))));
      if (Below(x, 0)) azimuth = sub_ss(azimuth, F(0x40490fdb));
    }
  }
  y = div_ss(y, distance);
  y = Below(y, -1) ? -1 : Min(y, 1);
  float elevation = add_ss(AnglePolynomial(Abs(y)), F(0x3d06871e));
  if (Below(y, 0)) elevation = Neg(elevation);
  return {azimuth, elevation};
}

void PrepareRayFrames(const SpatialFrame& base, std::span<const AttenuationRay* const> rays,
                      bool transform, uint8_t type, const AudioListener& listener,
                      RayCurve* spread, RayCurve* focus, std::span<SpatialFrame> out) {
  if (out.size() != rays.size()) throw std::invalid_argument("spatial frame/ray count");
  if (!listener.spatialized) {
    for (auto& frame : out) frame = SpatialFrame{};
    return;
  }
  const auto dotXYZ = [](const auto& a, const auto& b) {
    return add_ss(add_ss(mul_ss(a[0], b[0]), mul_ss(a[1], b[1])), mul_ss(a[2], b[2]));
  };
  for (size_t i = 0; i < rays.size(); ++i) {
    const auto& ray = *rays[i];
    auto& frame = out[i];
    frame = base;
    std::array<std::array<float, 3>, 3> matrix{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    std::array<float, 3> delta{};
    if (type) {
      const SoundPosition emitter = Position(ray);
      if (type == 2) {
        const auto& f = emitter.front;
        const auto& u = emitter.up;
        const std::array<float, 3> right{
          sub_ss(mul_ss(f[2], u[1]), mul_ss(f[1], u[2])),
          sub_ss(mul_ss(f[0], u[2]), mul_ss(u[0], f[2])),
          sub_ss(mul_ss(u[0], f[1]), mul_ss(f[0], u[1]))};
        for (unsigned j = 0; j < 3; ++j) {
          matrix[0][j] = Dot(listener.basis[j], right);
          matrix[1][j] = dotXYZ(listener.basis[j], u);
          matrix[2][j] = dotXYZ(listener.basis[j], f);
        }
      }
      const auto displacement = Delta(emitter.position, listener.position);
      float scale;
      std::memcpy(&scale, ray.filters + 8, sizeof scale);
      const float inverseScale = div_ss(1, scale);
      for (unsigned j = 0; j < 3; ++j) delta[j] = mul_ss(Dot(displacement, listener.basis[j]), inverseScale);
      float raySpread, rayFocus, spreadLimit;
      std::memcpy(&raySpread, ray.filters, sizeof raySpread);          // ray+58
      std::memcpy(&spreadLimit, ray.filters + 4, sizeof spreadLimit);  // ray+5c
      std::memcpy(&rayFocus, ray.reserved, sizeof rayFocus);           // ray+70
      if (spread || focus) {
        const float x2 = mul_ss(delta[0], delta[0]), y2 = mul_ss(delta[1], delta[1]);
        // Native focus-only path adds X,Y; the spread path adds Y,X (NaN operand order matters).
        const float distance = simd::sqrt_ss(add_ss(spread ? add_ss(y2, x2) : add_ss(x2, y2),
                                                   mul_ss(delta[2], delta[2])));
        if (spread) raySpread = spread->Eval(distance);
        if (focus) rayFocus = focus->Eval(distance);
      }
      constexpr float percent = F(0x3c23d70a);  // 0x5301270
      frame.spread = mul_ss(mul_ss(Min(spreadLimit, raySpread), frame.spread), percent);
      frame.focus = mul_ss(mul_ss(rayFocus, frame.focus), percent);
      uint32_t mask;
      std::memcpy(&mask, ray.reserved + 8, sizeof mask);  // ray+78
      frame.channelMask &= mask;
    }
    if (transform) {
      const auto front = frame.front, up = frame.up, pos = frame.position;
      for (unsigned j = 0; j < 3; ++j) {
        frame.front[j] = add_ss(add_ss(mul_ss(front[0], matrix[0][j]), mul_ss(matrix[1][j], front[1])),
                                mul_ss(matrix[2][j], front[2]));
        frame.up[j] = add_ss(add_ss(mul_ss(up[0], matrix[0][j]), mul_ss(matrix[1][j], up[1])),
                             mul_ss(up[2], matrix[2][j]));
      }
      frame.position[0] = add_ss(add_ss(mul_ss(matrix[2][0], pos[2]), mul_ss(matrix[0][0], pos[0])),
                                  add_ss(mul_ss(matrix[1][0], pos[1]), delta[0]));
      frame.position[1] = add_ss(add_ss(mul_ss(matrix[2][1], pos[2]), mul_ss(matrix[0][1], pos[0])),
                                  add_ss(mul_ss(matrix[1][1], pos[1]), delta[1]));
      frame.position[2] = add_ss(add_ss(mul_ss(matrix[0][2], pos[0]), mul_ss(matrix[1][2], pos[1])),
                                  add_ss(mul_ss(matrix[2][2], pos[2]), delta[2]));
    } else {
      frame.front = matrix[2];
      frame.up = matrix[1];
      frame.position = delta;
    }
    std::memcpy(&frame.minimum, ray.filters + 12, sizeof frame.minimum);  // ray+64
  }
}

RaySelection SelectListenerRays(std::span<const AttenuationRay> rays, uint64_t listener,
                               uint32_t route, float referenceGain, float minimumGain) {
  RaySelection out;
  const float normalizer = referenceGain > minimumGain ? div_ss(1, referenceGain) : 1;
  for (const AttenuationRay& ray : rays) {
    uint64_t key;
    float value;
    std::memcpy(&key, reinterpret_cast<const uint8_t*>(&ray) + 0x80, sizeof key);
    if (key != listener) continue;
    std::memcpy(&value, reinterpret_cast<const uint8_t*>(&ray) + 0x64, sizeof value);
    if (!Below(value, 0) && (out.minimumIndex == UINT32_MAX || Below(value, out.minimum))) {
      out.minimum = value;
      out.minimumIndex = uint32_t(out.rays.size());
    }
    const float gain = route == 0 ? ray.dry : route == 1 ? ray.gameAux : route == 2 ? ray.userAux : 1;
    out.rays.push_back({&ray, mul_ss(gain, normalizer)});
  }
  return out;
}

void NormalizeRaySpread(float spread, float focus, std::span<RayMix> rays) {
  // Native0x8c1b1a4..1c0 polynomials, percentages clamped with COMISS/MINSS semantics.
  const auto clamp = [](float x) { return Below(x, 0) ? 0 : Min(x, 100); };
  const auto spreadGain = [&](float x) {
    x = clamp(x);
    float p = sub_ss(mul_ss(x, F(0x3579b7d2)), F(0x3937fd25));
    p = sub_ss(mul_ss(p, x), F(0x3a96f69f));
    return add_ss(mul_ss(p, x), F(0x3f7bfb6d));
  };
  const auto focusGain = [&](float x) {
    x = clamp(x);
    const float p = sub_ss(F(0x3b4f9bd8), mul_ss(mul_ss(x, F(0x2f110a24)), x));
    return Min(add_ss(mul_ss(p, x), F(0x3f7b749a)), 1);
  };
  const float invSpread = div_ss(1, spreadGain(spread));
  const float invFocus = div_ss(1, focusGain(focus));
  for (RayMix& mix : rays) {
    float raySpread, rayFocus;
    std::memcpy(&raySpread, mix.ray->tail, sizeof raySpread);
    std::memcpy(&rayFocus, mix.ray->tail + 4, sizeof rayFocus);
    const float gain = mul_ss(mul_ss(spreadGain(raySpread), invSpread), mix.gain);
    mix.gain = mul_ss(mul_ss(focusGain(rayFocus), invFocus), gain);
  }
}

void PositionParameters(uint64_t object, uint16_t mask, const AudioListener& listener,
                        const AttenuationRay& ray, float speed, float extra, BuiltinParameterEnv& env) {
  constexpr float degrees = F(0x42652ee0);  // 0x530c2a0
  if (mask & 1) env.Set(object, 1, ray.distance);
  if (mask & 8) env.Set(object, 4, mul_ss(ray.angle, degrees));
  if (mask & 64) env.Set(object, 7, mul_ss(ray.listenerAngle, degrees));
  if (mask & 6) {
    const auto angles = ListenerAngles(listener, ray);
    if (mask & 2) env.Set(object, 2, mul_ss(angles[0], degrees));
    if (mask & 4) env.Set(object, 3, mul_ss(angles[1], degrees));
  }
  if (mask & 16) env.Set(object, 5, ray.obstruction);
  if (mask & 32) env.Set(object, 6, ray.occlusion);
  if (mask & 128) env.Set(object, 8, speed);
  if (mask & 256) env.Set(object, 9, extra);
}
}  // namespace msm2::wwise
