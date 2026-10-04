// Entire native ray bytes, spherical angles and ordered built-in subscriptions vs 4db82a0/4dba790/4df7d60.
#include <algorithm>
#include <array>
#include <bit>
#include <cfenv>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <random>
#include <vector>

#include "msm2/wwise_position.h"
#include "oracle.h"
#include "tse/simd.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
namespace {
template<class T> void Put(void* p, size_t at, T value) {
  std::memcpy(static_cast<uint8_t*>(p) + at, &value, sizeof value);
}
template<class T> T Get(const void* p, size_t at) {
  T out; std::memcpy(&out, static_cast<const uint8_t*>(p) + at, sizeof out); return out;
}
struct Query {
  uint64_t object;
  uint32_t id, bits;
  bool operator==(const Query&) const = default;
};
struct Env : BuiltinParameterEnv {
  std::vector<Query> calls;
  void Set(uint64_t object, uint32_t id, float value) override {
    calls.push_back({object, id, std::bit_cast<uint32_t>(value)});
  }
} nativeEnv;
MSABI void SetBuiltin(void*, uint32_t id, const void* key, float value) {
  // Native initialized key fields; padding/high bits of sentinel slots remain unspecified.
  if (Get<uint32_t>(key, 8) || Get<uint32_t>(key, 16) || Get<uint64_t>(key, 40) ||
      Get<uint8_t>(key, 24) != 255 || Get<uint8_t>(key, 32) != 255) std::abort();
  nativeEnv.Set(Get<uint64_t>(key, 0), id, value);
}

struct PositionHeap {
  alignas(16) uint8_t registry[0x40], owners[3][0x80], emitters[3][0x80], listeners[3][0xa0];
  uint8_t nodes[6][0x20]; uint8_t* buckets[7];
  alignas(16) uint8_t input[0x480], storage[3][0x480];
} positionHeap;
uint64_t Hash(const void* bytes, size_t size) {
  uint64_t hash = 1469598103934665603ull;
  for (size_t i=0;i<size;++i) hash=(hash ^ static_cast<const uint8_t*>(bytes)[i])*1099511628211ull;
  return hash;
}
struct PositionCall {
  uint32_t kind; uint64_t argument, state;
  bool operator==(const PositionCall&) const = default;
};
bool componentAcquisition=false;
bool checkedPositionConstruction=false;
std::array<std::array<uint8_t,12>,2> acquirePositionOriginal;
std::array<std::array<uint8_t,12>,2> constructPositionOriginal;
std::array<uint8_t,12> listenerDestroyOriginal;
std::array<uint8_t,12> emitterDestroyOriginal;
std::array<std::optional<AudioPositionComponentClass>,2> positionClasses;
std::vector<PositionCall>* positionTrace=nullptr;
bool positionLifetime=false;
void FreePositionLifetimeResource(uint32_t pool,uint8_t* resource);
bool objectRegistryFixture=false;
uint8_t* AllocateObjectResource(uint32_t pool,uint64_t bytes);
void FreeObjectResource(uint32_t pool,uint8_t* resource);
bool objectLifetimeFixture=false;
void FreeObjectLifetimeResource(uint32_t pool,uint8_t* resource);
std::array<uint8_t,12> objectDestroyOriginal;
std::array<uint8_t,12> retireVoiceOriginal;
void DestroyRegisteredObject(uint8_t* object);
bool objectRemovalFixture=false;
void FreeObjectRemovalResource(uint32_t pool,uint8_t* resource);
bool activeEmitterFixture=false;
uint8_t* AllocateActiveEmitterBuckets(uint64_t bytes);
void FreeActiveEmitterBuckets(uint32_t pool,uint8_t* resource);
uint32_t FixtureEmitterHash(const uint8_t* component);
bool dirtyKeysFixture=false;
void FreePositionDirtyKeys(uint32_t pool,uint8_t* resource);
std::array<uint8_t,12> emitterRefreshOriginal,listenerRefreshOriginal;
bool emitterAllocationFixture=false;
void FreeEmitterAllocationResource(uint32_t pool,uint8_t* resource);
MSABI void DestroyPositionComponent(uint8_t* component,uint32_t flags);
MSABI uint32_t InitializePositionComponent(uint8_t* component,uint64_t object);
uint32_t InitializeCheckedPositionComponent(uint8_t* component,bool listener);
const std::array<uint64_t,2> positionComponentVtable{
  reinterpret_cast<uint64_t>(&DestroyPositionComponent),reinterpret_cast<uint64_t>(&InitializePositionComponent)};
struct ComponentEnv : AudioPositionComponentEnv {
  std::vector<PositionCall> calls;
  uint32_t mutation=0,status=1,index=0;
  bool failAllocation=false,failConstruction=false,listener=false;
  uint8_t* owner=nullptr;
  size_t allocations=0,constructions=0,initializations=0,destructions=0,frees=0;
  void Log(uint32_t kind,uint64_t argument) {
    const PositionCall call{kind,argument,Hash(&positionHeap,sizeof positionHeap)};
    calls.push_back(call);if(positionTrace)positionTrace->push_back(call);
  }
  uint8_t* AllocateComponent(uint64_t bytes) override {
    ++allocations;Log(7,bytes);
    if(bytes!=0x80&&bytes!=0xa0)std::abort();
    listener=bytes==0xa0;
    if(mutation&1)Put(owner,0x58,Get<uint64_t>(owner,0x58)+1);
    return failAllocation?nullptr:listener?positionHeap.listeners[index]:positionHeap.emitters[index];
  }
  uint8_t* ConstructComponent(uint8_t* allocation,bool isListener) override {
    if(checkedPositionConstruction) {
      const auto context=*positionClasses[isListener?1:0];
      return isListener?ConstructListenerComponent(std::span<uint8_t,0xa0>(allocation,0xa0),context)
                       :ConstructEmitterComponent(std::span<uint8_t,0x80>(allocation,0x80),context);
    }
    ++constructions;Log(isListener?9:8,reinterpret_cast<uint64_t>(allocation));
    if(listener!=isListener)std::abort();
    if(mutation&2)Put(owner,0x58,Get<uint64_t>(owner,0x58)^0x100000000ull);
    if(failConstruction)return nullptr;
    Put(allocation,0,positionComponentVtable.data());Put(allocation,8,static_cast<uint8_t*>(nullptr));
    if(!listener) {
      Put(allocation,0x20,positionHeap.storage[index]);Put(allocation,0x38,uint16_t(0));
      Put(allocation,0x68,1u);
    }
    return allocation;
  }
  uint32_t InitializeComponent(uint8_t* component,uint64_t object) override {
    if(checkedPositionConstruction)return InitializeCheckedPositionComponent(component,listener);
    ++initializations;Log(10,object);
    if(Get<uint8_t*>(component,8)!=owner)std::abort();
    if(mutation&4)Put(owner,listener?0x20:8,listener?positionHeap.listeners[(index+1)%3]:positionHeap.emitters[(index+1)%3]);
    if(mutation&8)component[0x3a]^=0x20;
    return status;
  }
  void DestroyComponent(uint8_t* component) override {
    ++destructions;Log(11,reinterpret_cast<uint64_t>(component));
    if(mutation&16)Put(component,8,static_cast<uint8_t*>(nullptr));
  }
  void FreeComponent(uint8_t* component) override {
    ++frees;Log(12,reinterpret_cast<uint64_t>(component));
    if(mutation&32)Put(owner,listener?0x20:8,component);
  }
} componentEnv;
MSABI void DestroyPositionComponent(uint8_t* component,uint32_t flags) {
  if(flags)std::abort();componentEnv.DestroyComponent(component);
}
MSABI uint32_t InitializePositionComponent(uint8_t* component,uint64_t object) {
  return componentEnv.InitializeComponent(component,object);
}
struct PositionEnv : AudioObjectPositionEnv {
  std::vector<PositionCall> calls;
  uint32_t mutation=0, allocation=0;
  bool fail=false;
  uint8_t* emitter=nullptr;
  size_t allocs=0, frees=0, emitterRefresh=0, listenerRefresh=0, acquireEmitter=0, acquireListener=0;
  void Log(uint32_t kind,uint64_t argument) {
    const PositionCall call{kind,argument,Hash(&positionHeap,sizeof positionHeap)};
    calls.push_back(call);if(positionTrace)positionTrace->push_back(call);
  }
  uint8_t* AcquireEmitter(uint8_t* owner) override {
    if(componentAcquisition) {
      componentEnv.owner=owner;
      return AcquireEmitterComponent(std::span<uint8_t,0x60>(owner,0x60),componentEnv);
    }
    ++acquireEmitter; Log(1,reinterpret_cast<uint64_t>(owner));
    const size_t index=(owner-positionHeap.owners[0])/0x80;
    if(mutation&1) Put(positionHeap.nodes[1],0x10,positionHeap.owners[(index+1)%3]);
    if(mutation&2) return nullptr;
    Put(owner,8,positionHeap.emitters[index]);
    return positionHeap.emitters[index];
  }
  uint8_t* AcquireListener(uint8_t* owner) override {
    if(componentAcquisition) {
      componentEnv.owner=owner;
      return AcquireListenerComponent(std::span<uint8_t,0x60>(owner,0x60),componentEnv);
    }
    ++acquireListener; Log(2,reinterpret_cast<uint64_t>(owner));
    const size_t index=(owner-positionHeap.owners[0])/0x80;
    if(mutation&4) return nullptr;
    Put(owner,0x20,positionHeap.listeners[index]);
    return positionHeap.listeners[index];
  }
  uint8_t* AllocatePositions(uint64_t bytes) override {
    ++allocs; Log(3,bytes);
    if(bytes>sizeof positionHeap.storage[0]) std::abort();
    if(mutation&8) emitter[0x3a]^=0x80;
    return fail?nullptr:positionHeap.storage[allocation%3];
  }
  void FreePositions(uint8_t* positions) override {
    ++frees; Log(4,reinterpret_cast<uint64_t>(positions));
    if(mutation&16) Put(emitter,0x68,Get<uint32_t>(emitter,0x68)^1u);
  }
  void RefreshEmitter(uint8_t* subscriptions) override {
    ++emitterRefresh; Log(5,reinterpret_cast<uint64_t>(subscriptions));
    auto* component=subscriptions-0x50;
    if(mutation&32) Put(component,0x7c,Get<uint32_t>(component,0x7c)^0x80000003u);
    if(mutation&64) Put(positionHeap.nodes[1],0x10,positionHeap.owners[2]);
    if(componentAcquisition)componentEnv.owner=Get<uint8_t*>(positionHeap.nodes[1],0x10);
  }
  void RefreshListener(uint64_t object) override {
    ++listenerRefresh; Log(6,object);
    if(mutation&128) positionHeap.registry[0x31]^=0x80;
  }
} positionEnv;
uint32_t InitializeCheckedPositionComponent(uint8_t* component,bool listener) {
  return listener?InitializeListenerComponent(std::span<uint8_t,0xa0>(component,0xa0),positionEnv):1;
}
MSABI uint8_t* AcquireEmitter(uint8_t* owner) {return positionEnv.AcquireEmitter(owner);}
MSABI uint8_t* AcquireListener(uint8_t* owner) {return positionEnv.AcquireListener(owner);}
MSABI uint8_t* AllocatePositions(uint32_t pool,uint64_t bytes) {
  if(objectRegistryFixture&&((pool==4&&bytes==0x78)||(pool==0&&bytes==0x18)))return AllocateObjectResource(pool,bytes);
  if(pool==4&&componentAcquisition)return componentEnv.AllocateComponent(bytes);
  if(pool!=5) std::abort(); return positionEnv.AllocatePositions(bytes);
}
MSABI void FreePositions(uint32_t pool,uint8_t* positions) {
  if(dirtyKeysFixture&&pool==4) {FreePositionDirtyKeys(pool,positions);return;}
  if(emitterAllocationFixture) {FreeEmitterAllocationResource(pool,positions);return;}
  if(activeEmitterFixture) {FreeActiveEmitterBuckets(pool,positions);return;}
  if(objectRemovalFixture) {FreeObjectRemovalResource(pool,positions);return;}
  if(objectLifetimeFixture) {FreeObjectLifetimeResource(pool,positions);return;}
  if(objectRegistryFixture) {FreeObjectResource(pool,positions);return;}
  if(positionLifetime) {FreePositionLifetimeResource(pool,positions);return;}
  if(pool==4&&componentAcquisition) {componentEnv.FreeComponent(positions);return;}
  if(pool!=5) std::abort(); positionEnv.FreePositions(positions);
}
MSABI void RefreshEmitter(void* manager,uint8_t* subscriptions) {
  if(manager!=reinterpret_cast<void*>(ts::Oracle::get().exe.base+0xc2ea560)) std::abort();
  positionEnv.RefreshEmitter(subscriptions);
}
MSABI void RefreshListener(void* manager,uint64_t object,void*) {
  if(manager!=reinterpret_cast<void*>(ts::Oracle::get().exe.base+0xc2ea560)) std::abort();
  positionEnv.RefreshListener(object);
}
std::pair<size_t,size_t> ObjectPositions(ts::Oracle& o) {
  o.exe.set_import("vcruntime140.dll!memset",o.crt<const void*>("memset"));
  const auto emitter=o.fn<MSABI void(*)(void*,const void*,uint32_t,uint8_t)>(0x4df0f30);
  const auto listener=o.fn<MSABI uint32_t(*)(void*,const SoundPosition*)>(0x4dbbb40);
  const auto object=o.fn<MSABI uint32_t(*)(void*,uint64_t,const void*,uint32_t,uint8_t,uint8_t)>(0x4ddc440);
  std::memcpy(acquirePositionOriginal[0].data(),reinterpret_cast<void*>(o.exe.base+0x4dda470),12);
  std::memcpy(acquirePositionOriginal[1].data(),reinterpret_cast<void*>(o.exe.base+0x4dda510),12);
  o.exe.patch_jump(0x4dda470,reinterpret_cast<void*>(&AcquireEmitter));
  o.exe.patch_jump(0x4dda510,reinterpret_cast<void*>(&AcquireListener));
  o.exe.patch_jump(0x4cec980,reinterpret_cast<void*>(&AllocatePositions));
  o.exe.patch_jump(0x4cec920,reinterpret_cast<void*>(&FreePositions));
  std::memcpy(emitterRefreshOriginal.data(),reinterpret_cast<void*>(o.exe.base+0x4defb10),12);
  std::memcpy(listenerRefreshOriginal.data(),reinterpret_cast<void*>(o.exe.base+0x4d869d0),12);
  o.exe.patch_jump(0x4defb10,reinterpret_cast<void*>(&RefreshEmitter));
  o.exe.patch_jump(0x4d869d0,reinterpret_cast<void*>(&RefreshListener));
  std::mt19937_64 rng(0xddc440);
  size_t checks=0,bad=0,aliases=0,found=0,missing=0;
  size_t allocs=0,frees=0,er=0,lr=0,ae=0,al=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks; if(!equal&&bad++<12) std::printf("position-update case%u %s differs\n",n,label);
  };
  constexpr int rounding[]{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
  for(unsigned n=0;n<120000;++n) {
    simd::setcsr(0x1f80 | ((n&4)?0x8040:0));
    std::fesetround(rounding[n&3]);
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);
    for(size_t j=0;j<sizeof positionHeap;++j) raw[j]=uint8_t(rng());
    for(auto& bucket:positionHeap.buckets) bucket=nullptr;
    const uint64_t key=rng();
    const uint32_t bucketCount=n%13?7:0;
    Put(positionHeap.registry,0x28,positionHeap.buckets);
    Put(positionHeap.registry,0x30,bucketCount);
    for(unsigned i=0;i<3;++i) {
      Put(positionHeap.owners[i],8,(n&8)?positionHeap.emitters[i]:nullptr);
      Put(positionHeap.owners[i],0x20,(n&16)?positionHeap.listeners[i]:nullptr);
      Put(positionHeap.owners[i],0x58,key+i);
      Put(positionHeap.emitters[i],8,positionHeap.owners[i]);
      Put(positionHeap.listeners[i],8,positionHeap.owners[i]);
      Put(positionHeap.emitters[i],0x20,positionHeap.storage[i]);
      Put(positionHeap.emitters[i],0x38,uint16_t(rng()%10));
      Put(positionHeap.emitters[i],0x68,uint32_t(n%3));
      Put(positionHeap.nodes[i],0,static_cast<uint8_t*>(nullptr));
      Put(positionHeap.nodes[i],8,key+i);
      Put(positionHeap.nodes[i],0x10,positionHeap.owners[i]);
    }
    // Real collision chain, full64-bit key comparison and zero-count/missing gates.
    Put(positionHeap.nodes[0],8,key^0x100000000ull);
    Put(positionHeap.nodes[0],0,positionHeap.nodes[1]);
    Put(positionHeap.nodes[1],8,n%11?key:key^0x200000000ull);
    Put(positionHeap.nodes[1],0,positionHeap.nodes[2]);
    positionHeap.buckets[uint32_t(key)%7]=positionHeap.nodes[0];
    const uint32_t count=uint32_t(rng()%10);
    const uint8_t type=uint8_t(rng()),flags=uint8_t(rng());
    const uint32_t route=n%3;
    auto* component=positionHeap.emitters[route==2?1:0];
    auto* positions=positionHeap.input;
    // Same-storage/moved storage emitter overlap; listener source overlaps raw transform/basis.
    if(n%5==0) {positions=positionHeap.storage[1]+(n%2?4:0);++aliases;}
    if(route==1&&n%5<3) {positions=positionHeap.listeners[0]+(n%3)*0x18; ++aliases;}
    const auto before=positionHeap;
    positionEnv.calls.clear();positionEnv.mutation=uint32_t(rng())&255;
    positionEnv.fail=n%7==0;positionEnv.allocation=uint32_t(rng()%3);positionEnv.emitter=component;
    positionEnv.allocs=positionEnv.frees=positionEnv.emitterRefresh=positionEnv.listenerRefresh=0;
    positionEnv.acquireEmitter=positionEnv.acquireListener=0;
    uint32_t want=0,got=0;
    if(route==0) emitter(component,positions,count,type);
    else if(route==1) want=listener(positionHeap.listeners[0],reinterpret_cast<const SoundPosition*>(positions));
    else want=object(positionHeap.registry,key,positions,count,type,flags);
    const auto expected=positionHeap; const auto calls=positionEnv.calls;
    allocs+=positionEnv.allocs;frees+=positionEnv.frees;er+=positionEnv.emitterRefresh;lr+=positionEnv.listenerRefresh;
    ae+=positionEnv.acquireEmitter;al+=positionEnv.acquireListener;
    if(route==2) {if(want==1) ++found;else ++missing;}
    positionHeap=before;positionEnv.calls.clear();
    if(route==0) UpdateEmitterPositions(std::span<uint8_t,0x80>(component,0x80),positions,count,type,positionEnv);
    else if(route==1) got=UpdateListenerPosition(std::span<uint8_t,0xa0>(positionHeap.listeners[0],0xa0),
                                               reinterpret_cast<const SoundPosition*>(positions),positionEnv);
    else got=UpdateAudioObjectPositions(std::span<uint8_t,0x38>(positionHeap.registry,0x38),key,positions,count,type,flags,positionEnv);
    check(want==got,n,"status");check(std::memcmp(&positionHeap,&expected,sizeof expected)==0,n,"whole heap");
    check(positionEnv.calls==calls,n,"required services/order");
  }
  check(allocs&&frees&&er&&lr&&ae&&al&&aliases&&found&&missing,120000,"coverage");
  std::printf("position-update:120000 retained emitter/listener/registry calls/%zu allocs/%zu frees/%zu emitterrefresh/%zu listenerrefresh/%zu emitteracquire/%zu listeneracquire/%zu aliases/%zu found/%zu missing/%zu added checks/%zu mismatches\n",
              allocs,frees,er,lr,ae,al,aliases,found,missing,checks,bad);
  std::fesetround(FE_TONEAREST);
  return {checks,bad};
}
MSABI uint8_t* ConstructEmitter(uint8_t* allocation) {return componentEnv.ConstructComponent(allocation,false);}
MSABI uint8_t* ConstructListener(uint8_t* allocation) {return componentEnv.ConstructComponent(allocation,true);}
std::pair<size_t,size_t> PositionComponents(ts::Oracle& o,bool actualConstruction=false) {
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4dda470),acquirePositionOriginal[0].data(),12);
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4dda510),acquirePositionOriginal[1].data(),12);
  if(!actualConstruction) {
    std::memcpy(constructPositionOriginal[0].data(),reinterpret_cast<void*>(o.exe.base+0x4defcb0),12);
    std::memcpy(constructPositionOriginal[1].data(),reinterpret_cast<void*>(o.exe.base+0x4db7240),12);
    o.exe.patch_jump(0x4defcb0,reinterpret_cast<void*>(&ConstructEmitter));
    o.exe.patch_jump(0x4db7240,reinterpret_cast<void*>(&ConstructListener));
  } else {
    std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4defcb0),constructPositionOriginal[0].data(),12);
    std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4db7240),constructPositionOriginal[1].data(),12);
    std::memcpy(emitterDestroyOriginal.data(),reinterpret_cast<void*>(o.exe.base+0x4df03c0),12);
    o.exe.patch_jump(0x4df03c0,reinterpret_cast<void*>(&DestroyPositionComponent));
    std::memcpy(listenerDestroyOriginal.data(),reinterpret_cast<void*>(o.exe.base+0x4db7710),12);
    o.exe.patch_jump(0x4db7710,reinterpret_cast<void*>(&DestroyPositionComponent));
    for(unsigned i=0;i<2;++i) {
      auto* list=reinterpret_cast<uint8_t*>(o.exe.base+(i?0xc2e8d30:0xc2e8d78));
      positionClasses[i]=AudioPositionComponentClass{std::span<uint8_t,0x18>(list,0x18),
          reinterpret_cast<void*>(o.exe.base+(i?0x8c1b160:0x8c1ef90)),
          reinterpret_cast<void*>(o.exe.base+(i?0x8c1b170:0x8c1efa0))};
    }
  }
  checkedPositionConstruction=actualConstruction;
  const auto emitter=o.fn<MSABI uint8_t*(*)(void*)>(0x4dda470);
  const auto listener=o.fn<MSABI uint8_t*(*)(void*)>(0x4dda510);
  const auto object=o.fn<MSABI uint32_t(*)(void*,uint64_t,const void*,uint32_t,uint8_t,uint8_t)>(0x4ddc440);
  const auto constructEmitter=o.fn<MSABI uint8_t*(*)(void*)>(0x4defcb0);
  const auto constructListener=o.fn<MSABI uint8_t*(*)(void*)>(0x4db7240);
  componentAcquisition=true;
  std::mt19937_64 rng(0xdda470);
  size_t checks=0,bad=0,cached=0,created=0,failed=0,allocs=0,ctors=0,inits=0,destroy=0,frees=0;
  size_t classRegistrations=0,emptyLists=0,wraps=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("position-component case%u %s differs\n",n,label);
  };
  std::vector<PositionCall> trace;
  for(unsigned n=0;n<60000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);
    for(size_t j=0;j<sizeof positionHeap;++j)raw[j]=uint8_t(rng());
    const uint64_t key=rng();
    for(auto& bucket:positionHeap.buckets)bucket=nullptr;
    Put(positionHeap.registry,0x28,positionHeap.buckets);Put(positionHeap.registry,0x30,7u);
    for(unsigned i=0;i<3;++i) {
      Put(positionHeap.owners[i],8,(n&8)&&i!=2?positionHeap.emitters[i]:nullptr);
      Put(positionHeap.owners[i],0x20,(n&16)&&i!=2?positionHeap.listeners[i]:nullptr);
      Put(positionHeap.owners[i],0x58,key+i);
      Put(positionHeap.emitters[i],8,positionHeap.owners[i]);Put(positionHeap.listeners[i],8,positionHeap.owners[i]);
      Put(positionHeap.emitters[i],0x20,positionHeap.storage[i]);Put(positionHeap.emitters[i],0x38,uint16_t(rng()%10));
      Put(positionHeap.emitters[i],0x68,uint32_t(n%3));
      Put(positionHeap.nodes[i],0,static_cast<uint8_t*>(nullptr));Put(positionHeap.nodes[i],8,key+i);
      Put(positionHeap.nodes[i],0x10,positionHeap.owners[i]);
    }
    Put(positionHeap.nodes[0],8,key^0x100000000ull);Put(positionHeap.nodes[0],0,positionHeap.nodes[1]);
    Put(positionHeap.nodes[1],8,key);positionHeap.buckets[uint32_t(key)%7]=positionHeap.nodes[0];
    std::array<std::array<uint8_t,0x18>,2> beforeClasses{};
    if(actualConstruction)for(unsigned i=0;i<2;++i) {
      auto* list=positionClasses[i]->list.data();
      for(size_t j=0;j<0x18;++j)list[j]=uint8_t(rng());
      Put(list,0,n%7?2u:UINT32_MAX);
      Put(list,8,n&1?positionHeap.nodes[4+i]:nullptr);
      Put(list,0x10,n&1?positionHeap.nodes[4+i]:nullptr);
      Put(positionHeap.nodes[4+i],0x10,static_cast<uint8_t*>(nullptr));
      std::memcpy(beforeClasses[i].data(),list,0x18);
    }
    const uint32_t route=n%(actualConstruction?5:3),count=uint32_t(rng()%10);const uint8_t type=uint8_t(rng());
    auto* owner=positionHeap.owners[route==2?1:0];
    const auto before=positionHeap;
    componentEnv.owner=owner;componentEnv.index=2;componentEnv.mutation=uint32_t(rng())&63;
    componentEnv.failAllocation=n%7==0;componentEnv.failConstruction=n%11==0;
    componentEnv.status=n%5?1:n%2?52:2;
    componentEnv.allocations=componentEnv.constructions=componentEnv.initializations=componentEnv.destructions=componentEnv.frees=0;
    positionEnv.emitter=positionHeap.emitters[2];positionEnv.mutation=uint32_t(rng())&255;
    positionEnv.fail=n%13==0;positionEnv.allocation=2;positionEnv.calls.clear();
    componentEnv.calls.clear();trace.clear();positionTrace=&trace;
    uint8_t *want=nullptr,*got=nullptr;uint32_t wantStatus=0,gotStatus=0;
    if(route==0)want=emitter(owner);
    else if(route==1)want=listener(owner);
    else if(route==2)wantStatus=object(positionHeap.registry,key,positionHeap.input,count,type,7);
    else if(route==3)want=constructEmitter(positionHeap.emitters[2]);
    else want=constructListener(positionHeap.listeners[2]);
    std::array<std::array<uint8_t,0x18>,2> expectedClasses{};
    if(actualConstruction)for(unsigned i=0;i<2;++i) {
      auto* list=positionClasses[i]->list.data();
      std::memcpy(expectedClasses[i].data(),list,0x18);
      const uint32_t delta=Get<uint32_t>(list,0)-Get<uint32_t>(beforeClasses[i].data(),0);
      classRegistrations+=delta;
      if(delta&&!Get<uint8_t*>(beforeClasses[i].data(),0x10))++emptyLists;
      if(delta&&Get<uint32_t>(beforeClasses[i].data(),0)==UINT32_MAX)++wraps;
    }
    const auto expected=positionHeap;const auto expectedTrace=trace;
    const auto expectedComponents=componentEnv.calls;const auto expectedPositions=positionEnv.calls;
    allocs+=componentEnv.allocations;ctors+=componentEnv.constructions;inits+=componentEnv.initializations;
    destroy+=componentEnv.destructions;frees+=componentEnv.frees;
    if(route<2) {if(!want)++failed;else if(!componentEnv.allocations)++cached;else ++created;}
    positionHeap=before;componentEnv.owner=owner;componentEnv.calls.clear();positionEnv.calls.clear();trace.clear();
    if(actualConstruction)for(unsigned i=0;i<2;++i)std::memcpy(positionClasses[i]->list.data(),beforeClasses[i].data(),0x18);
    if(route==0)got=AcquireEmitterComponent(std::span<uint8_t,0x60>(owner,0x60),componentEnv);
    else if(route==1)got=AcquireListenerComponent(std::span<uint8_t,0x60>(owner,0x60),componentEnv);
    else if(route==2)gotStatus=UpdateAudioObjectPositions(std::span<uint8_t,0x38>(positionHeap.registry,0x38),key,positionHeap.input,count,type,7,positionEnv);
    else if(route==3)got=ConstructEmitterComponent(std::span<uint8_t,0x80>(positionHeap.emitters[2],0x80),*positionClasses[0]);
    else got=ConstructListenerComponent(std::span<uint8_t,0xa0>(positionHeap.listeners[2],0xa0),*positionClasses[1]);
    check(want==got&&wantStatus==gotStatus,n,"result");
    check(std::memcmp(&positionHeap,&expected,sizeof expected)==0,n,"whole heap");
    check(trace==expectedTrace&&componentEnv.calls==expectedComponents&&positionEnv.calls==expectedPositions,n,"required services/order");
    if(actualConstruction)check(std::memcmp(positionClasses[0]->list.data(),expectedClasses[0].data(),0x18)==0&&
                                 std::memcmp(positionClasses[1]->list.data(),expectedClasses[1].data(),0x18)==0,n,"actual class roots");
  }
  positionTrace=nullptr;componentAcquisition=false;checkedPositionConstruction=false;
  check(cached&&created&&failed&&allocs&&destroy==frees&&
        (actualConstruction||(ctors&&inits&&destroy)),60000,"coverage");
  if(actualConstruction)check(classRegistrations&&emptyLists&&wraps,60000,"class registration coverage");
  std::printf("%s:60000 retained lazy-acquire/actual registry parents/%zu cached/%zu created/%zu failed/%zu allocations/%zu controlledconstructors/%zu initializers/%zu destroy-free/%zu added checks/%zu mismatches\n",
              actualConstruction?"position-actual-constructor":"position-component",
              cached,created,failed,allocs,ctors,inits,destroy,checks,bad);
  if(actualConstruction)std::printf("position-actual-constructor:%zu registrations/%zu emptyheads/%zu counterwraps\n",classRegistrations,emptyLists,wraps);
  return {checks,bad};
}
struct PositionLifetimeEnv : AudioPositionLifetimeEnv {
  std::vector<PositionCall> calls;
  uint8_t* component=nullptr;uint32_t mutation=0;
  size_t pool0=0,pool4=0,pool5=0,removed=0,retired=0,destroyed=0,refreshed=0,deleted=0;
  void Log(uint32_t kind,uint64_t argument) {calls.push_back({kind,argument,Hash(&positionHeap,sizeof positionHeap)});}
  void FreePositionResource(uint32_t pool,uint8_t* resource) override {
    if(pool!=0&&pool!=4&&pool!=5)std::abort();
    Log(20+pool,reinterpret_cast<uint64_t>(resource));
    if(pool==0)++pool0;else if(pool==4)++pool4;else ++pool5;
    if(pool==5&&(mutation&1)&&Get<uint8_t*>(component,0x28))Put(component,0x30,2u);
    if(pool==0&&(mutation&2)&&resource==positionHeap.storage[1])Put(component,0x30,2u);
  }
  void RemoveDistanceProbe(uint8_t* owner,uint64_t listener) override {
    Log(30,reinterpret_cast<uint64_t>(owner)^listener);++removed;
    if(mutation&4)Put(component,0x98,positionHeap.storage[2]+0x100);
    if(mutation&8)Put(component,8,positionHeap.owners[1]);
  }
  void RetireVoiceContext(uint8_t* context) override {
    Log(31,reinterpret_cast<uint64_t>(context));++retired;
    if(mutation&16)Put(context,0x60,uint32_t(mutation&32?2:0));
  }
  void DestroyVoiceContext(uint8_t* context,uint32_t argument) override {
    if(argument)std::abort();Log(32,reinterpret_cast<uint64_t>(context));++destroyed;
    context[0x65]^=0x80;
  }
  void FreeVoiceContext(uint8_t* context) override {FreePositionResource(4,context);}
  void RefreshRemovedListener(uint64_t listener) override {Log(33,listener);++refreshed;}
  void DeleteListenerAllocation(uint8_t* listener,uint64_t bytes) override {
    if(bytes!=0xa0)std::abort();Log(34,reinterpret_cast<uint64_t>(listener));++deleted;
  }
} positionLifetimeEnv;
void FreePositionLifetimeResource(uint32_t pool,uint8_t* resource) {
  positionLifetimeEnv.FreePositionResource(pool,resource);
}
MSABI void RemoveDistanceProbe(uint8_t* owner,uint64_t listener) {positionLifetimeEnv.RemoveDistanceProbe(owner,listener);}
MSABI void RetireProbe(uint8_t* context) {positionLifetimeEnv.RetireVoiceContext(context);}
MSABI void DestroyProbe(uint8_t* context,uint32_t argument) {positionLifetimeEnv.DestroyVoiceContext(context,argument);}
MSABI void RefreshRemovedListener(void* manager,uint64_t listener,void*) {
  if(manager!=reinterpret_cast<void*>(ts::Oracle::get().exe.base+0xc2ea560))std::abort();
  positionLifetimeEnv.RefreshRemovedListener(listener);
}
MSABI void DeleteListener(uint8_t* listener,uint64_t bytes) {positionLifetimeEnv.DeleteListenerAllocation(listener,bytes);}
std::pair<size_t,size_t> PositionLifetimes(ts::Oracle& o) {
  std::memcpy(retireVoiceOriginal.data(),reinterpret_cast<void*>(o.exe.base+0x4d8ba30),12);
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4df03c0),emitterDestroyOriginal.data(),12);
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4db7710),listenerDestroyOriginal.data(),12);
  o.exe.patch_jump(0x4df0620,reinterpret_cast<void*>(&RemoveDistanceProbe));
  o.exe.patch_jump(0x4d8ba30,reinterpret_cast<void*>(&RetireProbe));
  o.exe.patch_jump(0x4d869d0,reinterpret_cast<void*>(&RefreshRemovedListener));
  o.exe.patch_jump(0x50672ac,reinterpret_cast<void*>(&DeleteListener));
  const auto emitter=o.fn<MSABI void(*)(void*)>(0x4deff30);
  const auto listener=o.fn<MSABI uint8_t*(*)(void*,uint32_t)>(0x4db7710);
  const auto reset=o.fn<MSABI void(*)(void*)>(0x4defe90);
  const std::array<uint64_t,1> probeVtable{reinterpret_cast<uint64_t>(&DestroyProbe)};
  const auto* destroyedVtable=reinterpret_cast<void*>(o.exe.base+0x8c182a0);
  std::mt19937_64 rng(0xdeff30);
  size_t checks=0,bad=0,p0=0,p4=0,p5=0,removed=0,retired=0,destroyed=0,refreshed=0,deleted=0,inlineBuffers=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("position-lifetime case%u %s differs\n",n,label);
  };
  positionLifetime=true;
  for(unsigned n=0;n<60000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);
    for(size_t j=0;j<sizeof positionHeap;++j)raw[j]=uint8_t(rng());
    const uint32_t route=n%3,flags=uint32_t(rng());
    const unsigned type=route==1?1:0;
    auto* component=route==1?positionHeap.listeners[2]:positionHeap.emitters[2];
    for(unsigned i=0;i<3;++i)Put(positionHeap.owners[i],0x58,rng());
    Put(component,8,positionHeap.owners[2]);
    auto context=*positionClasses[type];auto* list=context.list.data();
    for(size_t j=0;j<0x18;++j)list[j]=uint8_t(rng());
    Put(list,0,n%7?3u:0u);
    const bool hasPrevious=n&1,hasNext=n&2;
    Put(component,0x18,hasPrevious?positionHeap.nodes[4]:nullptr);
    Put(component,0x10,hasNext?positionHeap.nodes[5]:nullptr);
    Put(list,0x10,hasPrevious?positionHeap.nodes[4]:component);
    Put(list,8,hasNext?positionHeap.nodes[5]:component);
    Put(positionHeap.nodes[4],0x10,component);Put(positionHeap.nodes[5],0x18,component);
    if(route==1) {
      Put(component,0x20,n%5?positionHeap.storage[0]+0x300:nullptr);
      Put(component,0x98,n%4?positionHeap.storage[2]:nullptr);
      for(unsigned i=0;i<2;++i) {
        auto* probe=positionHeap.storage[2]+i*0x100;
        Put(probe,0,probeVtable.data());Put(probe,8,positionHeap.owners[i]);
        Put(probe,0x60,n%9==0?0u:uint32_t(rng()%4));Put(probe,0x64,uint8_t(rng()%2));
      }
    } else {
      Put(component,0x40,n%7?positionHeap.storage[0]+0x300:nullptr);
      auto* subscriptions=n%4==0?nullptr:n%4==1?component+0x50:positionHeap.storage[0]+0x380;
      Put(component,0x60,subscriptions);if(subscriptions==component+0x50)++inlineBuffers;
      Put(component,0x20,n%5?positionHeap.storage[0]:nullptr);
      Put(component,0x28,n%6?positionHeap.storage[0]+0x100:nullptr);
      Put(component,0x30,n%6?uint32_t(rng()%5):0u);
      for(unsigned i=0;i<4;++i) {
        auto* row=positionHeap.storage[0]+0x100+i*0x18;
        Put(row,8,(n+i)%3?positionHeap.storage[1]+i*0x20:nullptr);
      }
    }
    const auto before=positionHeap;
    std::array<uint8_t,0x18> beforeList;std::memcpy(beforeList.data(),list,0x18);
    positionLifetimeEnv.component=component;positionLifetimeEnv.mutation=uint32_t(rng())&63;
    positionLifetimeEnv.calls.clear();positionLifetimeEnv.pool0=positionLifetimeEnv.pool4=positionLifetimeEnv.pool5=0;
    positionLifetimeEnv.removed=positionLifetimeEnv.retired=positionLifetimeEnv.destroyed=positionLifetimeEnv.refreshed=positionLifetimeEnv.deleted=0;
    uint8_t *want=nullptr,*got=nullptr;
    if(route==0)emitter(component);
    else if(route==1)want=listener(component,flags);
    else reset(component+0x20);
    const auto expected=positionHeap;const auto calls=positionLifetimeEnv.calls;
    std::array<uint8_t,0x18> expectedList;std::memcpy(expectedList.data(),list,0x18);
    p0+=positionLifetimeEnv.pool0;p4+=positionLifetimeEnv.pool4;p5+=positionLifetimeEnv.pool5;
    removed+=positionLifetimeEnv.removed;retired+=positionLifetimeEnv.retired;destroyed+=positionLifetimeEnv.destroyed;
    refreshed+=positionLifetimeEnv.refreshed;deleted+=positionLifetimeEnv.deleted;
    positionHeap=before;std::memcpy(list,beforeList.data(),0x18);positionLifetimeEnv.calls.clear();
    if(route==0)DestroyEmitterPositionComponent(std::span<uint8_t,0x80>(component,0x80),context,destroyedVtable,positionLifetimeEnv);
    else if(route==1)got=DestroyListenerPositionComponent(std::span<uint8_t,0xa0>(component,0xa0),flags,context,destroyedVtable,positionLifetimeEnv);
    else ResetEmitterPositionStorage(std::span<uint8_t,0x20>(component+0x20,0x20),positionLifetimeEnv);
    check(want==got,n,"result");
    check(std::memcmp(&positionHeap,&expected,sizeof expected)==0&&std::memcmp(list,expectedList.data(),0x18)==0,n,"whole heap/class roots");
    check(positionLifetimeEnv.calls==calls,n,"required services/order");
  }
  positionLifetime=false;
  check(p0&&p4&&p5&&removed&&retired&&destroyed&&refreshed&&deleted&&inlineBuffers,60000,"coverage");
  std::printf("position-lifetime:60000 original emitter/listener/nested-array callers/%zu pool0/%zu pool4/%zu pool5/%zu removedprobes/%zu retired/%zu destroyed/%zu refreshed/%zu Cppdelete/%zu inlinebuffers/%zu added checks/%zu mismatches\n",
              p0,p4,p5,removed,retired,destroyed,refreshed,deleted,inlineBuffers,checks,bad);
  return {checks,bad};
}
struct ObjectRegistryEnv : AudioObjectRegistryEnv {
  ts::Oracle* oracle=nullptr;
  std::vector<PositionCall> calls;
  bool failObject=false,failNode=false,failBuckets=false;
  bool actualObjectDestruction=false;
  uint32_t mutation=0;
  size_t objects=0,nodes=0,buckets=0,frees=0,destroyed=0,usedListeners=0;
  uint64_t State() {
    uint64_t hash=Hash(&positionHeap,sizeof positionHeap);
    for(const auto& type:positionClasses)hash=(hash^Hash(type->list.data(),0x18))*1099511628211ull;
    return (hash^Hash(reinterpret_cast<void*>(oracle->exe.base+0xc2ea070),0x38))*1099511628211ull;
  }
  void Log(uint32_t kind,uint64_t argument) {
    const PositionCall call{kind,argument,State()};calls.push_back(call);
    if(positionTrace)positionTrace->push_back(call);
  }
  uint8_t* AcquireEmitter(uint8_t* owner) override {return positionEnv.AcquireEmitter(owner);}
  uint8_t* AcquireListener(uint8_t* owner) override {return positionEnv.AcquireListener(owner);}
  uint8_t* AllocatePositions(uint64_t bytes) override {return positionEnv.AllocatePositions(bytes);}
  void FreePositions(uint8_t* buffer) override {FreeObjectResource(5,buffer);}
  void RefreshEmitter(uint8_t* subscriptions) override {positionEnv.RefreshEmitter(subscriptions);}
  void RefreshListener(uint64_t object) override {positionEnv.RefreshListener(object);}
  uint8_t* AllocateObject(uint32_t bytes) override {
    if(bytes!=0x78)std::abort();Log(40,bytes);++objects;
    componentEnv.owner=positionHeap.owners[2];
    return failObject?nullptr:positionHeap.owners[2];
  }
  uint8_t* AllocateObjectNode() override {
    Log(41,0x18);++nodes;
    if(mutation&1) {
      auto* current=Get<uint8_t*>(positionHeap.registry,0x28);
      const uint32_t count=Get<uint32_t>(positionHeap.registry,0x30);
      std::memmove(positionHeap.storage[2]+0x100,current,size_t(count)*8);
      Put(positionHeap.registry,0x28,positionHeap.storage[2]+0x100);
    }
    return failNode?nullptr:positionHeap.nodes[3];
  }
  uint8_t* AllocateObjectBuckets(uint64_t bytes) override {
    Log(42,bytes);++buckets;
    if(failBuckets||bytes>sizeof positionHeap.storage[2]-0x100) {
      if(mutation&2) {
        Put(positionHeap.registry,0x28,positionHeap.storage[2]+0x100);
        Put(positionHeap.registry,0x30,3u);Put(positionHeap.registry,0x34,9u);
      }
      return nullptr;
    }
    return positionHeap.storage[2]+0x100;
  }
  void FreeObjectResource(uint32_t pool,uint8_t* resource) override {
    Log(43+pool,reinterpret_cast<uint64_t>(resource));++frees;
    if(actualObjectDestruction&&pool==4)
      for(auto& owner:positionHeap.owners)if(resource==owner)++destroyed;
    if(pool==5&&(mutation&4))positionHeap.emitters[2][0x3a]^=0x80;
    if(pool==0&&(mutation&8))Put(positionHeap.registry,0x38,Get<uint32_t>(positionHeap.registry,0x38)+1u);
  }
  void DestroyObject(uint8_t* owner) override {
    if(actualObjectDestruction) {DestroyRegisteredObject(owner);return;}
    Log(50,reinterpret_cast<uint64_t>(owner));++destroyed;
    if(mutation&16)Put(positionHeap.registry,0x38,Get<uint32_t>(positionHeap.registry,0x38)^0x80000000u);
  }
  bool UsesListener(uint8_t* keys,uint64_t object) override {
    const bool used=FindAudioListenerKey(std::span<const uint8_t,0x20>(keys,0x20),object)!=nullptr;
    usedListeners+=used;return used;
  }
} objectRegistryEnv;
uint8_t* AllocateObjectResource(uint32_t pool,uint64_t bytes) {
  return pool==4?objectRegistryEnv.AllocateObject(uint32_t(bytes)):objectRegistryEnv.AllocateObjectNode();
}
void FreeObjectResource(uint32_t pool,uint8_t* resource) {objectRegistryEnv.FreeObjectResource(pool,resource);}
MSABI uint8_t* AllocateObjectBuckets(uint32_t pool,uint32_t flags,uint64_t bytes) {
  if(pool||flags)std::abort();
  return activeEmitterFixture?AllocateActiveEmitterBuckets(bytes):objectRegistryEnv.AllocateObjectBuckets(bytes);
}
MSABI void DestroyObject(uint8_t* owner) {objectRegistryEnv.DestroyObject(owner);}
std::pair<size_t,size_t> ObjectRegistries(ts::Oracle& o,bool actualDestruction=false) {
  if(actualDestruction)std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4df0340),objectDestroyOriginal.data(),12);
  else std::memcpy(objectDestroyOriginal.data(),reinterpret_cast<void*>(o.exe.base+0x4df0340),12);
  o.exe.patch_jump(0x4cec990,reinterpret_cast<void*>(&AllocateObjectBuckets));
  if(!actualDestruction)o.exe.patch_jump(0x4df0340,reinterpret_cast<void*>(&DestroyObject));
  o.exe.patch_jump(0x4d869d0,reinterpret_cast<void*>(&RefreshListener));
  o.exe.patch_jump(0x4defb10,reinterpret_cast<void*>(&RefreshEmitter));
  const auto grow=o.fn<MSABI uint32_t(*)(void*,uint32_t)>(0x4ddb760);
  const auto lookup=o.fn<MSABI uint8_t*(*)(void*,uint64_t)>(0x4ddaea0);
  const auto keys=o.fn<MSABI const uint64_t*(*)(void*,uint64_t)>(0x4d692e0);
  const auto construct=o.fn<MSABI uint8_t*(*)(void*,uint64_t)>(0x4d8b810);
  const auto registration=o.fn<MSABI uint32_t(*)(void*,uint64_t)>(0x4ddb2d0);
  const auto* voiceVtable=reinterpret_cast<void*>(o.exe.base+0x8c194e0);
  const auto* objectVtable=reinterpret_cast<void*>(o.exe.base+0x8c1e280);
  auto* defaultRow=reinterpret_cast<uint8_t*>(o.exe.base+0xc2ea070);
  auto& contexts=o.exe.ref<uint8_t*>(0xc2e8d28);
  objectRegistryEnv.oracle=&o;objectRegistryEnv.actualObjectDestruction=actualDestruction;
  objectRegistryFixture=true;componentAcquisition=true;checkedPositionConstruction=true;
  std::mt19937_64 rng(0xddb2d0);
  std::vector<PositionCall> trace;
  size_t checks=0,bad=0,objects=0,nodes=0,buckets=0,frees=0,destroyed=0,success=0,failed=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("object-registry case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<100000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);
    for(size_t j=0;j<sizeof positionHeap;++j)raw[j]=uint8_t(rng());
    for(size_t j=0;j<0x38;++j)defaultRow[j]=uint8_t(rng());
    const uint64_t key=rng();const unsigned route=n%5;
    for(unsigned i=0;i<2;++i) {
      auto* list=positionClasses[i]->list.data();std::memset(list,0,0x18);
      for(unsigned j=0;j<2;++j) {
        if(i)ConstructListenerComponent(std::span<uint8_t,0xa0>(positionHeap.listeners[j],0xa0),*positionClasses[i]);
        else ConstructEmitterComponent(std::span<uint8_t,0x80>(positionHeap.emitters[j],0x80),*positionClasses[i]);
      }
    }
    for(unsigned i=0;i<3;++i) {
      ConstructAudioVoiceContext(std::span<uint8_t,0x68>(positionHeap.owners[i],0x68),key+i,voiceVtable);
      Put(positionHeap.owners[i],0,objectVtable);Put(positionHeap.owners[i],0x68,uint64_t(0));Put(positionHeap.owners[i],0x70,uint64_t(0));
      if(i!=2&&n&8)Put(positionHeap.owners[i],8,positionHeap.emitters[i]);
      if(i!=2&&n&16)Put(positionHeap.owners[i],0x20,positionHeap.listeners[i]);
      Put(positionHeap.emitters[i],8,positionHeap.owners[i]);Put(positionHeap.listeners[i],8,positionHeap.owners[i]);
      Put(positionHeap.nodes[i],0,static_cast<uint8_t*>(nullptr));Put(positionHeap.nodes[i],0x10,positionHeap.owners[i]);
      Put(positionHeap.nodes[i],8,key+uint64_t(i+1)*0x100000000ull);
      auto* audio=positionHeap.storage[0]+i*0xe0;
      Put(audio,0x10,i!=2?positionHeap.storage[0]+(i+1)*0xe0:nullptr);
      auto* sorted=positionHeap.storage[1]+i*0x80;
      std::array<uint64_t,4> values{key+(n%3?0:1),key^1,key^0x8000000000000000ull,rng()};
      std::sort(values.begin(),values.end());std::memcpy(sorted,values.data(),sizeof values);
      Put(audio+0xc0,0x10,sorted);Put(audio+0xc0,0x18,n%7?4u:0u);
    }
    contexts=n%9?positionHeap.storage[0]:nullptr;
    Put(positionHeap.nodes[0],0,positionHeap.nodes[1]);Put(positionHeap.nodes[1],0,positionHeap.nodes[2]);
    if(n%4)Put(positionHeap.nodes[1],8,key);
    if(n%13==0)Put(positionHeap.nodes[1],0x10,static_cast<uint8_t*>(nullptr));
    for(auto& bucket:positionHeap.buckets)bucket=nullptr;
    positionHeap.buckets[uint32_t(key)%7]=positionHeap.nodes[0];
    Put(positionHeap.registry,0x28,positionHeap.buckets);Put(positionHeap.registry,0x30,n%11?7u:0u);
    Put(positionHeap.registry,0x34,7u);Put(positionHeap.registry,0x38,n%6?3u:7u);
    const uint32_t bounds[]{0,28,29,53,97,1610612741u,UINT32_MAX};
    const uint32_t minimum=bounds[(n/5)%7];
    componentEnv.owner=n%4?positionHeap.owners[1]:positionHeap.owners[2];componentEnv.index=2;
    componentEnv.mutation=0;componentEnv.failAllocation=n%5? n%7==0:true;
    positionEnv.emitter=positionHeap.emitters[2];positionEnv.mutation=0;positionEnv.fail=n%17==0;positionEnv.allocation=2;
    objectRegistryEnv.failObject=n%19==0;objectRegistryEnv.failNode=n%23==0;objectRegistryEnv.failBuckets=n%29==0;
    objectRegistryEnv.mutation=uint32_t(rng())&31;
    const auto before=positionHeap;const auto beforeContexts=contexts;
    std::array<std::array<uint8_t,0x18>,2> beforeClasses;
    for(unsigned i=0;i<2;++i)std::memcpy(beforeClasses[i].data(),positionClasses[i]->list.data(),0x18);
    std::array<uint8_t,0x38> beforeDefault;std::memcpy(beforeDefault.data(),defaultRow,0x38);
    objectRegistryEnv.calls.clear();componentEnv.calls.clear();positionEnv.calls.clear();trace.clear();positionTrace=&trace;
    objectRegistryEnv.objects=objectRegistryEnv.nodes=objectRegistryEnv.buckets=objectRegistryEnv.frees=objectRegistryEnv.destroyed=0;
    uint32_t want=0,got=0;const void *wantPointer=nullptr,*gotPointer=nullptr;
    if(route==0)want=grow(positionHeap.registry+0x28,minimum);
    else if(route==1)wantPointer=lookup(positionHeap.registry,key);
    else if(route==2)wantPointer=keys(positionHeap.storage[0]+0xc0,key);
    else if(route==3)wantPointer=construct(positionHeap.owners[2],key);
    else want=registration(positionHeap.registry,key);
    const auto expected=positionHeap;const auto expectedContexts=contexts;const auto expectedTrace=trace;
    std::array<std::array<uint8_t,0x18>,2> expectedClasses;
    for(unsigned i=0;i<2;++i)std::memcpy(expectedClasses[i].data(),positionClasses[i]->list.data(),0x18);
    std::array<uint8_t,0x38> expectedDefault;std::memcpy(expectedDefault.data(),defaultRow,0x38);
    objects+=objectRegistryEnv.objects;nodes+=objectRegistryEnv.nodes;buckets+=objectRegistryEnv.buckets;
    frees+=objectRegistryEnv.frees;destroyed+=objectRegistryEnv.destroyed;
    if(route==4) {if(want==1)++success;else ++failed;}
    positionHeap=before;contexts=beforeContexts;std::memcpy(defaultRow,beforeDefault.data(),0x38);
    for(unsigned i=0;i<2;++i)std::memcpy(positionClasses[i]->list.data(),beforeClasses[i].data(),0x18);
    componentEnv.owner=n%4?positionHeap.owners[1]:positionHeap.owners[2];
    objectRegistryEnv.calls.clear();componentEnv.calls.clear();positionEnv.calls.clear();trace.clear();
    auto registry=std::span<uint8_t,0x40>(positionHeap.registry,0x40);
    if(route==0)got=GrowAudioObjectRegistry(registry.subspan<0x28,0x10>(),minimum,objectRegistryEnv);
    else if(route==1)gotPointer=FindAudioObject(registry.first<0x38>(),key);
    else if(route==2)gotPointer=FindAudioListenerKey(std::span<const uint8_t,0x20>(positionHeap.storage[0]+0xc0,0x20),key);
    else if(route==3)gotPointer=ConstructAudioVoiceContext(std::span<uint8_t,0x68>(positionHeap.owners[2],0x68),key,voiceVtable);
    else {
      AudioObjectRegistrationContext context{registry,voiceVtable,objectVtable,std::span<uint8_t,0x38>(defaultRow,0x38),contexts};
      got=RegisterAudioObject(context,key,objectRegistryEnv);
    }
    check(want==got&&wantPointer==gotPointer,n,"result");
    check(std::memcmp(&positionHeap,&expected,sizeof expected)==0,n,"whole heap");
    check(contexts==expectedContexts&&std::memcmp(defaultRow,expectedDefault.data(),0x38)==0&&
          std::memcmp(positionClasses[0]->list.data(),expectedClasses[0].data(),0x18)==0&&
          std::memcmp(positionClasses[1]->list.data(),expectedClasses[1].data(),0x18)==0,n,"actual globals/default row");
    check(trace==expectedTrace,n,"required services/order");
  }
  positionTrace=nullptr;objectRegistryFixture=false;componentAcquisition=false;checkedPositionConstruction=false;
  check(objects&&nodes&&buckets&&frees&&destroyed&&success&&failed,100000,"coverage");
  std::printf("%s:100000 original lookup/listenerkey/voicector/grow/register calls/%zu objectallocs/%zu nodeallocs/%zu bucketallocs/%zu frees/%zu cleanup/%zu registered/%zu failed/%zu added checks/%zu mismatches\n",
              actualDestruction?"object-registry-lifetime":"object-registry",objects,nodes,buckets,frees,destroyed,success,failed,checks,bad);
  return {checks,bad};
}
struct ObjectLifetimeEnv : AudioObjectLifetimeEnv {
  ts::Oracle* oracle=nullptr;
  std::vector<PositionCall> calls;
  uint32_t mutation=0;
  size_t observers=0,components=0,frees=0,lists=0;
  const void*& Manager() {return oracle->exe.ref<const void*>(0xc2e9cd0);}
  void Log(uint32_t kind,uint64_t argument,uint64_t descriptor=0) {
    calls.push_back({kind,argument,Hash(&positionHeap,sizeof positionHeap)^reinterpret_cast<uint64_t>(Manager())^descriptor});
  }
  void RemoveObserver(const void* manager,uint64_t observer,std::span<const uint8_t,48> info) override {
    if(Get<uint8_t*>(info.data(),0)!=positionHeap.owners[0]||Get<uint32_t>(info.data(),8)||
       Get<uint32_t>(info.data(),0x10)||Get<uint8_t>(info.data(),0x18)!=255||
       Get<uint8_t>(info.data(),0x20)!=255||Get<uint64_t>(info.data(),0x28))std::abort();
    Log(60,observer,reinterpret_cast<uint64_t>(manager));++observers;
    auto* owner=positionHeap.owners[0];
    if(observers==1) {
      if(mutation&1)Put(owner,0x70,0u);
      if(mutation&2)Put(owner,0x70,6u);
      if(mutation&4)Manager()=positionHeap.owners[2];
      if(mutation&8)Put(owner,0x68,positionHeap.storage[1]);
      if(mutation&16)Put(owner,0x50,positionHeap.input+9*0x40);
    }
  }
  void DestroyVoiceComponent(uint8_t* component,uint32_t argument) override {
    if(argument)std::abort();Log(61,reinterpret_cast<uint64_t>(component));++components;
    component[0x18]^=0x80;
    if(mutation&32)Put(positionHeap.owners[0],8,positionHeap.input+8*0x40);
  }
  void FreeVoiceComponent(uint8_t* component) override {
    Log(62,reinterpret_cast<uint64_t>(component));++frees;
    if((mutation&64)&&Get<uint32_t>(component,8)==0)Put(positionHeap.owners[0],0x10,positionHeap.input+9*0x40);
  }
  void FreeObjectObserverList(uint8_t* list) override {
    Log(63,reinterpret_cast<uint64_t>(list));++lists;
    if(mutation&128) {
      Put(positionHeap.owners[0],0x68,positionHeap.storage[2]);
      Put(positionHeap.owners[0],0x70,0xfedcba98u);Put(positionHeap.owners[0],0x74,0x76543210u);
    }
  }
} objectLifetimeEnv;
void FreeObjectLifetimeResource(uint32_t pool,uint8_t* resource) {
  if(pool==0)objectLifetimeEnv.FreeObjectObserverList(resource);
  else if(pool==4)objectLifetimeEnv.FreeVoiceComponent(resource);
  else std::abort();
}
MSABI void RemoveObjectObserver(const void* manager,uint64_t observer,const uint8_t* info) {
  objectLifetimeEnv.RemoveObserver(manager,observer,std::span<const uint8_t,48>(info,48));
}
MSABI void DestroyObjectComponent(uint8_t* component,uint32_t flags) {objectLifetimeEnv.DestroyVoiceComponent(component,flags);}
std::pair<size_t,size_t> ObjectLifetimes(ts::Oracle& o) {
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4df0340),objectDestroyOriginal.data(),12);
  o.exe.patch_jump(0x4da3ab0,reinterpret_cast<void*>(&RemoveObjectObserver));
  const auto object=o.fn<MSABI void(*)(void*)>(0x4df0340);
  const auto voice=o.fn<MSABI void(*)(void*)>(0x4d8b850);
  const auto drain=o.fn<MSABI void(*)(void*,const void*)>(0x4df88d0);
  const auto* objectVtable=reinterpret_cast<void*>(o.exe.base+0x8c1e280);
  const auto* voiceVtable=reinterpret_cast<void*>(o.exe.base+0x8c194e0);
  const std::array<uint64_t,1> vtable{reinterpret_cast<uint64_t>(&DestroyObjectComponent)};
  std::mt19937_64 rng(0xdf0340);
  objectLifetimeEnv.oracle=&o;objectLifetimeFixture=true;
  size_t checks=0,bad=0,observers=0,components=0,frees=0,lists=0,aliases=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("object-lifetime case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<60000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);
    for(size_t i=0;i<sizeof positionHeap;++i)raw[i]=uint8_t(rng());
    auto* owner=positionHeap.owners[0];const unsigned route=n%3;
    for(unsigned i=0;i<10;++i) {
      auto* component=positionHeap.input+i*0x40;
      Put(component,0,vtable.data());Put(component,8,i);
      Put(owner,8+i*8,n&(1u<<(i%10))?component:nullptr);
    }
    if(n%11==0) {Put(owner,0x18,positionHeap.input);Put(owner,0x38,positionHeap.input);++aliases;}
    for(unsigned j=0;j<2;++j)for(unsigned i=0;i<6;++i)Put(positionHeap.storage[j],i*8,rng());
    const uint32_t count=n%13==0?0x80000000u:n%7;
    Put(owner,0x68,n%9?positionHeap.storage[0]:nullptr);
    Put(owner,0x70,n%9?count:0u);Put(owner,0x74,6u);
    auto& manager=objectLifetimeEnv.Manager();manager=positionHeap.owners[1];
    std::array<uint8_t,48> info{};
    Put(info.data(),0,owner);Put(info.data(),0x18,uint8_t(255));Put(info.data(),0x20,uint8_t(255));
    objectLifetimeEnv.mutation=uint32_t(rng())&255;
    const auto before=positionHeap;const auto beforeManager=manager;
    objectLifetimeEnv.calls.clear();objectLifetimeEnv.observers=objectLifetimeEnv.components=objectLifetimeEnv.frees=objectLifetimeEnv.lists=0;
    if(route==0)object(owner);else if(route==1)voice(owner);else drain(owner+0x68,info.data());
    const auto expected=positionHeap;const auto expectedManager=manager;const auto calls=objectLifetimeEnv.calls;
    observers+=objectLifetimeEnv.observers;components+=objectLifetimeEnv.components;frees+=objectLifetimeEnv.frees;lists+=objectLifetimeEnv.lists;
    positionHeap=before;manager=beforeManager;objectLifetimeEnv.calls.clear();
    objectLifetimeEnv.observers=objectLifetimeEnv.components=objectLifetimeEnv.frees=objectLifetimeEnv.lists=0;
    auto row=std::span<uint8_t,0x78>(owner,0x78);
    if(route==0)DestroyAudioObject(row,objectVtable,voiceVtable,manager,objectLifetimeEnv);
    else if(route==1)DestroyAudioVoiceContext(row.first<0x68>(),voiceVtable,objectLifetimeEnv);
    else DrainAudioObservers(row.subspan<0x68,0xc>(),info,manager,objectLifetimeEnv);
    check(std::memcmp(&positionHeap,&expected,sizeof expected)==0,n,"whole heap");
    check(manager==expectedManager,n,"actual manager");
    check(objectLifetimeEnv.calls==calls,n,"required services/order");
  }
  objectLifetimeFixture=false;
  check(observers&&components&&components==frees&&lists&&aliases,60000,"coverage");
  std::printf("object-lifetime:60000 original object/base/drain callers/%zu observers/%zu components/%zu frees/%zu lists/%zu aliases/%zu added checks/%zu mismatches\n",
              observers,components,frees,lists,aliases,checks,bad);
  return {checks,bad};
}
struct RegisteredComponentLifetimeEnv : AudioPositionLifetimeEnv {
  void FreePositionResource(uint32_t pool,uint8_t* resource) override {
    if(objectRemovalFixture)FreeObjectRemovalResource(pool,resource);else FreeObjectResource(pool,resource);
  }
  void RemoveDistanceProbe(uint8_t* owner,uint64_t listener) override {positionLifetimeEnv.RemoveDistanceProbe(owner,listener);}
  void RefreshRemovedListener(uint64_t listener) override {positionEnv.RefreshListener(listener);}
  void DeleteListenerAllocation(uint8_t*,uint64_t) override {std::abort();} //native flags0 composition
  void RetireVoiceContext(uint8_t* context) override {positionLifetimeEnv.RetireVoiceContext(context);}
  void DestroyVoiceContext(uint8_t* context,uint32_t flags) override {positionLifetimeEnv.DestroyVoiceContext(context,flags);}
  void FreeVoiceContext(uint8_t* context) override {FreePositionResource(4,context);}
} registeredComponentLifetimeEnv;
struct RegisteredObjectLifetimeEnv : AudioObjectLifetimeEnv {
  void RemoveObserver(const void*,uint64_t,std::span<const uint8_t,48>) override {std::abort();} //registered rows have empty actual observer list
  void FreeObjectObserverList(uint8_t* list) override {registeredComponentLifetimeEnv.FreePositionResource(0,list);}
  void DestroyVoiceComponent(uint8_t* component,uint32_t flags) override {
    if(flags)std::abort();
    positionLifetimeEnv.component=component;positionLifetimeEnv.mutation=0;
    const auto* destroyedVtable=reinterpret_cast<void*>(objectRegistryEnv.oracle->exe.base+0x8c182a0);
    const auto* vtable=Get<const void*>(component,0);
    if(vtable==positionClasses[0]->vtable)
      DestroyEmitterPositionComponent(std::span<uint8_t,0x80>(component,0x80),*positionClasses[0],destroyedVtable,registeredComponentLifetimeEnv);
    else if(vtable==positionClasses[1]->vtable)
      DestroyListenerPositionComponent(std::span<uint8_t,0xa0>(component,0xa0),0,*positionClasses[1],destroyedVtable,registeredComponentLifetimeEnv);
    else std::abort();
  }
  void FreeVoiceComponent(uint8_t* component) override {registeredComponentLifetimeEnv.FreePositionResource(4,component);}
} registeredObjectLifetimeEnv;
void DestroyRegisteredObject(uint8_t* object) {
  const auto& o=*objectRegistryEnv.oracle;
  auto& manager=objectRegistryEnv.oracle->exe.ref<const void*>(0xc2e9cd0);
  DestroyAudioObject(std::span<uint8_t,0x78>(object,0x78),reinterpret_cast<void*>(o.exe.base+0x8c1e280),
                     reinterpret_cast<void*>(o.exe.base+0x8c194e0),manager,registeredObjectLifetimeEnv);
}
struct ObjectRemovalEnv : AudioObjectRemovalEnv {
  std::vector<PositionCall> calls;
  uint32_t mutation=0;bool actualDestruction=false,actualRetirement=false;
  size_t nodes=0,retired=0,destroyed=0,freed=0,emitterFrees=0,listenerFrees=0;
  ActiveAudioEmitterRegistry ActiveRegistry() {
    return ActiveAudioEmitterRegistry(reinterpret_cast<uint8_t*>(objectRegistryEnv.oracle->exe.base+0xc2ea998),0x18);
  }
  void Log(uint32_t kind,uint64_t argument) {
    uint64_t hash=Hash(&positionHeap,sizeof positionHeap);
    for(const auto& type:positionClasses)hash=(hash^Hash(type->list.data(),0x18))*1099511628211ull;
    if(actualRetirement)hash=(hash^Hash(ActiveRegistry().data(),0x18))*1099511628211ull;
    const PositionCall call{kind,argument,hash};calls.push_back(call);
    if(positionTrace)positionTrace->push_back(call);
  }
  void Free(uint32_t pool,uint8_t* resource) {
    Log(70+pool,reinterpret_cast<uint64_t>(resource));
    if(pool==0) {
      ++nodes;
      if(mutation&1)Put(positionHeap.registry,0x38,Get<uint32_t>(positionHeap.registry,0x38)+3u);
      if(mutation&2) {
        auto* buckets=Get<uint8_t*>(positionHeap.registry,0x28);
        std::memmove(positionHeap.storage[2]+0x100,buckets,7*8);
        Put(positionHeap.registry,0x28,positionHeap.storage[2]+0x100);
      }
      if(mutation&4)Put(positionHeap.registry,0x30,4u);
    } else if(pool==4) {
      ++freed;if(mutation&8)resource[0x66]^=0x80;
      if(actualDestruction)for(auto& owner:positionHeap.owners)if(resource==owner)++destroyed;
      if(actualDestruction) {
        for(auto& component:positionHeap.emitters)if(resource==component)++emitterFrees;
        for(auto& component:positionHeap.listeners)if(resource==component)++listenerFrees;
      }
    } else if(pool!=5)std::abort();
  }
  void FreeObjectNode(uint8_t* node) override {Free(0,node);}
  bool UsesListener(uint8_t* keys,uint64_t key) override {
    return FindAudioListenerKey(std::span<const uint8_t,0x20>(keys,0x20),key)!=nullptr;
  }
  void RetireVoiceContext(uint8_t* object) override {
    if(actualRetirement) {RetireActiveAudioEmitter(ActiveRegistry(),std::span<const uint8_t,0x20>(object,0x20));return;}
    Log(76,reinterpret_cast<uint64_t>(object));++retired;
    if(Get<uint8_t>(object,0x64))std::abort();
    if(mutation&16)Put(object,0x60,2u);
    if(mutation&32)Put(positionHeap.nodes[1],0,static_cast<uint8_t*>(nullptr));
  }
  void DestroyVoiceContext(uint8_t* object,uint32_t flags) override {
    if(flags)std::abort();
    if(actualDestruction) {DestroyRegisteredObject(object);return;}
    Log(77,reinterpret_cast<uint64_t>(object));++destroyed;
    if(mutation&64)Put(positionHeap.registry,0x30,3u);
  }
  void FreeVoiceContext(uint8_t* object) override {Free(4,object);}
} objectRemovalEnv;
void FreeObjectRemovalResource(uint32_t pool,uint8_t* resource) {objectRemovalEnv.Free(pool,resource);}
MSABI void RetireRemovedObject(uint8_t* object) {objectRemovalEnv.RetireVoiceContext(object);}
MSABI void DestroyRemovedObject(uint8_t* object,uint32_t flags) {objectRemovalEnv.DestroyVoiceContext(object,flags);}
std::pair<size_t,size_t> ObjectRemovals(ts::Oracle& o,bool actualRetirement=false) {
  if(actualRetirement)std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4d8ba30),retireVoiceOriginal.data(),12);
  else o.exe.patch_jump(0x4d8ba30,reinterpret_cast<void*>(&RetireRemovedObject));
  const auto remove=o.fn<MSABI void(*)(void*,uint64_t)>(0x4ddcad0);
  const auto sweep=o.fn<MSABI void(*)(void*,void*)>(0x4ddc900);
  const auto* voiceVtable=reinterpret_cast<void*>(o.exe.base+0x8c194e0);
  const auto* objectVtable=reinterpret_cast<void*>(o.exe.base+0x8c1e280);
  const std::array<uint64_t,1> controlledVtable{reinterpret_cast<uint64_t>(&DestroyRemovedObject)};
  std::mt19937_64 rng(0xddcad0);
  size_t checks=0,bad=0,nodes=0,retired=0,destroyed=0,freed=0,retainedInputs=0,sentinels=0,missing=0,emitterFrees=0,listenerFrees=0,activeRemovals=0,wordClears=0;
  std::vector<PositionCall> trace;objectRemovalFixture=true;
  objectRemovalEnv.actualRetirement=actualRetirement;
  auto activeRegistry=objectRemovalEnv.ActiveRegistry();
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("object-removal case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<60000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);
    for(size_t j=0;j<sizeof positionHeap;++j)raw[j]=uint8_t(rng());
    const unsigned route=n%4;const bool actual=route>=2;
    for(const auto& type:positionClasses)std::memset(type->list.data(),0,0x18);
    for(unsigned i=0;i<3;++i) {
      auto* owner=positionHeap.owners[i];
      ConstructAudioVoiceContext(std::span<uint8_t,0x68>(owner,0x68),rng(),voiceVtable);
      Put(owner,0,actual?objectVtable:controlledVtable.data());
      Put(owner,0x68,uint64_t(0));Put(owner,0x70,uint64_t(0));
      Put(owner,0x60,n%5==0?0u:n%5==1?1u:n%5==2?2u:n%5==3?UINT32_MAX:1u);
      ConstructEmitterComponent(std::span<uint8_t,0x80>(positionHeap.emitters[i],0x80),*positionClasses[0]);
      ConstructListenerComponent(std::span<uint8_t,0xa0>(positionHeap.listeners[i],0xa0),*positionClasses[1]);
      Put(positionHeap.emitters[i],8,owner);Put(positionHeap.listeners[i],8,owner);
      if(actual&&n&8)Put(owner,8,positionHeap.emitters[i]);
      if(actual&&n&16)Put(owner,0x20,positionHeap.listeners[i]);
      else if(actualRetirement&&n&32)Put(owner,0x18,positionHeap.listeners[i]);
      if(actualRetirement)Put(positionHeap.listeners[i],0x48,uint16_t(rng()|1));
    }
    for(auto& bucket:positionHeap.buckets)bucket=nullptr;
    const uint64_t base=rng();const unsigned count=actual?3:6;
    std::array<uint64_t,6> keys{};
    for(unsigned i=0;i<count;++i) {
      const uint64_t key=n%7==0&&i==1?UINT64_MAX-1:base+uint64_t(i+1)*0x100000000ull+(i>=3?i*5:0);
      keys[i]=key;if(key==UINT64_MAX-1)++sentinels;
      const uint32_t bucket=uint32_t(key)%7;
      Put(positionHeap.nodes[i],0,positionHeap.buckets[bucket]);Put(positionHeap.nodes[i],8,key);
      Put(positionHeap.nodes[i],0x10,positionHeap.owners[i%3]);positionHeap.buckets[bucket]=positionHeap.nodes[i];
    }
    Put(positionHeap.registry,0x28,positionHeap.buckets);Put(positionHeap.registry,0x30,n%11?7u:0u);
    Put(positionHeap.registry,0x34,7u);Put(positionHeap.registry,0x38,n%9?count:UINT32_MAX);
    std::array<uint64_t,3> kept{keys[0],keys[count-1],base^1};std::sort(kept.begin(),kept.end());
    std::memcpy(positionHeap.storage[1],kept.data(),sizeof kept);
    Put(positionHeap.storage[0],0x10,positionHeap.storage[1]);Put(positionHeap.storage[0],0x18,n%13?3u:0u);
    auto* retain=n%3?positionHeap.storage[0]:nullptr;retainedInputs+=retain!=nullptr;
    const uint64_t key=n%17==0?base^0xffffu:keys[(n/4)%count];missing+=n%17==0;
    objectRemovalEnv.actualDestruction=actual;objectRemovalEnv.mutation=uint32_t(rng())&127;
    std::array<uint8_t,0x18> beforeActive{};
    if(actualRetirement) {
      auto* buckets=positionHeap.storage[2]+0x200;std::memset(buckets,0,7*8);
      for(auto& emitter:positionHeap.emitters) {
        const uint32_t index=FixtureEmitterHash(emitter)%7;
        Put(emitter,0x70,Get<uint8_t*>(buckets,index*8));Put(buckets,index*8,emitter);
      }
      Put(activeRegistry.data(),0,buckets);Put(activeRegistry.data(),8,7u);
      Put(activeRegistry.data(),0xc,7u);Put(activeRegistry.data(),0x10,3u);
      std::memcpy(beforeActive.data(),activeRegistry.data(),0x18);
    }
    positionEnv.mutation=0;positionEnv.calls.clear();positionLifetimeEnv.mutation=0;
    const auto before=positionHeap;
    std::array<std::array<uint8_t,0x18>,2> beforeClasses;
    for(unsigned i=0;i<2;++i)std::memcpy(beforeClasses[i].data(),positionClasses[i]->list.data(),0x18);
    objectRemovalEnv.calls.clear();trace.clear();positionTrace=&trace;
    objectRemovalEnv.nodes=objectRemovalEnv.retired=objectRemovalEnv.destroyed=objectRemovalEnv.freed=0;
    objectRemovalEnv.emitterFrees=objectRemovalEnv.listenerFrees=0;
    if(route&1)sweep(positionHeap.registry,retain);else remove(positionHeap.registry,key);
    const auto expected=positionHeap;const auto expectedTrace=trace;
    std::array<uint8_t,0x18> expectedActive{};
    if(actualRetirement) {
      std::memcpy(expectedActive.data(),activeRegistry.data(),0x18);
      activeRemovals+=3u-Get<uint32_t>(activeRegistry.data(),0x10);
      for(unsigned i=0;i<3;++i)wordClears+=Get<uint16_t>(positionHeap.listeners[i],0x48)==0&&Get<uint16_t>(before.listeners[i],0x48)!=0;
    }
    std::array<std::array<uint8_t,0x18>,2> expectedClasses;
    for(unsigned i=0;i<2;++i)std::memcpy(expectedClasses[i].data(),positionClasses[i]->list.data(),0x18);
    nodes+=objectRemovalEnv.nodes;retired+=objectRemovalEnv.retired;destroyed+=objectRemovalEnv.destroyed;freed+=objectRemovalEnv.freed;
    emitterFrees+=objectRemovalEnv.emitterFrees;listenerFrees+=objectRemovalEnv.listenerFrees;
    positionHeap=before;for(unsigned i=0;i<2;++i)std::memcpy(positionClasses[i]->list.data(),beforeClasses[i].data(),0x18);
    if(actualRetirement)std::memcpy(activeRegistry.data(),beforeActive.data(),0x18);
    objectRemovalEnv.calls.clear();positionEnv.calls.clear();trace.clear();
    objectRemovalEnv.nodes=objectRemovalEnv.retired=objectRemovalEnv.destroyed=objectRemovalEnv.freed=0;
    objectRemovalEnv.emitterFrees=objectRemovalEnv.listenerFrees=0;
    auto registry=std::span<uint8_t,0x40>(positionHeap.registry,0x40);
    if(route&1)RemoveUnretainedAudioObjects(registry,retain,objectRemovalEnv);else RemoveAudioObject(registry,key,objectRemovalEnv);
    check(std::memcmp(&positionHeap,&expected,sizeof expected)==0,n,"whole heap");
    check(std::memcmp(positionClasses[0]->list.data(),expectedClasses[0].data(),0x18)==0&&
          std::memcmp(positionClasses[1]->list.data(),expectedClasses[1].data(),0x18)==0,n,"actual class roots");
    check(trace==expectedTrace,n,"required services/order");
    if(actualRetirement)check(std::memcmp(activeRegistry.data(),expectedActive.data(),0x18)==0,n,"actual active-emitter registry");
  }
  positionTrace=nullptr;objectRemovalFixture=false;objectRemovalEnv.actualRetirement=false;
  check(nodes&&(actualRetirement?activeRemovals&&wordClears:retired)&&destroyed&&freed&&retainedInputs&&sentinels&&missing&&emitterFrees&&listenerFrees,60000,"coverage");
  std::printf("%s:60000 original one-key/sweep/actual-teardown calls/%zu nodefrees/%zu controlledretire/%zu destroyed/%zu pool4frees/%zu retainedinputs/%zu sentinels/%zu missing/%zu actualemitterfrees/%zu actuallistenerfrees/%zu added checks/%zu mismatches\n",
              actualRetirement?"object-removal-retire":"object-removal",nodes,retired,destroyed,freed,retainedInputs,sentinels,missing,emitterFrees,listenerFrees,checks,bad);
  if(actualRetirement)std::printf("object-removal-retire:%zu actual active-emitter removals/%zu cleared component words\n",activeRemovals,wordClears);
  return {checks,bad};
}
struct ActiveEmitterEnv : AudioObjectBucketEnv,AudioObjectRetainEnv {
  ts::Oracle* oracle=nullptr;
  std::vector<PositionCall> calls;
  uint32_t mutation=0;bool fail=false,compose=false;
  size_t allocations=0,frees=0,revives=0;
  ActiveAudioEmitterRegistry Registry() {return ActiveAudioEmitterRegistry(reinterpret_cast<uint8_t*>(oracle->exe.base+0xc2ea998),0x18);}
  void Log(uint32_t kind,uint64_t argument) {
    calls.push_back({kind,argument,Hash(&positionHeap,sizeof positionHeap)^Hash(Registry().data(),0x18)});
  }
  uint8_t* AllocateObjectBuckets(uint64_t bytes) override {
    Log(80,bytes);++allocations;
    if(mutation&8)Put(positionHeap.nodes[1],0x10,positionHeap.owners[2]);
    if(fail||bytes>sizeof positionHeap.storage[2]-0x100) {
      if(mutation&1) {
        Put(Registry().data(),0,positionHeap.storage[2]+0x100);
        Put(Registry().data(),8,3u);Put(Registry().data(),0xc,9u);
      }
      return nullptr;
    }
    return positionHeap.storage[2]+0x100;
  }
  void FreeObjectResource(uint32_t pool,uint8_t* resource) override {
    if(pool)std::abort();Log(81,reinterpret_cast<uint64_t>(resource));++frees;
    if(mutation&2)Put(Registry().data(),0x10,Get<uint32_t>(Registry().data(),0x10)+3u);
    if(mutation&4)Put(positionHeap.owners[1],8,positionHeap.emitters[2]);
  }
  void ReviveVoiceContext(uint8_t* context) override {
    if(compose) {AddActiveAudioEmitter(Registry(),std::span<const uint8_t,0x20>(context,0x20),*this);return;}
    Log(82,reinterpret_cast<uint64_t>(context));++revives;
    if(mutation&16)Put(positionHeap.nodes[1],0x10,positionHeap.owners[2]);
    if(mutation&32)Put(context,0x60,Get<uint32_t>(context,0x60)^0x80000000u);
  }
} activeEmitterEnv;
uint8_t* AllocateActiveEmitterBuckets(uint64_t bytes) {return activeEmitterEnv.AllocateObjectBuckets(bytes);}
void FreeActiveEmitterBuckets(uint32_t pool,uint8_t* resource) {activeEmitterEnv.FreeObjectResource(pool,resource);}
MSABI void ReviveActiveEmitter(uint8_t* context) {activeEmitterEnv.ReviveVoiceContext(context);}
uint32_t FixtureEmitterHash(const uint8_t* component) {
  uint32_t hash=uint32_t(reinterpret_cast<uintptr_t>(component));
  hash=(hash^(hash>>16))*0x85ebca6bu;hash=(hash^(hash>>13))*0xc2b2ae35u;return hash^(hash>>16);
}
std::pair<size_t,size_t> ActiveEmitters(ts::Oracle& o) {
  const auto grow=o.fn<MSABI uint32_t(*)(void*,uint32_t)>(0x4ddb8c0);
  const auto add=o.fn<MSABI uint32_t(*)(void*,void*)>(0x4ddb5c0);
  const auto retire=o.fn<MSABI void(*)(void*,void*)>(0x4ddcb80);
  const auto retain=o.fn<MSABI uint8_t*(*)(void*,uint64_t)>(0x4ddaef0);
  std::array<uint8_t,12> reviveOriginal;std::memcpy(reviveOriginal.data(),reinterpret_cast<void*>(o.exe.base+0x4d8ba20),12);
  activeEmitterEnv.oracle=&o;activeEmitterFixture=true;
  auto registry=activeEmitterEnv.Registry();
  const auto* voiceVtable=reinterpret_cast<void*>(o.exe.base+0x8c194e0);
  std::mt19937_64 rng(0xddb5c0);
  size_t checks=0,bad=0,allocations=0,frees=0,revives=0,found=0,missing=0,inserted=0,removed=0,zeroed=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("active-emitter case%u %s differs\n",n,label);
  };
  constexpr int modes[]{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
  for(unsigned n=0;n<60000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);std::fesetround(modes[n%4]);
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);for(size_t j=0;j<sizeof positionHeap;++j)raw[j]=uint8_t(rng());
    for(size_t j=0;j<0x18;++j)registry[j]=uint8_t(rng());
    const unsigned route=n%6;const uint64_t key=rng();const uint32_t count=n%11==0?0:n%7==0?1:7;
    auto* buckets=positionHeap.storage[0];std::memset(buckets,0,7*8);
    for(unsigned i=0;i<3;++i) {
      ConstructAudioVoiceContext(std::span<uint8_t,0x68>(positionHeap.owners[i],0x68),key+i,voiceVtable);
      Put(positionHeap.owners[i],8,n%13?positionHeap.emitters[i]:nullptr);
      Put(positionHeap.owners[i],0x18,n%5?positionHeap.listeners[i]:nullptr);
      Put(positionHeap.emitters[i],0x70,static_cast<uint8_t*>(nullptr));
      if(count&&i<n%4) {
        const uint32_t index=FixtureEmitterHash(positionHeap.emitters[i])%count;
        Put(positionHeap.emitters[i],0x70,Get<uint8_t*>(buckets,index*8));Put(buckets,index*8,positionHeap.emitters[i]);
      }
      Put(positionHeap.nodes[i],0,static_cast<uint8_t*>(nullptr));Put(positionHeap.nodes[i],8,key+uint64_t(i+1)*0x100000000ull);
      Put(positionHeap.nodes[i],0x10,positionHeap.owners[i]);
    }
    Put(registry.data(),0,buckets);Put(registry.data(),8,count);Put(registry.data(),0xc,7u);
    Put(registry.data(),0x10,n%9?n%4:UINT32_MAX);
    for(auto& bucket:positionHeap.buckets)bucket=nullptr;
    positionHeap.buckets[uint32_t(key)%7]=positionHeap.nodes[0];Put(positionHeap.nodes[0],0,positionHeap.nodes[1]);Put(positionHeap.nodes[1],0,positionHeap.nodes[2]);
    if(n%17)Put(positionHeap.nodes[1],8,key);
    Put(positionHeap.registry,0x28,positionHeap.buckets);Put(positionHeap.registry,0x30,n%19?7u:0u);
    const uint32_t references[]{0,1,2,UINT32_MAX};
    Put(positionHeap.owners[1],0x60,references[(n/6)%4]);Put(positionHeap.owners[1],0x64,uint8_t(n%7!=0));
    activeEmitterEnv.compose=route==4;activeEmitterEnv.fail=n%23==0;activeEmitterEnv.mutation=uint32_t(rng())&63;
    if(route==3)o.exe.patch_jump(0x4d8ba20,reinterpret_cast<void*>(&ReviveActiveEmitter));
    else std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4d8ba20),reviveOriginal.data(),12);
    const uint32_t bounds[]{0,28,29,53,97,1610612741u,UINT32_MAX};const uint32_t minimum=bounds[(n/6)%7];
    const auto before=positionHeap;std::array<uint8_t,0x18> beforeRegistry;std::memcpy(beforeRegistry.data(),registry.data(),0x18);
    activeEmitterEnv.calls.clear();activeEmitterEnv.allocations=activeEmitterEnv.frees=activeEmitterEnv.revives=0;
    uint32_t want=0,got=0;uint8_t *wantPointer=nullptr,*gotPointer=nullptr;
    if(route==0)want=grow(registry.data(),minimum);
    else if(route==1)want=add(nullptr,positionHeap.owners[1]);
    else if(route==2)retire(nullptr,positionHeap.owners[1]);
    else if(route<5)wantPointer=retain(positionHeap.registry,key);
    else {want=add(nullptr,positionHeap.owners[1]);retire(nullptr,positionHeap.owners[1]);}
    const auto expected=positionHeap;const auto calls=activeEmitterEnv.calls;
    std::array<uint8_t,0x18> expectedRegistry;std::memcpy(expectedRegistry.data(),registry.data(),0x18);
    allocations+=activeEmitterEnv.allocations;frees+=activeEmitterEnv.frees;revives+=activeEmitterEnv.revives;
    if(route==3||route==4) {if(wantPointer)++found;else ++missing;}
    const uint32_t delta=Get<uint32_t>(registry.data(),0x10)-Get<uint32_t>(beforeRegistry.data(),0x10);
    if((route==1||route==4)&&delta)++inserted;
    if(route==2&&delta)++removed;
    if((route==2||route==5)&&Get<uint16_t>(positionHeap.listeners[1],0x48)==0&&Get<uint16_t>(before.listeners[1],0x48)!=0)++zeroed;
    positionHeap=before;std::memcpy(registry.data(),beforeRegistry.data(),0x18);activeEmitterEnv.calls.clear();
    auto context=std::span<const uint8_t,0x20>(positionHeap.owners[1],0x20);
    if(route==0)got=GrowActiveAudioEmitterRegistry(registry.first<0x10>(),minimum,activeEmitterEnv);
    else if(route==1)got=AddActiveAudioEmitter(registry,context,activeEmitterEnv);
    else if(route==2)RetireActiveAudioEmitter(registry,context);
    else if(route<5)gotPointer=RetainAudioObject(std::span<const uint8_t,0x38>(positionHeap.registry,0x38),key,activeEmitterEnv);
    else {got=AddActiveAudioEmitter(registry,context,activeEmitterEnv);RetireActiveAudioEmitter(registry,context);}
    check(want==got&&wantPointer==gotPointer,n,"result");
    check(std::memcmp(&positionHeap,&expected,sizeof expected)==0&&std::memcmp(registry.data(),expectedRegistry.data(),0x18)==0,n,"whole heap/actual registry");
    check(activeEmitterEnv.calls==calls,n,"required services/order");
  }
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4d8ba20),reviveOriginal.data(),12);
  activeEmitterFixture=false;std::fesetround(FE_TONEAREST);
  check(allocations&&frees&&revives&&found&&missing&&inserted&&removed&&zeroed,60000,"coverage");
  std::printf("active-emitter:60000 original grow/add/retire/retain/composed callers/%zu allocations/%zu frees/%zu controlledrevives/%zu found/%zu missing/%zu changedadd/%zu changedretire/%zu zeroed/%zu added checks/%zu mismatches\n",
              allocations,frees,revives,found,missing,inserted,removed,zeroed,checks,bad);
  return {checks,bad};
}
struct EmitterAllocationEnv : AudioEmitterAllocationEnv {
  std::vector<PositionCall> calls;
  uint32_t mutation=0;
  size_t p0=0,p4=0,p5=0,scalar=0,arrays=0;
  uint64_t replacementCount=0;
  void Log(uint32_t kind,uint64_t argument) {
    calls.push_back({kind,argument,Hash(&positionHeap,sizeof positionHeap)^Hash(positionClasses[0]->list.data(),0x18)});
  }
  void FreePositionResource(uint32_t pool,uint8_t* resource) override {
    if(pool!=0&&pool!=4&&pool!=5)std::abort();
    Log(90+pool,reinterpret_cast<uint64_t>(resource));
    if(pool==0)++p0;else if(pool==4)++p4;else ++p5;
    if(mutation&1)Put(positionHeap.input,0,replacementCount);
    if(pool==5&&(mutation&2)) {
      const auto index=(reinterpret_cast<uintptr_t>(resource)-reinterpret_cast<uintptr_t>(positionHeap.storage[1]))/0x80;
      if(index>=6)std::abort();
      auto* component=positionHeap.input+0x10+index*0x80;
      if(Get<uint8_t*>(component,0x28))Put(component,0x30,3u);
    }
    if(pool==0&&(mutation&4)&&resource>=positionHeap.storage[2]+0x300&&resource<positionHeap.storage[2]+0x420) {
      const auto index=(reinterpret_cast<uintptr_t>(resource)-reinterpret_cast<uintptr_t>(positionHeap.storage[2]+0x300))/(3*0x10);
      Put(positionHeap.input+0x10+index*0x80,0x30,1u);
    }
  }
  void DeleteEmitterAllocation(uint8_t* allocation,uint64_t bytes,bool array) override {
    if(allocation!=positionHeap.input+(array?0:0x10))std::abort();
    Log(array?97:96,bytes);if(array)++arrays;else ++scalar;
    if(mutation&8)Put(positionHeap.input,8,Get<uint64_t>(positionHeap.input,8)^0x8000000000000000ull);
  }
  void RemoveDistanceProbe(uint8_t*,uint64_t) override {std::abort();}
  void RefreshRemovedListener(uint64_t) override {std::abort();}
  void DeleteListenerAllocation(uint8_t*,uint64_t) override {std::abort();}
  void RetireVoiceContext(uint8_t*) override {std::abort();}
  void DestroyVoiceContext(uint8_t*,uint32_t) override {std::abort();}
  void FreeVoiceContext(uint8_t*) override {std::abort();}
} emitterAllocationEnv;
void FreeEmitterAllocationResource(uint32_t pool,uint8_t* resource) {emitterAllocationEnv.FreePositionResource(pool,resource);}
MSABI void DeleteEmitterScalar(uint8_t* allocation,uint64_t bytes) {emitterAllocationEnv.DeleteEmitterAllocation(allocation,bytes,false);}
MSABI void DeleteEmitterArray(uint8_t* allocation,uint64_t bytes) {emitterAllocationEnv.DeleteEmitterAllocation(allocation,bytes,true);}
std::pair<size_t,size_t> EmitterAllocations(ts::Oracle& o) {
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4df03c0),emitterDestroyOriginal.data(),12);
  o.exe.patch_jump(0x50672ac,reinterpret_cast<void*>(&DeleteEmitterScalar));
  o.exe.patch_jump(0x5067c4c,reinterpret_cast<void*>(&DeleteEmitterArray));
  const auto native=o.fn<MSABI uint8_t*(*)(void*,uint32_t)>(0x4df03c0);
  const auto* destroyedVtable=reinterpret_cast<void*>(o.exe.base+0x8c182a0);
  const auto context=*positionClasses[0];auto* list=context.list.data();
  std::mt19937_64 rng(0xdf03c0);
  size_t checks=0,bad=0,p0=0,p4=0,p5=0,scalar=0,arrays=0,emptyArrays=0,components=0,liveSizes=0;
  emitterAllocationFixture=true;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("emitter-allocation case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<40000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);for(size_t j=0;j<sizeof positionHeap;++j)raw[j]=uint8_t(rng());
    std::memset(list,0,0x18);if(n%11==0)Put(list,0,UINT32_MAX);
    const uint32_t flags=(uint32_t(rng())&~7u)|(n%8);
    const uint64_t count=flags&2?(n/8)%7:1;
    auto* records=positionHeap.input+0x10;Put(positionHeap.input,0,count);
    for(unsigned i=0;i<count;++i) {
      auto* component=records+i*0x80;
      ConstructEmitterComponent(std::span<uint8_t,0x80>(component,0x80),context);
      Put(component,0x40,n&8?positionHeap.storage[2]+i*0x40:nullptr);
      Put(component,0x60,n&16?component+0x50:n&32?positionHeap.storage[2]+0x180+i*0x20:nullptr);
      Put(component,0x20,n&64?positionHeap.storage[1]+i*0x80:nullptr);
      Put(component,0x38,uint16_t(n&64?2:0));
      auto* metadata=positionHeap.storage[0]+i*0x80;
      Put(component,0x28,n&128?metadata:nullptr);Put(component,0x30,n&128?2u:0u);Put(component,0x34,3u);
      for(unsigned j=0;j<3;++j) {
        Put(metadata,j*0x18+8,positionHeap.storage[2]+0x300+(i*3+j)*0x10);
        Put(metadata,j*0x18+0x10,2u);Put(metadata,j*0x18+0x14,2u);
      }
    }
    emitterAllocationEnv.mutation=uint32_t(rng())&15;
    emitterAllocationEnv.replacementCount=n%3==0?UINT64_MAX:n%3==1?0:6;
    const auto before=positionHeap;std::array<uint8_t,0x18> beforeList;std::memcpy(beforeList.data(),list,0x18);
    emitterAllocationEnv.calls.clear();emitterAllocationEnv.p0=emitterAllocationEnv.p4=emitterAllocationEnv.p5=emitterAllocationEnv.scalar=emitterAllocationEnv.arrays=0;
    auto* want=native(records,flags);const auto expected=positionHeap;const auto calls=emitterAllocationEnv.calls;
    std::array<uint8_t,0x18> expectedList;std::memcpy(expectedList.data(),list,0x18);
    p0+=emitterAllocationEnv.p0;p4+=emitterAllocationEnv.p4;p5+=emitterAllocationEnv.p5;
    scalar+=emitterAllocationEnv.scalar;arrays+=emitterAllocationEnv.arrays;components+=count;
    emptyArrays+=(flags&2)&&!count;
    liveSizes+=(flags&3)==3&&emitterAllocationEnv.arrays&&Get<uint64_t>(positionHeap.input,0)!=count;
    positionHeap=before;std::memcpy(list,beforeList.data(),0x18);emitterAllocationEnv.calls.clear();
    auto* got=DestroyEmitterPositionAllocation(records,flags,context,destroyedVtable,emitterAllocationEnv);
    check(want==got,n,"result");
    check(std::memcmp(&positionHeap,&expected,sizeof expected)==0&&std::memcmp(list,expectedList.data(),0x18)==0,n,"whole heap/class root");
    check(emitterAllocationEnv.calls==calls,n,"required services/order");
  }
  emitterAllocationFixture=false;
  check(p0&&p4&&p5&&scalar&&arrays&&emptyArrays&&components&&liveSizes,40000,"coverage");
  std::printf("emitter-allocation:40000 original scalar/array callers/%zu components/%zu pool0/%zu pool4/%zu pool5/%zu scalarCpp/%zu arrayCpp/%zu emptyarrays/%zu livedeletesizes/%zu added checks/%zu mismatches\n",
              components,p0,p4,p5,scalar,arrays,emptyArrays,liveSizes,checks,bad);
  return {checks,bad};
}
struct PositionDirtyHeap {
  alignas(16) uint8_t keys[2][0x20];
  alignas(16) uint8_t buffers[5][0x200];
} positionDirtyHeap;
struct PositionDirtyEnv : AudioPositionDirtyEnv {
  std::vector<PositionCall> calls;
  uint8_t* record=positionDirtyHeap.keys[0];
  uint8_t* source=positionDirtyHeap.keys[1];
  bool composition=false;
  uint32_t mutation=0;
  bool fail=false,alias=false;
  size_t allocations=0,reallocations=0,frees=0;
  void Log(uint32_t kind,uint64_t argument) {
    const PositionCall call{kind,argument,Hash(&positionDirtyHeap,sizeof positionDirtyHeap)^
      (composition?Hash(record,0x20)^Hash(&positionHeap,sizeof positionHeap):0)};
    calls.push_back(call);if(positionTrace)positionTrace->push_back(call);
  }
  void Mutate() {
    if(mutation&1)Put(record,0x18,0u);
    if(mutation&2)Put(record,0x1c,1u);
    if(mutation&4)Put(record,0x10,positionDirtyHeap.buffers[3]);
    if(mutation&8)Put(source,0x18,0u);
  }
  uint8_t* Result(uint8_t* current,uint64_t bytes) {
    if(bytes>0x200)std::abort();
    Mutate();if(fail)return nullptr;
    auto* result=current&&alias?current:positionDirtyHeap.buffers[2];
    if(current&&result!=current)std::memmove(result,current,0x200);
    return result;
  }
  uint8_t* AllocateDirtyKeys(uint64_t bytes) override {
    ++allocations;Log(100,bytes);return Result(nullptr,bytes);
  }
  uint8_t* ReallocateDirtyKeys(uint8_t* current,uint64_t bytes) override {
    ++reallocations;Log(101,bytes^reinterpret_cast<uint64_t>(current));return Result(current,bytes);
  }
  void FreeDirtyKeys(uint8_t* current) override {
    ++frees;Log(102,reinterpret_cast<uint64_t>(current));Mutate();
  }
} positionDirtyEnv;
void FreePositionDirtyKeys(uint32_t pool,uint8_t* resource) {
  if(pool!=4)std::abort();positionDirtyEnv.FreeDirtyKeys(resource);
}
MSABI uint8_t* AllocatePositionDirtyKeys(uint32_t pool,uint64_t bytes,uint32_t alignment) {
  if(pool!=4||alignment!=16)std::abort();return positionDirtyEnv.AllocateDirtyKeys(bytes);
}
MSABI uint8_t* ReallocatePositionDirtyKeys(uint32_t pool,uint8_t* current,uint64_t bytes,uint32_t alignment) {
  if(pool!=4||alignment!=16)std::abort();return positionDirtyEnv.ReallocateDirtyKeys(current,bytes);
}
std::pair<size_t,size_t> PositionDirtyKeys(ts::Oracle& o) {
  o.exe.set_import("vcruntime140.dll!memmove",o.crt<const void*>("memmove"));
  o.exe.set_import("vcruntime140.dll!memcpy",o.crt<const void*>("memcpy"));
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4defb10),emitterRefreshOriginal.data(),12);
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x4d869d0),listenerRefreshOriginal.data(),12);
  o.exe.patch_jump(0x4cec970,reinterpret_cast<void*>(&AllocatePositionDirtyKeys));
  o.exe.patch_jump(0x4cec9a0,reinterpret_cast<void*>(&ReallocatePositionDirtyKeys));
  const auto find=o.fn<MSABI uint64_t*(*)(void*,uint64_t,bool*)>(0x4d7ee20);
  const auto grow=o.fn<MSABI bool(*)(void*,uint32_t)>(0x4d80980);
  const auto mark=o.fn<MSABI uint64_t*(*)(void*,uint64_t,bool*)>(0x4d869d0);
  const auto merge=o.fn<MSABI bool(*)(void*,const void*)>(0x4defb10);
  std::mt19937_64 rng(0xdefb10);
  size_t checks=0,bad=0,allocations=0,reallocations=0,frees=0,failed=0,duplicates=0,inlines=0,wraps=0,aliases=0;
  dirtyKeysFixture=true;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("position-dirty-keys case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<100000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&positionDirtyHeap);
    for(size_t i=0;i<sizeof positionDirtyHeap;++i)raw[i]=uint8_t(rng());
    const unsigned mode=n%4;
    for(unsigned i=0;i<2;++i) {
      auto* record=positionDirtyHeap.keys[i];uint32_t count=uint32_t(rng()%13),capacity=count+uint32_t(rng()%3);
      if(n%7==i) {count=n%2;capacity=count;}
      auto* data=capacity<=1?record:positionDirtyHeap.buffers[i];
      if(!capacity&&(n&8))data=nullptr;
      Put(record,0x10,data);Put(record,0x18,count);Put(record,0x1c,capacity);
      for(unsigned j=0;j<count;++j)Put(data,j*8,uint64_t(j*3+i+(n%3)));
      if(!i)std::memcpy(positionDirtyHeap.buffers[3],data?data:record,count*8);
    }
    auto* record=positionDirtyHeap.keys[0];
    if(mode==1&&n%29==0) {Put(record,0x1c,UINT32_MAX);Put(record,0x18,0u);++wraps;}
    const auto* source=mode==3&&n%11==0?record:positionDirtyHeap.keys[1];aliases+=source==record&&mode==3;
    const uint64_t key=n%5==0?UINT64_MAX:uint64_t(rng()%43);
    const uint32_t additional=mode==1&&n%29==0?1:uint32_t(rng()%7);
    positionDirtyEnv.fail=n%13==0;positionDirtyEnv.alias=n&16;positionDirtyEnv.mutation=uint32_t(rng())&15;
    if(mode==1&&n%29==0)positionDirtyEnv.mutation=0;
    positionDirtyEnv.calls.clear();positionDirtyEnv.allocations=positionDirtyEnv.reallocations=positionDirtyEnv.frees=0;
    const auto before=positionDirtyHeap;bool nativeFound=n&2,portedFound=nativeFound;
    uintptr_t want=0,got=0;
    if(mode==0)want=reinterpret_cast<uintptr_t>(find(record,key,&nativeFound));
    else if(mode==1)want=grow(record,additional);
    else if(mode==2)want=reinterpret_cast<uintptr_t>(mark(record,key,&nativeFound));
    else want=merge(record,source);
    const auto expected=positionDirtyHeap;const auto calls=positionDirtyEnv.calls;
    allocations+=positionDirtyEnv.allocations;reallocations+=positionDirtyEnv.reallocations;frees+=positionDirtyEnv.frees;
    failed+=positionDirtyEnv.fail&&!calls.empty();duplicates+=mode==2&&nativeFound;
    inlines+=Get<uint8_t*>(record,0x10)==record;
    positionDirtyHeap=before;positionDirtyEnv.calls.clear();
    if(mode==0)got=reinterpret_cast<uintptr_t>(FindAudioPositionDirtyKey(AudioPositionDirtyKeys(record,0x20),key,portedFound));
    else if(mode==1)got=GrowAudioPositionDirtyKeys(AudioPositionDirtyKeys(record,0x20),additional,positionDirtyEnv);
    else if(mode==2)got=reinterpret_cast<uintptr_t>(MarkAudioListenerPositionDirty(AudioPositionDirtyKeys(record,0x20),key,portedFound,positionDirtyEnv));
    else got=MergeAudioEmitterPositionDirtyKeys(AudioPositionDirtyKeys(record,0x20),std::span<const uint8_t,0x20>(source,0x20),positionDirtyEnv);
    check(want==got&&nativeFound==portedFound,n,"result/found");
    check(std::memcmp(&positionDirtyHeap,&expected,sizeof expected)==0,n,"whole heap/keys");
    check(positionDirtyEnv.calls==calls,n,"required services/order");
  }
  dirtyKeysFixture=false;
  check(allocations&&reallocations&&frees&&failed&&duplicates&&inlines&&wraps&&aliases,100000,"coverage");
  std::printf("position-dirty-keys:100000 original find/grow/listener/emitter callers/%zu allocations/%zu reallocations/%zu frees/%zu failureinputs/%zu duplicates/%zu inlines/%zu wraps/%zu aliases/%zu added checks/%zu mismatches\n",
              allocations,reallocations,frees,failed,duplicates,inlines,wraps,aliases,checks,bad);
  return {checks,bad};
}

struct PositionDirtyUpdateEnv : AudioObjectPositionEnv {
  uint8_t* AcquireEmitter(uint8_t* object) override {return positionEnv.AcquireEmitter(object);}
  uint8_t* AcquireListener(uint8_t* object) override {return positionEnv.AcquireListener(object);}
  uint8_t* AllocatePositions(uint64_t bytes) override {return positionEnv.AllocatePositions(bytes);}
  void FreePositions(uint8_t* positions) override {positionEnv.FreePositions(positions);}
  void RefreshEmitter(uint8_t* subscriptions) override {
    MergeAudioEmitterPositionDirtyKeys(AudioPositionDirtyKeys(positionDirtyEnv.record,0x20),
        std::span<const uint8_t,0x20>(subscriptions,0x20),positionDirtyEnv);
  }
  void RefreshListener(uint64_t object) override {
    bool found=false;MarkAudioListenerPositionDirty(AudioPositionDirtyKeys(positionDirtyEnv.record,0x20),object,found,positionDirtyEnv);
  }
} positionDirtyUpdateEnv;
std::pair<size_t,size_t> PositionDirtyUpdates(ts::Oracle& o) {
  const auto emitter=o.fn<MSABI void(*)(void*,const void*,uint32_t,uint8_t)>(0x4df0f30);
  const auto listener=o.fn<MSABI uint32_t(*)(void*,const SoundPosition*)>(0x4dbbb40);
  const auto object=o.fn<MSABI uint32_t(*)(void*,uint64_t,const void*,uint32_t,uint8_t,uint8_t)>(0x4ddc440);
  auto* dirty=reinterpret_cast<uint8_t*>(o.exe.base+0xc2ea560);std::array<uint8_t,0x20> originalDirty;
  std::memcpy(originalDirty.data(),dirty,0x20);
  std::mt19937_64 rng(0xc2ea560);
  size_t checks=0,bad=0,allocations=0,reallocations=0,frees=0,changed=0,positionAllocations=0,positionFrees=0,missing=0;
  positionDirtyEnv.record=dirty;positionDirtyEnv.composition=true;dirtyKeysFixture=true;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("position-dirty-update case%u %s differs\n",n,label);
  };
  std::vector<PositionCall> trace;positionTrace=&trace;
  for(unsigned n=0;n<30000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&positionHeap);for(size_t i=0;i<sizeof positionHeap;++i)raw[i]=uint8_t(rng());
    raw=reinterpret_cast<uint8_t*>(&positionDirtyHeap);for(size_t i=0;i<sizeof positionDirtyHeap;++i)raw[i]=uint8_t(rng());
    for(auto& bucket:positionHeap.buckets)bucket=nullptr;
    auto* owner=positionHeap.owners[0];auto* component=positionHeap.emitters[0];auto* ear=positionHeap.listeners[0];
    const uint64_t key=rng()%23;const uint32_t count=uint32_t(rng()%9),mode=n%3;const uint8_t flags=n%4,type=uint8_t(rng());
    Put(owner,8,component);Put(owner,0x20,ear);Put(owner,0x58,key);Put(component,8,owner);Put(ear,8,owner);
    Put(component,0x20,positionHeap.storage[0]);Put(component,0x38,uint16_t(rng()%10));
    auto* subscriptions=component+0x50;positionDirtyEnv.source=subscriptions;
    const uint32_t subscribed=uint32_t(rng()%9);Put(subscriptions,0x10,positionDirtyHeap.buffers[1]);
    Put(subscriptions,0x18,subscribed);Put(subscriptions,0x1c,9u);
    for(unsigned i=0;i<subscribed;++i)Put(positionDirtyHeap.buffers[1],i*8,uint64_t(i*3+(n%3)));
    const uint32_t dirtyCount=uint32_t(rng()%9),capacity=dirtyCount+uint32_t(rng()%3);
    auto* data=capacity<=1?dirty:positionDirtyHeap.buffers[0];
    for(unsigned i=0;i<0x20;++i)dirty[i]=uint8_t(rng());
    if(!capacity&&(n&8))data=nullptr;
    Put(dirty,0x10,data);Put(dirty,0x18,dirtyCount);Put(dirty,0x1c,capacity);
    for(unsigned i=0;i<dirtyCount;++i)Put(data,i*8,uint64_t(i*3+(n%5)));
    std::memcpy(positionDirtyHeap.buffers[3],data?data:dirty,dirtyCount*8);
    Put(positionHeap.registry,0x28,positionHeap.buckets);Put(positionHeap.registry,0x30,7u);
    Put(positionHeap.nodes[0],0,static_cast<uint8_t*>(nullptr));Put(positionHeap.nodes[0],8,key);
    Put(positionHeap.nodes[0],0x10,owner);
    if(n%13)positionHeap.buckets[uint32_t(key)%7]=positionHeap.nodes[0];
    positionEnv.emitter=component;positionEnv.mutation=uint32_t(rng())&24;positionEnv.allocation=1;positionEnv.fail=n%17==0;
    positionEnv.calls.clear();positionEnv.allocs=positionEnv.frees=0;
    positionDirtyEnv.mutation=uint32_t(rng())&15;positionDirtyEnv.alias=n&16;positionDirtyEnv.fail=n%11==0;
    positionDirtyEnv.calls.clear();positionDirtyEnv.allocations=positionDirtyEnv.reallocations=positionDirtyEnv.frees=0;
    const auto before=positionHeap;const auto beforeKeys=positionDirtyHeap;std::array<uint8_t,0x20> beforeDirty;
    std::memcpy(beforeDirty.data(),dirty,0x20);trace.clear();uint32_t want=1,got=1;
    if(mode==0)emitter(component,positionHeap.input,count,type);
    else if(mode==1)want=listener(ear,reinterpret_cast<const SoundPosition*>(positionHeap.input));
    else want=object(positionHeap.registry,key,positionHeap.input,count,type,flags);
    const auto expected=positionHeap;const auto expectedKeys=positionDirtyHeap;const auto calls=trace;
    std::array<uint8_t,0x20> expectedDirty;std::memcpy(expectedDirty.data(),dirty,0x20);
    allocations+=positionDirtyEnv.allocations;reallocations+=positionDirtyEnv.reallocations;frees+=positionDirtyEnv.frees;
    changed+=std::memcmp(beforeDirty.data(),dirty,0x20)!=0;positionAllocations+=positionEnv.allocs;positionFrees+=positionEnv.frees;missing+=want==2;
    positionHeap=before;positionDirtyHeap=beforeKeys;std::memcpy(dirty,beforeDirty.data(),0x20);trace.clear();
    if(mode==0)UpdateEmitterPositions(std::span<uint8_t,0x80>(component,0x80),positionHeap.input,count,type,positionDirtyUpdateEnv);
    else if(mode==1)got=UpdateListenerPosition(std::span<uint8_t,0xa0>(ear,0xa0),reinterpret_cast<const SoundPosition*>(positionHeap.input),positionDirtyUpdateEnv);
    else got=UpdateAudioObjectPositions(std::span<uint8_t,0x38>(positionHeap.registry,0x38),key,positionHeap.input,count,type,flags,positionDirtyUpdateEnv);
    check(want==got,n,"result");
    check(std::memcmp(&positionHeap,&expected,sizeof expected)==0&&std::memcmp(&positionDirtyHeap,&expectedKeys,sizeof expectedKeys)==0&&std::memcmp(dirty,expectedDirty.data(),0x20)==0,n,"whole heap/global");
    check(trace==calls,n,"required services/order");
  }
  positionTrace=nullptr;positionDirtyEnv.record=positionDirtyHeap.keys[0];positionDirtyEnv.source=positionDirtyHeap.keys[1];
  positionDirtyEnv.composition=false;dirtyKeysFixture=false;std::memcpy(dirty,originalDirty.data(),0x20);
  check(allocations&&reallocations&&frees&&changed&&positionAllocations&&positionFrees&&missing,30000,"coverage");
  std::printf("position-dirty-update:30000 original emitter/listener/registry roots/%zu allocations/%zu reallocations/%zu frees/%zu dirtychanges/%zu positionallocations/%zu positionfrees/%zu missing/%zu added checks/%zu mismatches\n",
              allocations,reallocations,frees,changed,positionAllocations,positionFrees,missing,checks,bad);
  return {checks,bad};
}

}
int main() {
  auto& o = ts::Oracle::get();
  const auto setListener = o.fn<MSABI void (*)(void*, const SoundPosition*)>(0x4dbbbf0);
  const auto position = o.fn<MSABI float (*)(const void*, const void*, void*)>(0x4db82a0);
  const auto angles = o.fn<MSABI void (*)(const void*, const void*, float*, float*)>(0x4dba790);
  const auto prepare = o.fn<MSABI void (*)(const SpatialFrame*, uint32_t, const AttenuationRay* const*, bool,
                                           uint8_t, const void*, void*, void*, SpatialFrame*)>(0x4db7870);
  const auto buildCurve = o.fn<MSABI void (*)(void*, const GraphPoint*, uint32_t, uint32_t)>(0x4cf39e0);
  const auto select = o.fn<MSABI uint32_t (*)(const void*, const void*, const AttenuationRay**, float*, float*, uint32_t*)>(0x4dbaa70);
  const auto spread = o.fn<MSABI void (*)(uint32_t, float, float, const AttenuationRay**, float*)>(0x4db85c0);
  const auto parameters = o.fn<MSABI void (*)(const void*, const void*, const void*, float, float)>(0x4df7d60);
  o.exe.patch_jump(0x4da2e40, (const void*)&SetBuiltin);
  std::mt19937_64 rng(0x82a0);
  const auto real = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
  size_t checks = 0, bad = 0;
  const auto check = [&](const void* a, const void* b, size_t bytes, unsigned n, const char* what) {
    ++checks;
    if (std::memcmp(a, b, bytes)) {
      if (bad++ < 12) {
        std::printf("case %u %s", n, what);
        for (size_t i = 0; i + 4 <= bytes; i += 4)
          if (Get<uint32_t>(a, i) != Get<uint32_t>(b, i))
            std::printf(" +%zx:%08x/%08x", i, Get<uint32_t>(a, i), Get<uint32_t>(b, i));
        std::puts("");
      }
    }
  };
  const auto oldCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned n = 0; n < 200000; ++n) {
      AudioListener l;
      SoundPosition p;
      for (unsigned i = 0; i < 3; ++i) {
        l.position[i] = double(real(-1e6f, 1e6f));
        p.position[i] = l.position[i] + double(real(-1e3f, 1e3f));
        l.front[i] = real(-1.1f, 1.1f);
        p.front[i] = real(-1.1f, 1.1f);
        p.up[i] = real(-1, 1);
        for (unsigned j = 0; j < 3; ++j) l.basis[i][j] = real(-1, 1);
      }
      // Coincident, axes, signed zero/subnormals, nonorthogonal matrices and clamping endpoints.
      if (n % 8 < 4) {
        l.basis = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        p.position = l.position;
        if (n % 8) p.position[n % 8 - 1] += (n & 16) ? 10.0 : -10.0;
      }
      if (n % 17 == 0) {
        l.position = {};
        for (unsigned i = 0; i < 3; ++i)
          p.position[i] = double(std::bit_cast<float>(uint32_t(rng() & 0x807fffff)));
      }
      if (n % 19 == 0) p.front[n % 3] = std::bit_cast<float>(0x7fc12345u);
      l.scaling = n % 7 == 0 ? 0 : real(0.01f, 100);
      const float emitterScaling = real(0.01f, 100);
      const bool same = rng() & 1;
      l.distanceProbe = rng() & 1;
      if (rng() & 1) l.probePosition = std::array<double, 3>{real(-100, 100), real(-100, 100), real(-100, 100)};
      std::array<uint8_t, 0xa0> listener{};
      std::array<uint8_t, 0x80> emitter{}, owner{}, emitterOwner{}, probeOwner{};
      std::array<uint8_t, 0x20> probe{};
      SoundPosition probePos{};
      Put(listener.data(), 8, owner.data());
      Put(owner.data(), 0x58, uint64_t(123));
      Put(emitter.data(), 8, emitterOwner.data());
      Put(emitterOwner.data(), 0x58, uint64_t(same ? 123 : 456));
      Put(emitter.data(), 0x78, emitterScaling);
      std::memcpy(listener.data() + 0x78, l.position.data(), 24);
      std::memcpy(listener.data() + 0x60, l.front.data(), 12);
      std::memcpy(listener.data() + 0x3c, l.basis.data(), 36);
      Put(listener.data(), 0x90, l.scaling);
      if (l.distanceProbe) {
        Put(listener.data(), 0x98, probe.data());
        Put(probe.data(), 8, probeOwner.data());
        Put(probeOwner.data(), 0x38, uint16_t(l.probePosition.has_value()));
        probePos.position = l.probePosition.value_or(l.position);
        Put(probeOwner.data(), 0x20, &probePos);
      }
      if (n % 2 == 0) {
        SoundPosition transform;
        transform.position = l.position;
        transform.front = l.front;
        transform.up = l.basis[1];
        setListener(listener.data(), &transform);
        SetListenerPosition(l, transform);
        check(listener.data() + 0x3c, l.basis.data(), 36, n, "listener basis");
        check(listener.data() + 0x60, l.front.data(), 12, n, "listener front");
        check(listener.data() + 0x78, l.position.data(), 24, n, "listener position");
      }
      AttenuationRay a, b;
      auto* bytes = reinterpret_cast<uint8_t*>(&a);
      for (unsigned i = 0; i < sizeof a; ++i) bytes[i] = uint8_t(rng());
      std::memcpy(a.geometry, &p, sizeof p);
      b = a;
      const float want = position(listener.data(), emitter.data(), &a);
      const float got = PositionRay(l, emitterScaling, same, b);
      check(&want, &got, 4, n, "distance");
      check(&a, &b, sizeof a, n, "ray");
      std::array<float, 2> aa{};
      angles(listener.data(), &a, &aa[0], &aa[1]);
      const auto bb = ListenerAngles(l, b);
      check(aa.data(), bb.data(), 8, n, "angles");
      std::array<uint8_t, 0x50> obj{};
      const uint64_t id = rng();
      const uint16_t mask = uint16_t(n % 1024);
      Put(obj.data(), 8, id);
      Put(obj.data(), 0x48, mask);
      const float speed = real(-100, 100), extra = real(-1, 1);
      nativeEnv.calls.clear();
      parameters(obj.data(), &a, listener.data(), speed, extra);
      Env portEnv;
      PositionParameters(id, mask, l, b, speed, extra, portEnv);
      ++checks;
      if (nativeEnv.calls != portEnv.calls) {
        if (bad++ < 12) std::printf("case %u dispatch differs\n", n);
      }
    }
    Put(reinterpret_cast<void*>(o.exe.base + 0xaaaf1c8), 0, std::bit_cast<float>(0x37800000u));
    for (unsigned n = 0; n < 100000; ++n) {
      const uint32_t count = uint32_t(rng() % 17);
      const uint64_t key = rng() % 4;
      const uint32_t route = rng() % 5;
      const float reference = n % 3 ? real(-0.01f, 2) : std::bit_cast<float>(uint32_t(rng()));
      std::vector<AttenuationRay> rays(count);
      for (auto& ray : rays) {
        auto* bytes = reinterpret_cast<uint8_t*>(&ray);
        for (unsigned i = 0; i < sizeof ray; ++i) bytes[i] = uint8_t(rng());
        Put(&ray, 0x80, uint64_t(rng() % 4));
        if (n % 3) {
          ray.dry = real(-1, 2); ray.gameAux = real(-1, 2); ray.userAux = real(-1, 2);
          Put(&ray, 0x64, real(-1, 1));
          Put(&ray, 0x8c, real(-100, 200)); Put(&ray, 0x90, real(-100, 200));
        }
      }
      std::array<uint8_t, 0x1b0> context{};
      std::array<uint8_t, 0x10> array{};
      Put(context.data(), 0x14, reference); Put(context.data(), 0x180, key);
      Put(context.data(), 0x1a4, route);
      Put(array.data(), 0, rays.data()); Put(array.data(), 8, count);
      std::array<const AttenuationRay*, 17> selected{};
      std::array<float, 17> gains{};
      float minimum = 9;
      uint32_t minimumIndex = 50;
      const uint32_t size = select(context.data(), array.data(), selected.data(), gains.data(), &minimum, &minimumIndex);
      auto got = SelectListenerRays(rays, key, route, reference, std::bit_cast<float>(0x37800000u));
      const uint32_t portSize = uint32_t(got.rays.size());
      check(&size, &portSize, 4, n, "selected count");
      check(&minimum, &got.minimum, 4, n, "selected minimum");
      check(&minimumIndex, &got.minimumIndex, 4, n, "selected minimum index");
      for (unsigned i = 0; i < std::min(size, portSize); ++i) {
        check(&selected[i], &got.rays[i].ray, sizeof(void*), n, "selected ray");
        check(&gains[i], &got.rays[i].gain, 4, n, "selected gain");
      }
      const float baseSpread = n % 3 ? real(-100, 200) : std::bit_cast<float>(uint32_t(rng()));
      const float baseFocus = n % 3 ? real(-100, 200) : std::bit_cast<float>(uint32_t(rng()));
      spread(size, baseSpread, baseFocus, selected.data(), gains.data());
      NormalizeRaySpread(baseSpread, baseFocus, got.rays);
      for (unsigned i = 0; i < std::min(size, portSize); ++i)
        check(&gains[i], &got.rays[i].gain, 4, n, "spread gain");
    }
    for (unsigned n = 0; n < 50000; ++n) {
      AudioListener l;
      SoundPosition listenerPos;
      for (unsigned j = 0; j < 3; ++j) {
        listenerPos.front[j] = real(-1, 1); listenerPos.up[j] = real(-1, 1);
        listenerPos.position[j] = real(-1e6f, 1e6f);
      }
      l.spatialized = (n % 7) != 0;
      SetListenerPosition(l, listenerPos);
      std::array<uint8_t, 0xa0> listener{};
      setListener(listener.data(), &listenerPos);
      listener[0x94] = l.spatialized;
      SpatialFrame base;
      for (unsigned j = 0; j < 3; ++j) {
        base.front[j] = real(-1, 1); base.up[j] = real(-1, 1); base.position[j] = real(-10, 10);
      }
      base.spread = real(-2, 2); base.focus = real(-2, 2); base.minimum = real(-2, 2); base.channelMask = rng();
      if (n % 13 == 0) {
        base.front[n % 3] = std::bit_cast<float>(uint32_t(0x80000000u & rng()));
        base.up[n % 3] = std::bit_cast<float>(uint32_t(rng() & 0x807fffff));
      }
      const unsigned count = 1 + rng() % 8;
      std::vector<AttenuationRay> rays(count);
      std::vector<const AttenuationRay*> ptrs;
      for (auto& ray : rays) {
        SoundPosition pos;
        for (unsigned j = 0; j < 3; ++j) {
          pos.front[j] = real(-1, 1); pos.up[j] = real(-1, 1);
          pos.position[j] = listenerPos.position[j] + real(-1000, 1000);
        }
        std::memcpy(ray.geometry, &pos, sizeof pos);
        Put(&ray, 0x58, real(-10, 110)); Put(&ray, 0x5c, real(-10, 110));
        Put(&ray, 0x60, real(0.01f, 10)); Put(&ray, 0x64, real(-10, 110));
        Put(&ray, 0x70, real(-10, 110)); Put(&ray, 0x78, uint32_t(rng()));
        ptrs.push_back(&ray);
      }
      Curve c;
      c.scaling = 0;
      c.points = {{0, real(-20, 120), uint32_t(rng() % 10)}, {500, real(-20, 120), 4},
                  {5000, real(-20, 120), 4}};
      RayCurve portSpread(c), portFocus(c);
      std::array<uint8_t, 24> nativeSpread{}, nativeFocus{};
      std::array<uint8_t, 100> spreadPoints{}, focusPoints{};
      Put(nativeSpread.data(), 0, spreadPoints.data()); Put(nativeSpread.data(), 8, uint32_t(5));
      Put(nativeFocus.data(), 0, focusPoints.data()); Put(nativeFocus.data(), 8, uint32_t(5));
      buildCurve(nativeSpread.data(), c.points.data(), 3, 0);
      buildCurve(nativeFocus.data(), c.points.data(), 3, 0);
      const unsigned which = n % 5;
      auto* spreadPtr = which & 1 ? &portSpread : nullptr;
      auto* focusPtr = which & 2 ? &portFocus : nullptr;
      void* nativeSpreadPtr = which & 1 ? nativeSpread.data() : nullptr;
      void* nativeFocusPtr = which & 2 ? nativeFocus.data() : nullptr;
      if (which == 4) {
        spreadPtr = focusPtr = &portSpread;
        nativeSpreadPtr = nativeFocusPtr = nativeSpread.data();
      }
      portSpread.segment = portFocus.segment = 1;
      Put(nativeSpread.data(), 0x10, 1u); Put(nativeFocus.data(), 0x10, 1u);
      if (n % 31 == 0) {
        base.front[n % 3] = std::bit_cast<float>(0x7fc12345u);
        base.up[(n + 1) % 3] = std::bit_cast<float>(0xffc98765u);
      }
      const bool transform = rng() & 1;
      const uint8_t type = rng() % 4;
      std::vector<SpatialFrame> want(count), got(count);
      prepare(&base, count, ptrs.data(), transform, type, listener.data(), nativeSpreadPtr, nativeFocusPtr, want.data());
      PrepareRayFrames(base, ptrs, transform, type, l, spreadPtr, focusPtr, got);
      check(want.data(), got.data(), count * sizeof(SpatialFrame), n, "spatial frames");
      check(nativeSpread.data() + 0x10, &portSpread.segment, 4, n, "spread cursor");
      check(nativeFocus.data() + 0x10, &portFocus.segment, 4, n, "focus cursor");
    }
  }
  const auto [addedChecks,addedBad]=ObjectPositions(o);
  checks+=addedChecks;bad+=addedBad;
  const auto [componentChecks,componentBad]=PositionComponents(o);
  checks+=componentChecks;bad+=componentBad;
  const auto [constructionChecks,constructionBad]=PositionComponents(o,true);
  checks+=constructionChecks;bad+=constructionBad;
  const auto [lifetimeChecks,lifetimeBad]=PositionLifetimes(o);
  checks+=lifetimeChecks;bad+=lifetimeBad;
  const auto [registryChecks,registryBad]=ObjectRegistries(o);
  checks+=registryChecks;bad+=registryBad;
  const auto [objectLifetimeChecks,objectLifetimeBad]=ObjectLifetimes(o);
  checks+=objectLifetimeChecks;bad+=objectLifetimeBad;
  const auto [registryLifetimeChecks,registryLifetimeBad]=ObjectRegistries(o,true);
  checks+=registryLifetimeChecks;bad+=registryLifetimeBad;
  const auto [removalChecks,removalBad]=ObjectRemovals(o);
  checks+=removalChecks;bad+=removalBad;
  const auto [activeChecks,activeBad]=ActiveEmitters(o);
  checks+=activeChecks;bad+=activeBad;
  const auto [actualRetireChecks,actualRetireBad]=ObjectRemovals(o,true);
  checks+=actualRetireChecks;bad+=actualRetireBad;
  const auto [allocationChecks,allocationBad]=EmitterAllocations(o);
  checks+=allocationChecks;bad+=allocationBad;
  const auto [dirtyChecks,dirtyBad]=PositionDirtyKeys(o);
  checks+=dirtyChecks;bad+=dirtyBad;
  const auto [dirtyUpdateChecks,dirtyUpdateBad]=PositionDirtyUpdates(o);
  checks+=dirtyUpdateChecks;bad+=dirtyUpdateBad;
  simd::setcsr(oldCsr);
  std::printf("wwise position: 400000 geometry + 200000 selection + 100000 spatial cases, %zu checks, %zu mismatches\n", checks, bad);
  return bad ? 1 : 0;
}
