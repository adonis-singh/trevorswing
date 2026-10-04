// Original2d4eff0/2d4df60 with controlled property/registry/queue boundaries and retained native slot/link storage.
#include "msm2/source_pool.h"
#include "oracle.h"
#include "tse/simd.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p,size_t at,T v) { std::memcpy(static_cast<uint8_t*>(p)+at,&v,sizeof v); }
template<class T> T Get(const void* p,size_t at) { T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+at,sizeof v);return v; }
constexpr size_t Count=12;
struct Property { void** vtable; uint8_t* data; uint64_t stride; std::array<uint8_t,8> tail; };
struct Heap {
  alignas(16) std::array<uint8_t,0x3a0> manager;
  std::array<uint8_t,0x400> owner;
  std::array<SourceRecord,Count> records;
  std::array<SourceSlot,Count> slots;
  std::array<uint8_t,Count> status;
  std::array<uint64_t,Count> keys;
  std::array<SourceReleaseLink,64> links;
  std::array<Property,64> properties;
  std::array<Property*,64> propertyPointers;
  std::array<std::array<std::array<uint8_t,16>,Count>,64> data;
  std::array<SourceInstanceRecord,32> instances;
  std::array<std::array<uint8_t,0x108>,129> activeBuffers; //one retained guard row before the native base
  std::array<uint64_t,3> occupied; //one retained guard word before the native base
  std::array<uint16_t,128> activeSources;
  std::array<uint8_t,0x100> actor;
  std::array<uint8_t,0x170> component;
} heap;
struct Call {
  uint32_t kind,index,value,active;
  uint64_t free;
  std::array<uint8_t,0x78> record;
  std::array<uint32_t,4> info;
  bool operator==(const Call&) const = default;
};
struct Env : SourceReleaseEnv, SourcePoolEnv {
  SourcePool* pool=nullptr;
  SourceReleaseState* state=nullptr;
  SourceRecord* current=nullptr;
  int32_t status=1;
  uint32_t mutations=0;
  size_t badBoundary=0;
  std::vector<Call> calls;
  void Sync() {
    if(pool) { Put(heap.manager.data(),0x48,pool->free);Put(heap.manager.data(),0x50,pool->active); }
    if(state) Put(heap.manager.data(),0x372,state->freeLink);
  }
  void Log(uint32_t kind,uint32_t index,uint32_t value,const std::array<float,4>& info={}) {
    Sync();const auto* free=Get<SourceSlot*>(heap.manager.data(),0x48);
    Call c{kind,index,value,Get<uint32_t>(heap.manager.data(),0x50),free?uint64_t(free-heap.slots.data())+1:0,current->bytes,{}};
    std::memcpy(c.info.data(),info.data(),16);calls.push_back(c);
  }
  void ReleaseProperty(uint32_t property,uint16_t slot,SourceRecord& record) override {
    badBoundary+=&record!=current;Log(0,property,slot);heap.data[property][slot].fill(0);
    if(mutations&1) Put(record.bytes.data(),0x54,uint32_t(property+1)*0x159331);
  }
  void ClearSource(SourceRecord& record,uint32_t first,uint32_t second) override {
    badBoundary+=&record!=current || first || second;Log(1,first,second);
    if(mutations&2) Put(record.bytes.data(),0x54,uint32_t(0x15933561));
  }
  void QueueRelease(uint32_t key) override {
    Log(2,0,key);
    if(mutations&4) Put(current->bytes.data(),0x40,"name changed by queue");
  }
  int32_t UnregisterSource(SourceRecord& record) override {
    badBoundary+=&record!=current;Log(3,0,uint32_t(status));
    if(mutations&8) Put(record.bytes.data(),0x40,"name changed by unregister");
    return status;
  }
  void UnregistrationFailed(const char* name,int32_t result) override {
    badBoundary+=name!=Get<const char*>(current->bytes.data(),0x40) || result!=status;Log(4,0,uint32_t(result));
  }
  void ResetProperty(uint32_t property,uint16_t slot) override { Log(5,property,slot);heap.data[property][slot].fill(0); }
  void InitializeProperty(uint32_t property,uint16_t slot,uint32_t handle) override {
    Log(6,property,handle);Put(heap.data[property][slot].data(),0,handle);
  }
  int32_t RegisterSource(SourceRecord& record,const char* name) override {
    badBoundary+=&record!=current || name!=Get<const char*>(record.bytes.data(),0x40);Log(7,0,uint32_t(status));return status;
  }
  void QueueSource(SourceRecord& record,uint32_t kind,const std::array<float,4>& info) override {
    badBoundary+=&record!=current || kind;Log(8,0,kind,info);
  }
  void QueuePosition(uint32_t key,const std::array<float,4>& info) override { Log(9,0,key,info); }
  void RegistrationFailed(const char* name,int32_t result) override {
    badBoundary+=name!=Get<const char*>(current->bytes.data(),0x40) || result!=status;Log(10,0,uint32_t(result));
  }
  void SetDefaultListener(SourceRecord& record,uint32_t enabled) override {
    badBoundary+=&record!=current || enabled!=1;Log(11,0,enabled);
  }
} env;
uint32_t PropertyIndex(void* property) {
  const auto index=static_cast<Property*>(property)-heap.properties.data();env.badBoundary+=index<0 || index>=64;
  return uint32_t(index);
}
MSABI void Release(void* property,SourceRecord* record,void* data) {
  const auto* p=static_cast<Property*>(property);
  const auto index=p-heap.properties.data();
  env.badBoundary+=index<0 || index>=64;
  const auto offset=static_cast<uint8_t*>(data)-heap.data[index][0].data();
  env.badBoundary+=offset<0 || offset>=int64_t(Count*16) || offset%16!=0;
  env.ReleaseProperty(uint32_t(index),uint16_t(offset/16),*record);
}
MSABI void Clear(SourceRecord* record,uint32_t first,uint32_t second) { env.ClearSource(*record,first,second); }
MSABI void Queue(void* manager,uint32_t key) { env.badBoundary+=manager!=heap.manager.data()+0x58;env.QueueRelease(key); }
MSABI int32_t Unregister(SourceRecord* record) { return env.UnregisterSource(*record); }
MSABI void Warning(const char*,uint32_t line,const char*,const char* name,int32_t status);
MSABI void Reset(void* property,uint32_t slot) { env.ResetProperty(PropertyIndex(property),uint16_t(slot)); }
MSABI void Init(void* property,uint32_t handle,void* data) {
  const auto index=PropertyIndex(property);const auto offset=static_cast<uint8_t*>(data)-heap.data[index][0].data();
  env.badBoundary+=offset<0 || offset>=int64_t(Count*16) || offset%16!=0;
  env.InitializeProperty(index,uint16_t(offset/16),handle);
}
MSABI int32_t Register(SourceRecord* record,const char* name) { return env.RegisterSource(*record,name); }
MSABI void QueueSource(void* manager,SourceRecord* record,uint32_t kind,const std::array<float,4>* info) {
  env.badBoundary+=manager!=heap.manager.data()+0x58;env.QueueSource(*record,kind,*info);
}
MSABI void Position(void* manager,uint32_t key,const std::array<float,4>* info) {
  env.badBoundary+=manager!=heap.manager.data()+0x58;env.QueuePosition(key,*info);
}
MSABI void Listener(SourceRecord* record,uint32_t enabled) { env.SetDefaultListener(*record,enabled); }

struct InstanceCall {
  uint32_t kind,argument,value;
  uint64_t object,row,instance,sourceBase;
  std::array<uint8_t,0x78> source;
  std::array<uint8_t,32> instanceBytes;
  std::array<uint32_t,6> manager;
  std::array<uint32_t,4> info;
  bool operator==(const InstanceCall&) const = default;
};
struct InstanceEnv : SourceInstanceEnv {
  SourceRecord* current=nullptr;
  const SourceRecord** propertyBase=nullptr;
  uint32_t mutations=0,actorResult=0;
  uint64_t order=0;
  const char* caller=nullptr;
  size_t badBoundary=0;
  std::vector<InstanceCall> calls;
  void Log(uint32_t kind,uint32_t argument,uint32_t value,uint8_t* object=nullptr,uint8_t* row=nullptr,
           SourceInstanceRecord* instance=nullptr,const std::array<float,4>& info={}) {
    InstanceCall c{kind,argument,value,uint64_t(object),uint64_t(row),uint64_t(instance),uint64_t(*propertyBase),
                   current->bytes,instance?instance->bytes:std::array<uint8_t,32>{},{},{}};
    for(size_t i=0;i<6;++i)c.manager[i]=Get<uint32_t>(heap.manager.data(),0x350+i*4);
    std::memcpy(c.info.data(),info.data(),16);calls.push_back(c);++order;
  }
  void AllocationFailed(uint32_t line,const char* context,uint32_t maximum,const char* name) override {
    badBoundary+=context!=caller || name!=Get<const char*>(current->bytes.data(),0x40) ||
      maximum!=Get<uint32_t>(heap.manager.data(),line==0x34b?0x340:0x358) || (line!=0x34b && line!=0x364);
    Log(0,line,maximum);
    if(mutations&1)Put(heap.manager.data(),0x356,uint16_t(29));
  }
  uint8_t* Actor(uint32_t& id) override {
    badBoundary+=&id!=reinterpret_cast<uint32_t*>(current->bytes.data()+0x68);
    Log(1,id,actorResult);
    if(mutations&1) { id^=0x1fac7325;Put(heap.actor.data(),0x88,uint16_t(id&1)); }
    return actorResult ? heap.actor.data() : nullptr;
  }
  uint8_t* SoundSourceComponent(uint8_t* actor,bool indexed) override {
    badBoundary+=actor!=heap.actor.data() || indexed!=(Get<uint16_t>(actor,0x88)>0);
    Log(2,indexed,actorResult,actor);
    if(mutations&2)Put(current->bytes.data(),0x6e,uint16_t(17));
    return actorResult==2 ? nullptr : heap.component.data();
  }
  void PropertyCallback(uint32_t kind,uint8_t* property,SourceRecord& source,uint8_t* row,SourceInstanceRecord* instance) {
    const auto index=reinterpret_cast<Property*>(property)-heap.properties.data();
    const uint16_t slot=uint16_t((intptr_t(&source)-intptr_t(*propertyBase))/120);
    badBoundary+=&source!=current || index<0 || index>=64 || slot>=Count ||
      row!=reinterpret_cast<Property*>(property)->data+slot*reinterpret_cast<Property*>(property)->stride;
    Log(kind,uint32_t(index),slot,property,row,instance);
    Put(row,0,Get<uint32_t>(row,0)^(uint32_t(order)*0x61793891u+kind));
    if((mutations&4) && instance) {
      Put(instance->bytes.data(),0x14,Get<uint32_t>(instance->bytes.data(),0x14)^uint32_t(index));
      Put(source.bytes.data(),0x6e,uint16_t(Get<uint16_t>(source.bytes.data(),0x6e)+3));
    }
    if(mutations&8)Put(heap.manager.data(),0x380,Get<uint64_t>(heap.manager.data(),0x380)^uint64_t(1));
    if(mutations&16)*propertyBase=&heap.records[(order&1)?1:0];
    if(mutations&32)Put(heap.manager.data(),0x390,uint32_t(order&1?0:64));
    if((mutations&128) && kind==4 && instance && Get<uint16_t>(instance->bytes.data(),0x1e)!=0xffff)
      Put(instance->bytes.data(),0x1e,uint16_t(0xffff));
  }
  void AddInstance(uint8_t* property,SourceRecord& source,uint8_t* row,SourceInstanceRecord& instance) override {
    PropertyCallback(3,property,source,row,&instance);
  }
  void RemoveInstance(uint8_t* property,SourceRecord& source,uint8_t* row,SourceInstanceRecord& instance) override {
    PropertyCallback(4,property,source,row,&instance);
  }
  void DeactivateSource(uint8_t* property,SourceRecord& source,uint8_t* row) override { PropertyCallback(5,property,source,row,nullptr); }
  void ReleaseSource(SourceInstanceManager manager,uint32_t index) override {
    badBoundary+=manager.data()!=heap.manager.data() || index>=Count;
    Log(6,index,0);
    std::array<bool,64> resets{};
    SourcePool pool{heap.records,heap.slots,Get<SourceSlot*>(manager.data(),0x48),Get<uint32_t>(manager.data(),0x50),
                    heap.status,Get<uint32_t>(manager.data(),0x390),Get<uint64_t>(manager.data(),0x380),resets};
    SourceReleaseState state{heap.keys,heap.links,Get<uint16_t>(manager.data(),0x372)};
    env.pool=&pool;env.state=&state;ReleasePoolSource(pool,state,index,env);env.Sync();env.pool=nullptr;env.state=nullptr;
  }
  void Position(uint8_t* queue,uint32_t key,const std::array<float,4>& info) override {
    badBoundary+=queue!=heap.manager.data()+0x58;
    Log(7,key,0,queue,nullptr,nullptr,info);
    if(mutations&64) {
      Put(current->bytes.data(),0x60,std::bit_cast<float>(uint32_t(0x7fc17359)));
      Put(current->bytes.data(),0,uint64_t(0x169234ab261729d1));
    }
  }
} instanceEnv;
MSABI void InstanceAdd(uint8_t* property,SourceRecord* source,uint8_t* row,SourceInstanceRecord* instance) {
  instanceEnv.AddInstance(property,*source,row,*instance);
}
MSABI void InstanceRemove(uint8_t* property,SourceRecord* source,uint8_t* row,SourceInstanceRecord* instance) {
  instanceEnv.RemoveInstance(property,*source,row,*instance);
}
MSABI void InstanceDeactivate(uint8_t* property,SourceRecord* source,uint8_t* row) {
  instanceEnv.DeactivateSource(property,*source,row);
}
MSABI uint8_t* InstanceActor(uint32_t* id) { return instanceEnv.Actor(*id); }
MSABI uint8_t* InstanceIndexedComponent(uint8_t* actor,uint8_t* type) {
  instanceEnv.badBoundary+=uint64_t(type)!=ts::Oracle::get().exe.base+0xc0db720;
  return instanceEnv.SoundSourceComponent(actor-0x80,true);
}
MSABI uint8_t* InstanceLinearComponent(uint8_t* actor,uint8_t* type) {
  instanceEnv.badBoundary+=uint64_t(type)!=ts::Oracle::get().exe.base+0xc0db720;
  return instanceEnv.SoundSourceComponent(actor-0x58,false);
}
MSABI void InstanceWarning(const char*,uint32_t line,const char*,const char* context,uint32_t maximum,const char* name) {
  if(line==0x34b || line==0x364)instanceEnv.AllocationFailed(line,context,maximum,name);
  else if(line==0x2bc)env.UnregistrationFailed(context,int32_t(maximum));
  else ++instanceEnv.badBoundary;
}
MSABI void InstancePosition(uint8_t* manager,uint32_t key,const std::array<float,4>* info) {
  instanceEnv.Position(manager,key,*info);
}
MSABI bool InstanceRelease(void* manager,uint32_t index,uint8_t deferred) {
  instanceEnv.badBoundary+=manager!=heap.manager.data() || deferred;
  instanceEnv.Log(6,index,0);
  //The original lower release still executes; this wrapper records its actual boundary only.
  auto& oracle=ts::Oracle::get();const auto original=oracle.fn<MSABI bool (*)(void*,uint32_t,uint8_t)>(0x2d4df60);
  extern std::array<uint8_t,16> instanceReleaseOriginal;
  std::memcpy(reinterpret_cast<void*>(oracle.exe.base+0x2d4df60),instanceReleaseOriginal.data(),16);
  const bool result=original(manager,index,deferred);
  oracle.exe.patch_jump(0x2d4df60,(const void*)&InstanceRelease);return result;
}
std::array<uint8_t,16> instanceReleaseOriginal;
MSABI void Warning(const char*,uint32_t line,const char*,const char* name,int32_t status) {
  env.badBoundary+=line!=0x2bc && line!=0x26b;
  if(line==0x2bc)env.UnregistrationFailed(name,status);else env.RegistrationFailed(name,status);
}
size_t RunInstances(ts::Oracle& o) {
  o.exe.set_import("vcruntime140.dll!memset",o.crt<const void*>("memset"));
  o.exe.patch_jump(0x28a8970,(const void*)&InstanceActor);
  o.exe.patch_jump(0x29bd860,(const void*)&InstanceIndexedComponent);
  o.exe.patch_jump(0x29bea20,(const void*)&InstanceLinearComponent);
  o.exe.patch_jump(0x2d2d430,(const void*)&InstanceWarning);
  o.exe.patch_jump(0x3158560,(const void*)&InstancePosition);
  std::memcpy(instanceReleaseOriginal.data(),reinterpret_cast<const void*>(o.exe.base+0x2d4df60),16);
  o.exe.patch_jump(0x2d4df60,(const void*)&InstanceRelease);
  const auto acquire=o.fn<MSABI SourceInstanceRecord* (*)(void*,SourceRecord*,uint32_t,const char*)>(0x2d4d4c0);
  const auto release=o.fn<MSABI void (*)(void*,uint32_t)>(0x2d4da20);
  const auto radius=o.fn<MSABI void (*)(void*,SourceRecord*,float)>(0x2d4f8c0);
  auto& base=o.exe.ref<const SourceRecord*>(0xc0de078);instanceEnv.propertyBase=&base;
  std::array<void*,8> vtable{};vtable[3]=reinterpret_cast<void*>(&Release);
  vtable[4]=reinterpret_cast<void*>(&InstanceDeactivate);vtable[5]=reinterpret_cast<void*>(&InstanceAdd);vtable[6]=reinterpret_cast<void*>(&InstanceRemove);
  const char* names[]={"Peter instance","Miles instance","",nullptr};
  std::mt19937 rng(0x2d4d4c0);size_t checks=0,bad=0,acquired=0,released=0,failures=0,completed=0,calls=0,guardRollbacks=0;
  const auto check=[&](bool good,unsigned scene,unsigned step,const char* label) {
    ++checks;if(!good && bad++<16)std::printf("instance scene%u step%u %s differs\n",scene,step,label);
  };
  const uint32_t oldCsr=simd::getcsr();
  for(unsigned n=0;n<12000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);
    auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;++i)bytes[i]=uint8_t(rng());
    const uint16_t slot=uint16_t(1+rng()%(Count-2));auto& source=heap.records[slot];
    Put(source.bytes.data(),0x40,names[rng()%4]);Put(source.bytes.data(),0x6c,uint16_t(0xffff));
    Put(source.bytes.data(),0x6e,uint16_t(0));Put(source.bytes.data(),0x50,uint32_t(-1));Put(source.bytes.data(),0x72,uint32_t(0xffff));
    for(size_t i=0;i<Count;++i) { heap.slots[i].source=&heap.records[i];heap.slots[i].generation=uint16_t(1+rng()%0x7fff); }
    const uint32_t properties=n%5?1+rng()%64:0;const uint64_t mask=n%3?uint64_t(rng())<<32|rng():uint64_t(1)<<(rng()%64);
    for(size_t i=0;i<64;++i) { heap.properties[i]={vtable.data(),heap.data[i][0].data(),16,{}};heap.propertyPointers[i]=&heap.properties[i]; }
    for(size_t i=0;i<32;++i)Put(heap.instances[i].bytes.data(),0x1e,uint16_t(i==31?0xffff:i+1));
    Put(heap.manager.data(),0x18,heap.owner.data());Put(heap.owner.data(),0x3e8,heap.keys.data());
    Put(heap.manager.data(),0x38,heap.records.data());Put(heap.manager.data(),0x40,heap.slots.data());
    Put(heap.manager.data(),0x48,static_cast<SourceSlot*>(nullptr));Put(heap.manager.data(),0x50,uint32_t(Count));
    Put(heap.manager.data(),0x330,heap.activeBuffers[1].data());Put(heap.manager.data(),0x338,heap.status.data());
    Put(heap.manager.data(),0x340,uint32_t(32));Put(heap.manager.data(),0x348,heap.instances.data());
    Put(heap.manager.data(),0x350,uint32_t(0));Put(heap.manager.data(),0x356,uint16_t(0));
    Put(heap.manager.data(),0x358,uint32_t(n%3?128:65));Put(heap.manager.data(),0x35c,uint32_t(0));
    Put(heap.manager.data(),0x360,&heap.occupied[1]);Put(heap.manager.data(),0x368,heap.activeSources.data());
    Put(heap.manager.data(),0x372,uint16_t(0xffff));Put(heap.manager.data(),0x378,heap.links.data());
    Put(heap.manager.data(),0x380,mask);Put(heap.manager.data(),0x388,heap.propertyPointers.data());Put(heap.manager.data(),0x390,properties);
    if(n%11==0)heap.occupied[1]=heap.occupied[2]=UINT64_MAX;
    else if(n%13==0) { heap.occupied[1]=UINT64_MAX;heap.occupied[2]=~uint64_t(1); }
    Put(heap.actor.data(),0x88,uint16_t(rng()%3));
    SourceInstanceContext context{SourceInstanceManager(heap.manager.data(),0x398),base};
    env.pool=nullptr;env.state=nullptr;env.current=&source;env.status=int32_t(rng()%5)-2;env.mutations=rng()%16;
    instanceEnv.current=&source;instanceEnv.actorResult=rng()%4;instanceEnv.caller=names[rng()%4];
    for(unsigned step=0;step<12;++step) {
      const uint16_t head=Get<uint16_t>(source.bytes.data(),0x6c);
      const bool doAcquire=step<6 || head==0xffff;
      //The terminal case independently checks the current-next gate after remove callbacks.
      instanceEnv.mutations=rng()%128;if(step==11 && !doAcquire)instanceEnv.mutations|=128;
      const uint32_t flags=rng();
      if(doAcquire && step==3 && n%7==0)Put(heap.manager.data(),0x356,uint16_t(0xffff));
      if(!doAcquire) {
        if(step==11 || n%3==0)heap.slots[slot].generation|=0x8000;
        constexpr uint32_t radii[]={0,0x80000000,0x7fc13579,1,0x7f800000,0xff800000,0x46f00000,0xc2480000};
        for(size_t i=0;i<32;++i)Put(heap.instances[i].bytes.data(),0x18,std::bit_cast<float>(radii[(n+i+step)%8]));
      }
      base=&heap.records[rng()%2];const auto before=heap;const auto initialBase=base;
      instanceEnv.calls.clear();instanceEnv.badBoundary=0;instanceEnv.order=0;env.calls.clear();env.badBoundary=0;
      SourceInstanceRecord* expected=nullptr;
      if(doAcquire)expected=acquire(heap.manager.data(),&source,flags,instanceEnv.caller);else release(heap.manager.data(),head);
      const auto after=heap;const auto afterBase=base;const auto expectedCalls=instanceEnv.calls;const auto lowerCalls=env.calls;
      const size_t nativeBad=instanceEnv.badBoundary+env.badBoundary;
      heap=before;base=initialBase;instanceEnv.calls.clear();instanceEnv.badBoundary=0;instanceEnv.order=0;env.calls.clear();env.badBoundary=0;
      SourceInstanceRecord* actual=nullptr;
      if(doAcquire)actual=AcquireSourceInstance(context,source,flags,instanceEnv.caller,instanceEnv);else ReleaseSourceInstance(context,head,instanceEnv);
      if(bad<4 && std::memcmp(&heap,&after,sizeof heap)) {
        const auto* a=reinterpret_cast<const uint8_t*>(&heap),*b=reinterpret_cast<const uint8_t*>(&after);unsigned shown=0;
        for(size_t i=0;i<sizeof heap && shown<8;++i)if(a[i]!=b[i]) { std::printf("  instance heap+%zx native%02x port%02x\n",i,b[i],a[i]);++shown; }
      }
      check(actual==expected,n,step,"instance pointer");
      check(std::memcmp(&heap,&after,sizeof heap)==0 && base==afterBase,n,step,"complete heap/global/property/active guards");
      check(instanceEnv.calls==expectedCalls && env.calls==lowerCalls,n,step,"ordered actual instance and lower source callbacks");
      check(nativeBad==0 && instanceEnv.badBoundary==0 && env.badBoundary==0,n,step,"actual service arguments");
      acquired+=doAcquire && expected;released+=!doAcquire;failures+=doAcquire && !expected;completed+=!lowerCalls.empty();calls+=expectedCalls.size()+lowerCalls.size();
      guardRollbacks+=doAcquire && !expected && before.occupied[1]==UINT64_MAX && before.occupied[2]==UINT64_MAX;
      if(!lowerCalls.empty())break; //native source storage has now returned to its free list
    }
    constexpr uint32_t radiusBits[]={0,0x80000000,0x7fc13579,0x7f813579,1,0x7f800000,0xff800000,0x46f00000,0xc2480000};
    const float newRadius=std::bit_cast<float>(n%2 ? uint32_t(rng()) : radiusBits[(n/2)%9]);
    instanceEnv.mutations=n%3?64:0;instanceEnv.calls.clear();instanceEnv.badBoundary=0;
    const auto before=heap;radius(heap.manager.data(),&source,newRadius);const auto after=heap;const auto expectedCalls=instanceEnv.calls;
    const size_t nativeBad=instanceEnv.badBoundary;heap=before;instanceEnv.calls.clear();instanceEnv.badBoundary=0;
    SetSourceRadius(context.manager,source,newRadius,instanceEnv);
    check(std::memcmp(&heap,&after,sizeof heap)==0,n,12,"direct radius clamp/source/guards");
    check(instanceEnv.calls==expectedCalls,n,12,"direct radius position order/bytes");
    check(nativeBad==0 && instanceEnv.badBoundary==0,n,12,"direct radius actual queue arguments");
  }
  simd::setcsr(oldCsr);
  std::printf("source-instances:12000 retained lifetimes/12000 direct radii/%zu acquisitions/%zu releases/%zu failures/%zu pending sources completed/%zu guarded exhaustion rollbacks/%zu service calls/%zu checks/%zu mismatches\n",
              acquired,released,failures,completed,guardRollbacks,calls,checks,bad);
  return bad;
}
}
int main() {
  auto& o=ts::Oracle::get();
  o.exe.patch_jump(0x4d62f50,(const void*)&Clear);o.exe.patch_jump(0x31560d0,(const void*)&Queue);
  o.exe.patch_jump(0x4d65e60,(const void*)&Unregister);o.exe.patch_jump(0x2d2d430,(const void*)&Warning);
  o.exe.patch_jump(0x4d60390,(const void*)&Register);o.exe.patch_jump(0x31548c0,(const void*)&QueueSource);
  o.exe.patch_jump(0x3158560,(const void*)&Position);o.exe.patch_jump(0x4d58980,(const void*)&Listener);
  const auto destroy=o.fn<MSABI bool (*)(void*,uint32_t)>(0x2d4eff0);
  const auto create=o.fn<MSABI bool (*)(void*,uint32_t*,float*,const char*,uint32_t,uint32_t)>(0x2d4ea40);
  const auto find=o.fn<MSABI SourceRecord* (*)(uint32_t*)>(0x2d4c6e0);
  o.exe.ref<uint32_t>(0xc0de074)=Count;o.exe.ref<SourceSlot*>(0xc0de080)=heap.slots.data();
  std::array<void*,8> vtable{};vtable[2]=reinterpret_cast<void*>(&Init);vtable[3]=reinterpret_cast<void*>(&Release);vtable[7]=reinterpret_cast<void*>(&Reset);
  std::mt19937 rng(0x2d4eff0);
  const char* names[]={"Peter","Miles","",nullptr};
  size_t checks=0,bad=0,calls=0,released=0,deferred=0,failed=0,reused=0,queries=0;
  const auto check=[&](bool good,unsigned scene,unsigned step,const char* label) {
    ++checks;if(!good && bad++<12)std::printf("scene%u step%u %s differs\n",scene,step,label);
  };
  for(unsigned n=0;n<20000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;++i)bytes[i]=uint8_t(rng());
    const uint32_t propertyCount=n%4 ? 1+rng()%64 : 0;
    const uint64_t mask=n%3 ? (uint64_t(rng())<<32)|rng() : uint64_t(1)<<(rng()%64);
    std::array<bool,64> reset;
    for(size_t i=0;i<64;++i) {
      heap.properties[i]={vtable.data(),heap.data[i][0].data(),16,{}};heap.propertyPointers[i]=&heap.properties[i];
      reset[i]=bool(rng()%2);heap.properties[i].tail[0]=uint8_t(reset[i]);
      Put(heap.links[i].bytes.data(),0x34,uint16_t(0xffff));
    }
    std::array<uint32_t,8> handles;
    for(size_t i=0;i<8;++i) {
      heap.slots[i].source=&heap.records[i];heap.slots[i].index=uint16_t(i);
      heap.slots[i].generation=uint16_t(n%5 ? 1+rng()%0x7fff : i ? 0x7fff : 0);
      handles[i]=(uint32_t(heap.slots[i].generation)<<16)|uint32_t(i);
      Put(heap.records[i].bytes.data(),0x40,names[rng()%4]);
      Put(heap.records[i].bytes.data(),0x6c,uint16_t(rng()%3 ? 0xffff : rng()%0xffff));
      const uint16_t head=rng()%3 ? uint16_t(i*3) : 0xffff;
      Put(heap.records[i].bytes.data(),0x72,head);
      if(head!=0xffff) {
        Put(heap.links[head].bytes.data(),0x34,uint16_t(head+1));
        Put(heap.links[head+1].bytes.data(),0x34,uint16_t(head+2));
      }
    }
    for(size_t i=8;i<Count;++i) heap.slots[i].next=i+1<Count ? &heap.slots[i+1] : nullptr;
    Put(heap.manager.data(),0x18,heap.owner.data());Put(heap.owner.data(),0x3e8,heap.keys.data());
    Put(heap.manager.data(),0x38,heap.records.data());Put(heap.manager.data(),0x40,heap.slots.data());Put(heap.manager.data(),0x48,n%3 ? &heap.slots[8] : nullptr);
    Put(heap.manager.data(),0x50,uint32_t(rng()));Put(heap.manager.data(),0x372,uint16_t(n%2?50:0xffff));
    Put(heap.manager.data(),0x338,heap.status.data());Put(heap.manager.data(),0x378,heap.links.data());Put(heap.manager.data(),0x380,mask);
    Put(heap.manager.data(),0x388,heap.propertyPointers.data());Put(heap.manager.data(),0x390,propertyCount);
    SourcePool pool{heap.records,heap.slots,Get<SourceSlot*>(heap.manager.data(),0x48),Get<uint32_t>(heap.manager.data(),0x50),
                    heap.status,propertyCount,mask,reset};
    SourceReleaseState state{heap.keys,heap.links,Get<uint16_t>(heap.manager.data(),0x372)};
    for(unsigned step=0;step<16;++step) {
      const size_t index=step%8;uint32_t handle=handles[index];
      if(step>=12) {
        constexpr uint32_t invalid[]={0x8001,0,0x7fffffff,0x8000};handle=invalid[step-12];
      } else if(step>=8 && n%2) handle^=0x40000000;
      env.pool=nullptr;env.state=nullptr;env.current=&heap.records[index];env.status=int32_t(rng()%5)-2;
      env.mutations=rng()%16;env.calls.clear();env.badBoundary=0;
      const auto before=heap;
      const bool expected=destroy(heap.manager.data(),handle);
      const auto after=heap;const auto expectedCalls=env.calls;const auto nativeBad=env.badBoundary;
      heap=before;env.pool=&pool;env.state=&state;env.calls.clear();env.badBoundary=0;
      const bool actual=DestroyPoolSource(pool,state,handle,env);env.Sync();
      calls+=expectedCalls.size();released+=!expectedCalls.empty();failed+=!expectedCalls.empty() && env.status!=1;
      deferred+=expectedCalls.empty() && after.slots[index].generation!=before.slots[index].generation;
      if(bad<4 && std::memcmp(&heap,&after,sizeof heap)) {
        const auto* a=reinterpret_cast<const uint8_t*>(&heap),*b=reinterpret_cast<const uint8_t*>(&after);unsigned shown=0;
        for(size_t i=0;i<sizeof heap && shown<8;++i)if(a[i]!=b[i]) {
          std::printf("  heap+%zx native%02x port%02x\n",i,b[i],a[i]);++shown;
        }
      }
      check(actual==expected,n,step,"return");
      check(std::memcmp(&heap,&after,sizeof heap)==0,n,step,"whole manager/owner/slots/records/links/properties/guards");
      check(env.calls==expectedCalls,n,step,"ordered property/clear/queue/unregister/warning calls");
      check(nativeBad==0 && env.badBoundary==0,n,step,"boundary arguments");
      for(uint32_t query:{handle,handle^0x80000000u,handle^0x40000000u}) {
        check(FindPoolSource(pool,query)==find(&query),n,step,"pending/stale source lookup");++queries;
      }
    }
    for(unsigned step=0;step<8;++step) {
      auto* slot=pool.free;const size_t index=slot?size_t(slot-heap.slots.data()):0;
      env.current=&heap.records[index];env.pool=nullptr;env.state=nullptr;env.calls.clear();env.badBoundary=0;
      env.status=int32_t(rng()%5)-2;
      std::array<float,16> root{1,0,0,0,0,1,0,0,0,0,1,0,float(step),float(-int(step)),float(n%1024),1};
      const char* name=names[rng()%4];const uint32_t flags=rng(),owner=rng();
      std::array<uint32_t,3> out{uint32_t(rng()),uint32_t(rng()),uint32_t(rng())};const auto initialOut=out;const auto before=heap;
      const bool expected=create(heap.manager.data(),&out[1],root.data(),name,flags,owner);
      const auto after=heap;const auto expectedOut=out;const auto expectedCalls=env.calls;const auto nativeBad=env.badBoundary;
      heap=before;out=initialOut;env.pool=&pool;env.state=&state;env.calls.clear();env.badBoundary=0;
      const bool actual=CreatePoolSource(pool,out[1],root,name,flags,owner,env);env.Sync();
      calls+=expectedCalls.size();reused+=slot && index<8;
      check(actual==expected && out==expectedOut,n,16+step,"reused handle/generation/output guards");
      check(std::memcmp(&heap,&after,sizeof heap)==0,n,16+step,"reused slot/record/link ownership");
      check(env.calls==expectedCalls,n,16+step,"reused source registration order");
      check(nativeBad==0 && env.badBoundary==0,n,16+step,"reuse boundary arguments");
      for(uint32_t query:{out[1],out[1]^0x80000000u}) {
        check(FindPoolSource(pool,query)==find(&query),n,16+step,"reused source lookup");++queries;
      }
    }
  }
  std::printf("source-release:320000 retained destroys/160000 subsequent creates/%zu source queries/%zu releases/%zu deferred generations/%zu unregister failures/%zu released slots reused/%zu service calls/%zu checks/%zu mismatches\n",
              queries,released,deferred,failed,reused,calls,checks,bad);
  bad+=RunInstances(o);
  return bad?1:0;
}
