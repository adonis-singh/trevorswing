// Original actor caller2d37330+lookup2d4c6e0; creation reuses the already checked pool, services remain controlled.
#include "msm2/source_pool.h"
#include "oracle.h"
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
constexpr size_t Count=8;
struct Heap {
  alignas(16) std::array<uint8_t,0x198> component;
  std::array<std::array<uint8_t,0xc0>,2> actors;
  alignas(16) std::array<std::array<uint8_t,0x60>,2> roots;
  std::array<SourceRecord,Count> records;
  std::array<SourceSlot,Count> slots;
  std::array<uint8_t,Count> status;
  std::array<uint8_t,0x500> flags48;
  std::array<uint8_t,0x100> flag4;
  std::array<uint8_t,0x180> activity;
  std::array<uint32_t,4> out;
} heap;
struct Call {
  uint32_t kind,value,flags,componentValue,frame,owner,active;
  const char* name;
  std::array<uint32_t,16> matrix{};
  bool operator==(const Call&) const = default;
};
struct Env : ActorSourceEnv {
  SourcePool* pool=nullptr;
  ActorSoundSource* component=nullptr;
  std::array<SourceActor,2> actors;
  std::array<SourceActorTransform,2> roots;
  uint32_t mutations=0,normalResult=0,frameResult=0;
  bool outAliasesValue=false;
  int32_t registration=1;
  size_t errors=0;
  std::vector<Call> calls;
  void Sync() {
    auto& o=ts::Oracle::get();
    o.exe.ref<SourceSlot*>(0xc0de088)=pool->free;o.exe.ref<uint32_t>(0xc0de090)=pool->active;
    if(component) {
      Put(heap.component.data(),0x10,heap.actors[size_t(component->actor-actors.data())].data());
      Put(heap.component.data(),0x160,component->flags);Put(heap.component.data(),0x188,component->value);
      Put(heap.component.data(),0x18c,component->sharedSlot);
    }
  }
  void LoadActors() {
    for(size_t i=0;i<2;++i) {
      std::memcpy(roots[i].matrix.data(),heap.roots[i].data(),64);roots[i].normalized=heap.roots[i][0x5f]!=0;
      const auto* root=Get<const uint8_t*>(heap.actors[i].data(),0);
      actors[i]={root?&roots[size_t(root==heap.roots[1].data())]:nullptr,
                 Get<uint16_t>(heap.actors[i].data(),8),Get<uint32_t>(heap.actors[i].data(),0xc),
                 Get<const char*>(heap.actors[i].data(),0xb8)};
    }
  }
  ActorSoundSource LoadComponent() {
    const auto* actor=Get<const uint8_t*>(heap.component.data(),0x10);
    return {&actors[size_t(actor==heap.actors[1].data())],Get<uint16_t>(heap.component.data(),0x160),
            Get<uint32_t>(heap.component.data(),0x188),Get<int32_t>(heap.component.data(),0x18c)};
  }
  void SetFields(uint16_t flags,uint32_t value,int32_t frame) {
    Put(heap.component.data(),0x160,flags);Put(heap.component.data(),0x188,value);Put(heap.component.data(),0x18c,frame);
    if(component) {component->flags=flags;component->value=value;component->sharedSlot=frame;}
  }
  void Log(uint32_t kind,uint32_t value=0,SourceRecord* record=nullptr,const char* name=nullptr,
           std::span<const float> matrix={}) {
    Sync();Call call{kind,value,Get<uint16_t>(heap.component.data(),0x160),Get<uint32_t>(heap.component.data(),0x188),
                    Get<uint32_t>(heap.component.data(),0x18c),record?Get<uint32_t>(record->bytes.data(),0x68):0,pool->active,name,{}};
    if(!matrix.empty())std::memcpy(call.matrix.data(),matrix.data(),matrix.size_bytes());calls.push_back(call);
  }
  std::span<const float,16> NormalizeTransform(const SourceActorTransform& input,std::array<float,16>& output) override {
    const size_t index=size_t(&input-roots.data());errors+=index>=2;
    Log(0,uint32_t(index),nullptr,nullptr,input.matrix);
    for(size_t i=0;i<16;++i)output[i]=float(int(i)-7)/8;
    if(mutations&1) {
      Put(heap.component.data(),0x10,heap.actors[1].data());
      if(component)component->actor=&actors[1];
    }
    if(mutations&2) {
      roots[index].matrix[12]=11.5f;Put(heap.roots[index].data(),0x30,11.5f);
      Put(heap.actors[0].data(),0xb8,"name changed by normalization");actors[0].name="name changed by normalization";
    }
    if(normalResult==1)return input.matrix;
    if(normalResult==2)return roots[1].matrix;
    return output;
  }
  uint32_t AllocateSharedSlot() override {
    Log(7,frameResult);
    if(mutations&8)SetFields(uint16_t(0x7613),0x26124325,73);
    return frameResult;
  }
  void RetainSharedSlot(int32_t frame) override {
    Log(8,std::bit_cast<uint32_t>(frame));
    if(mutations&8)SetFields(uint16_t(0x16a4),0x67239326,-1);
  }
  void ResetProperty(uint32_t,uint16_t) override {++errors;}
  void InitializeProperty(uint32_t,uint16_t,uint32_t) override {++errors;}
  int32_t RegisterSource(SourceRecord& record,const char* name) override {
    Log(1,std::bit_cast<uint32_t>(registration),&record,name);
    if(mutations&4)SetFields(uint16_t(Get<uint16_t>(heap.component.data(),0x160)^0xf798),
                            outAliasesValue?0x8001:Get<uint32_t>(heap.component.data(),0x188)^0x79241638,
                            Get<int32_t>(heap.component.data(),0x18c));
    return registration;
  }
  void QueueSource(SourceRecord& record,uint32_t kind,const std::array<float,4>& info) override {Log(2,kind,&record,nullptr,info);}
  void QueuePosition(uint32_t key,const std::array<float,4>& info) override {Log(3,key,nullptr,nullptr,info);}
  void RegistrationFailed(const char* name,int32_t status) override {Log(4,std::bit_cast<uint32_t>(status),nullptr,name);}
  void SetDefaultListener(SourceRecord& record,uint32_t enabled) override {Log(5,enabled,&record);}
} env;
MSABI const float* Normalize(const void* root,float* output) {
  const size_t index=size_t(root==heap.roots[1].data());env.errors+=root!=heap.roots[index].data();
  std::array<float,16> scratch;const auto result=env.NormalizeTransform(env.roots[index],scratch);
  std::memcpy(output,result.data(),64);return output;
}
MSABI bool Create(void* manager,uint32_t* handle,float* root,const char* name,uint32_t flags,uint32_t owner) {
  env.errors+=manager!=reinterpret_cast<void*>(ts::Oracle::get().exe.base+0xc0de040)||flags!=7;
  const bool result=CreatePoolSource(*env.pool,*handle,std::span<const float,16>(root,16),name,flags,owner,env);
  env.Sync();return result;
}
MSABI uint32_t Frame(void* manager) {
  env.errors+=manager!=reinterpret_cast<void*>(ts::Oracle::get().exe.base+0x9f740f0);return env.AllocateSharedSlot();
}
MSABI void Activate(void* manager,int32_t frame) {
  env.errors+=manager!=reinterpret_cast<void*>(ts::Oracle::get().exe.base+0x9f740f0);env.RetainSharedSlot(frame);
}
}
int main() {
  auto& o=ts::Oracle::get();o.fn<MSABI void (*)()>(0x294fa0)();
  o.exe.patch_jump(0x404800,(const void*)&Normalize);o.exe.patch_jump(0x2d4ea40,(const void*)&Create);
  o.exe.patch_jump(0x2d55fb0,(const void*)&Frame);o.exe.patch_jump(0x2d56160,(const void*)&Activate);
  const auto native=o.fn<MSABI void (*)(void*,uint32_t*)>(0x2d37330);
  o.exe.ref<SourceRecord*>(0xc0de078)=heap.records.data();o.exe.ref<SourceSlot*>(0xc0de080)=heap.slots.data();
  o.exe.ref<uint32_t>(0xc0de074)=Count;
  o.exe.ref<uint8_t*>(0x9f73ce8)=heap.flags48.data();o.exe.ref<uint8_t*>(0x9f73938)=heap.flag4.data();
  std::mt19937 rng(0x2d37330);size_t checks=0,bad=0,calls=0,normalized=0,frameQueries=0;
  const auto check=[&](bool good,unsigned n,unsigned step,const char* label) {
    ++checks;if(!good&&bad++<8)std::printf("scene%u step%u %s differs\n",n,step,label);
  };
  for(unsigned n=0;n<20000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;++i)bytes[i]=uint8_t(rng());
    for(size_t i=0;i<Count;++i) {
      heap.slots[i].next=i+1<Count?&heap.slots[i+1]:nullptr;heap.slots[i].generation=uint16_t(1+rng()%0x7fff);
    }
    for(size_t i=0;i<2;++i) {
      for(size_t k=0;k<16;++k)Put(heap.roots[i].data(),k*4,float(int32_t(rng()%1000)-500)/32);
      heap.roots[i][0x5f]=rng()%3?uint8_t(1+rng()%255):0;
      Put(heap.actors[i].data(),0,n%7==0?nullptr:heap.roots[(n+i)%2].data());
      Put(heap.actors[i].data(),0xb8,i?"Miles":"Peter");
    }
    Put(heap.component.data(),0x10,heap.actors[0].data());
    Put(heap.component.data(),0x18c,n%3==0?-1:int32_t(rng()));
    auto* records=reinterpret_cast<uint8_t*>(heap.records.data());
    const bool recordAliases=n%11==0;
    auto* flags48=recordAliases?records:heap.flags48.data();auto* flag4=recordAliases?records:heap.flag4.data();
    const size_t flagStride=recordAliases?sizeof(SourceRecord):n%4==0?0:0x4c+rng()%8;
    const size_t byteStride=recordAliases?sizeof(SourceRecord):n%5==0?0:5+rng()%7,activityStride=n%6==0?0:16+rng()%9;
    auto* activity=recordAliases?records:n%9==0?heap.component.data()+0x180:heap.activity.data();
    const size_t activeSize=recordAliases?sizeof(heap.records):n%9==0?0x18:heap.activity.size();
    const size_t activeStride=recordAliases?sizeof(SourceRecord):n%9==0?0:activityStride;
    o.exe.ref<uint8_t*>(0x9f73ce8)=flags48;o.exe.ref<uint8_t*>(0x9f73938)=flag4;
    o.exe.ref<uint64_t>(0x9f73cf0)=flagStride;o.exe.ref<uint64_t>(0x9f73940)=byteStride;
    o.exe.ref<uint8_t*>(0x9f740f8)=activity;o.exe.ref<uint64_t>(0x9f74100)=activeStride;
    ActorSourceProperties properties{{{flags48,recordAliases?sizeof(heap.records):heap.flags48.size()},flagStride},
                                      {{flag4,recordAliases?sizeof(heap.records):heap.flag4.size()},byteStride},
                                      {{activity,activeSize},activeStride}};
    SourcePool pool{heap.records,heap.slots,n%13==0?nullptr:heap.slots.data(),uint32_t(rng()),heap.status,0,0,{}};
    for(unsigned step=0;step<10;++step) {
      env.pool=&pool;env.component=nullptr;env.LoadActors();env.Sync();env.calls.clear();env.errors=0;
      env.mutations=rng()%16;env.normalResult=rng()%3;env.frameResult=rng();env.registration=int32_t(rng()%5)-2;
      env.outAliasesValue=n%4==0;
      uint32_t* out=n%4==0?reinterpret_cast<uint32_t*>(heap.component.data()+0x188):&heap.out[1];
      const auto before=heap;const auto beforePool=pool;
      native(heap.component.data(),out);const auto after=heap;const auto afterPool=pool;
      const auto nativeCalls=env.calls;const auto nativeErrors=env.errors;
      heap=before;pool=beforePool;env.LoadActors();auto component=env.LoadComponent();env.component=&component;
      env.calls.clear();env.errors=0;
      uint32_t& portedOut=n%4==0?component.value:*out;
      CreateActorSource(component,portedOut,pool,properties,env);env.Sync();env.component=nullptr;
      if(bad<2&&std::memcmp(&heap,&after,sizeof heap)) {
        const auto* expected=reinterpret_cast<const uint8_t*>(&after);unsigned shown=0;
        for(size_t at=0;at<sizeof heap&&shown<10;++at)if(bytes[at]!=expected[at]) {
          std::printf(" heap+%zx native%02x port%02x\n",at,expected[at],bytes[at]);++shown;
        }
      }
      check(std::memcmp(&heap,&after,sizeof heap)==0,n,step,"whole actor/component/root/source/properties/output/guards");
      check(pool.free==afterPool.free&&pool.active==afterPool.active,n,step,"retained source pool lifetime");
      check(env.calls==nativeCalls,n,step,"identity/matrix/name/property/activation service order");
      check(!nativeErrors&&!env.errors,n,step,"native boundary arguments");
      calls+=nativeCalls.size();for(const auto& call:nativeCalls){normalized+=call.kind==0;frameQueries+=call.kind==7||call.kind==8;}
    }
  }
  std::printf("actor-source200000 retained creates/%zu normalizations/%zu shared-slot services/%zu calls/%zu checks/%zu differences\n",
              normalized,frameQueries,calls,checks,bad);
  return bad?1:0;
}
