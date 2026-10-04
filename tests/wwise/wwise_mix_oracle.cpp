// Original4db8a30/4db92a0/4db9730 and complete panner/accumulation query; actual services controlled.
#include "msm2/wwise_mix.h"
#include "msm2/wwise_matrix.h"
#include "oracle.h"
#include "tse/simd.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
namespace {
struct Call {
  uint32_t kind,key,flag;
  std::array<uint32_t,5> values;
  bool operator==(const Call&) const = default;
};
struct Tables {
  std::array<std::array<PanVector,9>,8> pairs;
  std::array<PanVector,32> samples;
} tables;
struct Env : VoiceGainEnv {
  bool pairsAvailable=true,samplesAvailable=true,parameterFound=true,parameterWrites=true;
  uint32_t sampleCount=4;
  float parameterValue=0;
  uint32_t busConfig=0;
  bool deviceAvailable=true;
  VoicePanDevice panDevice{};
  bool maximumOverride=false;
  bool OverrideMaximum() override {calls.push_back({7,uint32_t(maximumOverride),0,{}});return maximumOverride;}
  std::vector<Call> calls;
  uint32_t BusChannelConfig() override {calls.push_back({4,busConfig,0,{}});return busConfig;}
  void DeviceQuery() {calls.push_back({5,0,0,{}});}
  void DeviceResolve() {calls.push_back({6,uint32_t(deviceAvailable),0,{}});}
  const VoicePanDevice* Device() override {
    DeviceQuery();DeviceResolve();return deviceAvailable?&panDevice:nullptr;
  }
  std::span<const PanVector> HorizontalPairs(uint32_t config) override {
    calls.push_back({0,config,0,{}});const uint32_t count=config&255;
    return pairsAvailable?std::span(tables.pairs[count]).first(count<4?count+2:count):std::span<const PanVector>{};
  }
  std::span<const PanVector> SpreadSamples(uint32_t count,bool three) override {
    calls.push_back({1,count,uint32_t(three),{}});
    return samplesAvailable?std::span(tables.samples).first(sampleCount):std::span<const PanVector>{};
  }
  bool BlendParameter(float input,float& value) override {
    calls.push_back({3,std::bit_cast<uint32_t>(input),std::bit_cast<uint32_t>(value),{}});
    if(parameterWrites)value=parameterValue;
    return parameterFound;
  }
} env;
const void* device;
const void* parameters;
const void* source;
const void* overrideIdentity;
uint32_t control,accum;
size_t boundaryBad=0;
struct SampleRecord { const PanVector* data;uint32_t count,reserved; };
MSABI const void* Pairs(const void* d,uint32_t config) {
  boundaryBad+=d!=device;const auto result=env.HorizontalPairs(config);return result.empty()?nullptr:result.data();
}
MSABI const void* Samples(const void* d,uint32_t count,uint8_t three) {
  boundaryBad+=d!=device;const auto result=env.SpreadSamples(count,three);
  static SampleRecord record;record={result.data(),uint32_t(result.size()),0};return result.empty()?nullptr:&record;
}
MSABI bool Parameter(const void* node,uint32_t property,uint32_t id,uint32_t accumulation,float input,float* value) {
  boundaryBad+=node!=parameters || property!=23 || id!=control || accumulation!=accum;
  return env.BlendParameter(input,*value);
}
MSABI uint32_t* BusConfig(const void* node,uint32_t* out) {
  boundaryBad+=node!=source;*out=env.BusChannelConfig();return out;
}
MSABI const void* BusDevice(const void* node) {
  boundaryBad+=node!=source;env.DeviceQuery();return &env.panDevice;
}
MSABI const void* ResolveDevice(const void* bus) {
  boundaryBad+=bus!=&env.panDevice;env.DeviceResolve();
  return env.deviceAvailable?static_cast<const uint8_t*>(device)-0xc8:nullptr;
}
MSABI bool OverrideMaximum(const void* receiver) {
  boundaryBad+=receiver!=overrideIdentity;return env.OverrideMaximum();
}
struct MatrixCall {
  uint32_t kind,pool,bytes,alignment;const void* pointer;
  bool operator==(const MatrixCall&) const = default;
};
struct MatrixMemory : VoiceMatrixAllocator {
  alignas(16) std::array<uint8_t,1024> arena;
  VoiceInputMatrix* input=nullptr;VoiceOutputMatrices* output=nullptr;
  bool fail=false,mutate=false;
  std::vector<MatrixCall> calls;
  uint8_t* Allocate(uint32_t pool,uint32_t bytes,uint32_t alignment) override {
    calls.push_back({0,pool,bytes,alignment,nullptr});
    if(bytes>arena.size()-64||alignment!=16)std::abort();
    if(mutate) {input->config^=0x24681357;output->reserved0c^=0x37185924;}
    return fail?nullptr:arena.data()+32;
  }
  void Free(uint32_t pool,uint8_t* pointer) override {
    calls.push_back({1,pool,0,0,pointer});
    if(mutate) {input->state[0x0d-4]^=0x80;output->reserved0c^=0x71925384;}
  }
} matrixMemory;
VoiceMatrixAllocator* activeMemory=nullptr;
MSABI void* MatrixAllocate(uint32_t pool,uint32_t bytes,uint32_t alignment) {
  if(!activeMemory)std::abort();return activeMemory->Allocate(pool,bytes,alignment);
}
MSABI void MatrixFree(uint32_t pool,void* pointer) {
  if(!activeMemory)std::abort();activeMemory->Free(pool,static_cast<uint8_t*>(pointer));
}
template<class T> void Put(void* p,size_t at,T value) {std::memcpy(static_cast<uint8_t*>(p)+at,&value,sizeof value);}
template<class T> T Get(const void* p,size_t offset) { T result;std::memcpy(&result,static_cast<const uint8_t*>(p)+offset,sizeof result);return result; }
struct ObserverState {
  alignas(8) std::array<uint8_t,0x178> voice;
  std::array<std::array<uint8_t,0x128>,3> children;
  std::array<std::array<uint8_t,0x30>,3> contexts;
  std::array<std::array<uint8_t,0xc0>,3> nodes;
  uint32_t receiver,nodeIndex;
  uint8_t* Voice() {return voice.data()+8;}
  bool operator==(const ObserverState&) const = default;
};
struct ObserverCall {
  uint32_t kind,id;uint64_t pointer;
  std::array<uint8_t,0x48> payload;
  bool operator==(const ObserverCall&) const = default;
};
struct ObserverEnv : VoiceMatrixObserverEnv {
  ObserverState state;
  std::vector<ObserverCall> calls;
  uint32_t mutation=0,tick=0;
  size_t errors=0;
  unsigned Context(const std::byte* p) {
    for(unsigned i=0;i<3;++i)if(p==reinterpret_cast<std::byte*>(state.contexts[i].data()))return i;
    ++errors;return 0;
  }
  void Effect(unsigned kind) {
    ++tick;auto* p=state.Voice();
    if(kind==0&&(mutation&1)) {
      Put(p,0x150,state.children[tick%3].data());Put<uint32_t>(p,0x158,tick%3);
    }
    if(kind==0&&(mutation&2))Put(p,0x160,state.contexts[tick%3].data());
    if(kind==1&&(mutation&4))state.receiver=tick&1?0:tick;
    if(kind==1&&(mutation&8))Put(p,0x160,state.contexts[(tick+1)%3].data());
    if(kind>=3&&(mutation&16))Put<uint32_t>(p,0x158,tick^0x12345678);
  }
  std::byte* ObserverNode(VoiceMatrixObserverRecord record) override {
    errors+=record.data()!=reinterpret_cast<std::byte*>(state.Voice());
    const uint32_t index=state.nodeIndex;
    calls.push_back({0,index,uint64_t(record.data()),{}});Effect(0);
    return index<3?reinterpret_cast<std::byte*>(state.nodes[index].data()):nullptr;
  }
  uint64_t PlayingIdentity(std::byte* context) override {
    const unsigned i=Context(context);const uint64_t id=Get<uint64_t>(context,0x18);
    calls.push_back({1,i,uint64_t(context),{}});Effect(1);return id;
  }
  uint32_t BusIdentity(std::byte* context) override {
    unsigned i=0;while(i<3&&context!=reinterpret_cast<std::byte*>(state.nodes[i].data()))++i;
    errors+=i==3;
    const uint32_t id=Get<uint32_t>(context,0);
    calls.push_back({2,id,uint64_t(context),{}});Effect(2);return id;
  }
  void Notify(uint32_t kind,uint32_t id,VoiceMatrixObservation payload) {
    ObserverCall call{kind,id,0,{}};std::memcpy(call.payload.data(),payload.data(),call.payload.size());
    //Native00/10 are unset for playing callbacks; bus clears both. Compare every defined byte.
    if(kind==3) {std::fill_n(call.payload.begin(),8,0);std::fill_n(call.payload.begin()+0x10,8,0);}
    errors+=Get<std::byte*>(payload.data(),0x28)!=reinterpret_cast<std::byte*>(state.Voice()+0xc)||
      Get<std::byte*>(payload.data(),0x30)!=reinterpret_cast<std::byte*>(state.Voice()+0x14)||
      Get<std::byte*>(payload.data(),0x38)!=reinterpret_cast<std::byte*>(state.Voice());
    calls.push_back(call);Effect(kind);
  }
  void NotifyPlaying(uint32_t id,VoiceMatrixObservation payload) override {Notify(3,id,payload);}
  void NotifyBus(uint32_t id,VoiceMatrixObservation payload) override {Notify(4,id,payload);}
} observerEnv;
MSABI void* ObserverNode(void* voice) {
  return observerEnv.ObserverNode(VoiceMatrixObserverRecord(static_cast<std::byte*>(voice),0x168));
}
MSABI uint64_t ObserverPlaying(std::byte* context) {return observerEnv.PlayingIdentity(context);}
MSABI uint32_t ObserverBus(std::byte* context) {return observerEnv.BusIdentity(context);}
const void* observerPlayingManager;const void* observerBusManager;
MSABI void ObserverNotifyPlaying(const void* manager,uint32_t id,std::byte* payload) {
  observerEnv.errors+=manager!=observerPlayingManager;observerEnv.NotifyPlaying(id,VoiceMatrixObservation(payload,0x48));
}
MSABI void ObserverNotifyBus(const void* manager,uint32_t id,std::byte* payload) {
  observerEnv.errors+=manager!=observerBusManager;observerEnv.NotifyBus(id,VoiceMatrixObservation(payload,0x48));
}
struct UpdateState {
  alignas(16) std::array<uint8_t,0x1b8> root;
  alignas(16) std::array<uint8_t,0x50> inputs;
  alignas(16) std::array<uint8_t,0x1e0> routing;
  alignas(16) std::array<std::array<uint8_t,0x128>,4> children;
  alignas(16) std::array<uint8_t,0x8000> heap;
  std::array<uint8_t,0x30> object;
  std::array<uint8_t,0xa0> listener;
  std::array<uint8_t,0x38> overrideObject;
  std::array<AttenuationRay,8> rays;
  uint32_t used,receiver;
  bool aliasInputs;
  uint8_t* Root() {return root.data()+8;}
  uint8_t* Inputs() {return aliasInputs?children[3].data()+0x58:inputs.data()+8;}
  uint8_t* Routing() {return routing.data()+8;}
  bool operator==(const UpdateState& b) const {
    return root==b.root&&inputs==b.inputs&&routing==b.routing&&children==b.children&&heap==b.heap&&
      object==b.object&&listener==b.listener&&overrideObject==b.overrideObject&&
      std::memcmp(rays.data(),b.rays.data(),sizeof rays)==0&&used==b.used&&receiver==b.receiver&&aliasInputs==b.aliasInputs;
  }
};
struct UpdateEnv : VoiceUpdateEnv {
  UpdateState state;
  ts::Oracle* oracle=nullptr;
  std::array<uint8_t,16> originalSelect{};
  bool native=false,failInput=false,failOutput=false,objectFound=true,listenerFound=true;
  uint32_t mutation=0,tick=0;
  std::byte* lastChild=nullptr;
  size_t errors=0;
  std::vector<std::vector<uint64_t>> calls;
  VoiceUpdateRecord Root() {return VoiceUpdateRecord(reinterpret_cast<std::byte*>(state.Root()),0x1a8);}
  void Effect(uint32_t kind) {
    ++tick;
    if(kind<=2&&(mutation&1))Put(state.Inputs(),0x18,uint8_t(tick%3));
    if(kind<=2&&(mutation&2))state.Inputs()[0x28]^=1;
    if(kind==3&&(mutation&4))state.children[0][0x70]^=1;
    if(kind>=5&&(mutation&8))state.children[3][0x118]^=1;
  }
  uint32_t SelectRays(VoiceUpdateRecord root,std::span<std::byte,0x10> header,
    std::span<const AttenuationRay*> rays,std::span<float> gains,float& minimum,uint32_t& minimumIndex,
    const float& threshold) override {
    errors+=root.data()!=reinterpret_cast<std::byte*>(state.Root())||header.data()!=reinterpret_cast<std::byte*>(state.Routing()+0x198)||
      &minimum!=reinterpret_cast<float*>(state.Inputs()+0x1c)||&minimumIndex!=reinterpret_cast<uint32_t*>(state.Inputs()+0x20);
    uint32_t count=0;
    if(native) {
      std::memcpy(reinterpret_cast<void*>(oracle->exe.base+0x4dbaa70),originalSelect.data(),originalSelect.size());
      const auto select=oracle->fn<MSABI uint32_t (*)(void*,void*,const AttenuationRay**,float*,float*,uint32_t*)>(0x4dbaa70);
      count=select(root.data(),header.data(),rays.data(),gains.data(),&minimum,&minimumIndex);
      oracle->exe.patch_jump(0x4dbaa70,(const void*)nativeSelect);
    } else {
      auto selected=SelectListenerRays({Get<const AttenuationRay*>(header.data(),0),Get<uint32_t>(header.data(),8)},
        Get<uint64_t>(root.data(),0x180),Get<uint32_t>(root.data(),0x1a4),Get<float>(root.data(),0x14),threshold);
      count=selected.rays.size();minimum=selected.minimum;minimumIndex=selected.minimumIndex;
      for(uint32_t i=0;i<count;++i) {rays[i]=selected.rays[i].ray;gains[i]=selected.rays[i].gain;}
    }
    std::vector<uint64_t> call{0,uint64_t(root.data()),uint64_t(header.data()),count,std::bit_cast<uint32_t>(minimum),minimumIndex};
    for(uint32_t i=0;i<count;++i) {call.push_back(uint64_t(rays[i]));call.push_back(std::bit_cast<uint32_t>(gains[i]));}
    calls.push_back(std::move(call));Effect(0);return count;
  }
  static MSABI uint32_t nativeSelect(void*,void*,const AttenuationRay**,float*,float*,uint32_t*);
  uint8_t SpreadOverride(std::byte* context) override {
    errors+=context!=reinterpret_cast<std::byte*>(state.overrideObject.data());
    const auto value=Get<uint8_t>(context,8);calls.push_back({1,uint64_t(context),value});Effect(1);return value;
  }
  std::byte* ListenerObject(uint64_t key) override {
    calls.push_back({2,key});Effect(2);
    Put(state.object.data(),0x20,listenerFound?state.listener.data():nullptr);
    return objectFound?reinterpret_cast<std::byte*>(state.object.data()):nullptr;
  }
  uint8_t* Allocate(uint32_t pool,uint32_t bytes,uint32_t alignment) override {
    auto* pointer=state.heap.data()+state.used;
    errors+=alignment!=16||bytes>state.heap.size()-state.used;
    const bool fail=pool==6?failInput:failOutput;
    calls.push_back({3,pool,bytes,alignment,fail?0:uint64_t(pointer)});
    if(!fail)state.used+=(bytes+15)&~15u;
    Effect(3);return fail?nullptr:pointer;
  }
  void Free(uint32_t pool,uint8_t* pointer) override {
    calls.push_back({4,pool,uint64_t(pointer)});Effect(4);
    if(mutation&16)state.children[3][0x104]^=0x40;
  }
  void PrepareFrames(const SpatialFrame& base,std::span<const AttenuationRay* const> rays,uint8_t transform,
    uint8_t type,std::byte* listener,std::byte* spread,std::byte* focus,std::span<SpatialFrame> frames) override {
    errors+=listener!=reinterpret_cast<std::byte*>(state.listener.data())||frames.size()!=rays.size();
    std::vector<uint64_t> call{5,uint64_t(&base),rays.size(),transform,type,uint64_t(listener),uint64_t(spread),uint64_t(focus)};
    const auto* words=reinterpret_cast<const uint32_t*>(&base);
    for(unsigned i=0;i<sizeof base/4;++i)call.push_back(words[i]);
    for(unsigned i=0;i<rays.size();++i) {
      call.push_back(uint64_t(rays[i]));frames[i]=base;
      frames[i].position[0]=simd::add_ss(base.position[0],float(i));
      frames[i].channelMask^=type|uint32_t(transform)<<8;
    }
    calls.push_back(std::move(call));Effect(5);
    if(mutation&32)Put(state.Inputs(),0x18,uint8_t((type+1)%3));
    if(mutation&512)Put(reinterpret_cast<uint8_t*>(const_cast<SpatialFrame*>(&base))-0x28,0x70,uint8_t((transform+2)%3));
  }
  void ChannelGains(std::byte* listener,std::span<const AttenuationRay* const> rays,std::span<const float> gains,
    std::span<const SpatialFrame> frames,uint8_t force,uint32_t input,VoiceUpdateRecord root,std::byte* child) override {
    errors+=listener!=reinterpret_cast<std::byte*>(state.listener.data())||root.data()!=reinterpret_cast<std::byte*>(state.Root())||
      frames.size()!=rays.size()||gains.size()!=rays.size();
    std::vector<uint64_t> call{6,uint64_t(listener),rays.size(),force,input,uint64_t(root.data()),uint64_t(child),
      uint64_t(Get<float*>(child,0x108)),uint64_t(Get<float*>(child,0x110))};
    for(unsigned i=0;i<rays.size();++i) {
      call.push_back(uint64_t(rays[i]));call.push_back(std::bit_cast<uint32_t>(gains[i]));
      const auto* words=reinterpret_cast<const uint32_t*>(&frames[i]);
      for(unsigned j=0;j<sizeof(SpatialFrame)/4;++j)call.push_back(words[j]);
    }
    calls.push_back(std::move(call));
    lastChild=child;
    const uint32_t config=Get<uint32_t>(child,0xc8);
    const uint32_t output=((config&0xf00)==0x300?Get<uint32_t>(child,0xd0):config)&255;
    auto* matrix=Get<float*>(child,0x108);
    for(unsigned i=0;i<((output+7)&~7u)*(input&255);++i)
      matrix[i]=simd::add_ss(gains[i%gains.size()],frames[i%frames.size()].position[0]);
    Effect(6);
    if(mutation&1024)Put(child,0xd0,Get<uint32_t>(child,0xd0)^0x40000000u);
    const auto index=size_t(child-reinterpret_cast<std::byte*>(state.children.data()))/0x128;
    if(mutation&64)Put<uint32_t>(state.Root(),0x158,index+1);
    else if(mutation&128)Put<uint32_t>(state.Root(),0x158,4);
  }
  void Observe(const uint32_t& receiver,VoiceUpdateRecord root) override {
    errors+=&receiver!=&state.receiver||root.data()!=reinterpret_cast<std::byte*>(state.Root());
    calls.push_back({7,receiver,uint64_t(root.data())});Effect(7);
    if(mutation&256)state.children[3][0x118]^=1;
    if(mutation&2048)Put<uint32_t>(lastChild,0xc8,0x100);
    if((mutation&4096)&&(Get<uint32_t>(lastChild,0xd0)&255)>1)Put(lastChild,0xd0,Get<uint32_t>(lastChild,0xd0)-1);
    if(mutation&8192) {
      const auto current=Get<float*>(lastChild,0x108),previous=Get<float*>(lastChild,0x110);
      Put(lastChild,0x108,previous);Put(lastChild,0x110,current);
    }
  }
} updateEnv;
MSABI uint32_t UpdateEnv::nativeSelect(void* root,void* header,const AttenuationRay** rays,float* gains,float* minimum,uint32_t* index) {
  const auto capacity=Get<uint32_t>(header,8);
  return updateEnv.SelectRays(VoiceUpdateRecord(static_cast<std::byte*>(root),0x1a8),
    std::span<std::byte,0x10>(static_cast<std::byte*>(header),0x10),{rays,capacity},{gains,capacity},*minimum,*index,
    updateEnv.oracle->exe.ref<float>(0xaaaf1c8));
}
MSABI uint8_t UpdateOverride(std::byte* context) {return updateEnv.SpreadOverride(context);}
MSABI std::byte* UpdateListener(const void* registry,uint64_t key) {
  updateEnv.errors+=registry!=updateEnv.state.object.data();return updateEnv.ListenerObject(key);
}
MSABI void UpdateFrames(const SpatialFrame* base,uint32_t count,const AttenuationRay** rays,uint8_t transform,uint8_t type,
  std::byte* listener,std::byte* spread,std::byte* focus,SpatialFrame* out) {
  updateEnv.PrepareFrames(*base,{rays,count},transform,type,listener,spread,focus,{out,count});
}
MSABI void UpdateGains(std::byte* listener,uint32_t count,const AttenuationRay** rays,const float* gains,const SpatialFrame* frames,
  uint8_t force,uint32_t input,std::byte* root,std::byte* child) {
  updateEnv.ChannelGains(listener,{rays,count},{gains,count},{frames,count},force,input,VoiceUpdateRecord(root,0x1a8),child);
}
MSABI void UpdateObserve(uint32_t* receiver,std::byte* root) {updateEnv.Observe(*receiver,VoiceUpdateRecord(root,0x1a8));}
}
int main() {
  auto& o=ts::Oracle::get();*reinterpret_cast<uint8_t*>(o.exe.base+0x50672d0)=0xc3;
  o.exe.set_import("vcruntime140.dll!memcpy",o.crt<const void*>("memcpy"));
  o.exe.set_import("vcruntime140.dll!memset",o.crt<const void*>("memset"));
  o.exe.patch_jump(0x4dc4ac0,(const void*)&Pairs);o.exe.patch_jump(0x4dc7bf0,(const void*)&Samples);
  o.exe.patch_jump(0x4d77560,(const void*)&Parameter);
  o.exe.patch_jump(0x4e21d00,(const void*)&BusConfig);o.exe.patch_jump(0x4e21cf0,(const void*)&BusDevice);
  o.exe.patch_jump(0x4dcdce0,(const void*)&ResolveDevice);
  const auto build=o.fn<MSABI void (*)(uint32_t,const float*,void*)>(0x4dc1f20);
  const auto mix=o.fn<MSABI void (*)(const void*,const SpatialFrame*,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,const void*,const void*,float*)>(0x4db8a30);
  const auto voiceMix=o.fn<MSABI void (*)(uint8_t,uint32_t,const void*,void*)>(0x4db92a0);
  const auto mergeSettings=o.fn<MSABI void (*)(void*,const ChannelMixSettings*)>(0x4e3ade0);
  const auto gainMix=o.fn<MSABI void (*)(const void*,uint32_t,const void*,const float*,const SpatialFrame*,uint8_t,
                                        uint32_t,const void*,void*)>(0x4db9730);
  const std::array<float,3> angles{0.7f,1.6f,2.6f};
  for(uint32_t count=2;count<=7;++count) { auto* ptr=tables.pairs[count].data();build(0x100|count,angles.data(),&ptr); }
  std::mt19937 rng(0x4db8a30);
  constexpr uint32_t masks[]={4,3,7,0x603,0x607,0x633,0x637};
  constexpr float knobs[]={0,0.25f,0.5f,0.75f,1};
  constexpr float blends[]={-1,0,0.25f,0.5f,1,1.5f};
  size_t checks=0,bad=0,frameCount=0,serviceCalls=0,blendCalls=0,voiceCalls=0,gainCalls=0,gainFrames=0,overrides=0,mergeCases=0,mergeAliases=0;
  const auto check=[&](bool good,unsigned mode,unsigned scene,const char* label) {
    ++checks;if(!good && bad++<12)std::printf("mode%u scene%u %s differs\n",mode,scene,label);
  };
  const auto oldCsr=simd::getcsr();
  for(unsigned mode=0;mode<2;++mode) {
    simd::setcsr(mode?0x9fc0:0x1f80);
    for(unsigned n=0;n<10000;++n) {
      const uint32_t baseCount=1+rng()%7,spatialCount=1+rng()%baseCount,outCount=1+rng()%7,count=1+rng()%8;
      const uint32_t baseInput=0x100|baseCount|(masks[baseCount-1]<<12),spatialInput=0x100|spatialCount|(masks[spatialCount-1]<<12);
      const uint32_t output=0x100|outCount|(masks[outCount-1]<<12),perFrame=MatrixSize(baseInput,output);
      ChannelMixSettings settings;auto* bytes=reinterpret_cast<uint8_t*>(&settings);
      for(size_t i=0;i<sizeof settings;++i)bytes[i]=uint8_t(rng());
      settings.center=knobs[rng()%5];settings.x=knobs[rng()%5];settings.y=knobs[rng()%5];settings.z=knobs[rng()%5];
      settings.blend=blends[rng()%6];settings.panMode=uint8_t(rng()%4);settings.spreadCorrection=uint8_t(rng()%2);
      settings.minimumControl=uint8_t(rng()%2);if(n%37==0)settings.blend=std::bit_cast<float>(0x7fc29615u);
      std::vector<SpatialFrame> frames(count);
      for(auto& frame:frames) {
        for(float& p:frame.position)p=float(int32_t(rng()%1025)-512)/64;
        frame.spread=knobs[rng()%5];frame.focus=knobs[rng()%5];frame.minimum=blends[rng()%6];
        if(n%19==0)frame.minimum=std::bit_cast<float>(0x7fc25813u);
      }
      if(n%17==0)frames.front().position={};
      if(n%23==0)frames.front().position={0,-1,0};
      env.pairsAvailable=rng()%8;env.samplesAvailable=rng()%8;env.sampleCount=4*(1+rng()%8);
      for(auto& sample:tables.samples)for(auto& p:sample)p=float(int32_t(rng()%129)-64)/64;
      env.parameterValue=float(int32_t(rng()%201)-50);env.parameterFound=rng()%2;env.parameterWrites=rng()%2;
      if(n%29==0)env.parameterValue=std::bit_cast<float>(0x7fc15933u);
      std::array<uint8_t,0x98> nativeDevice{};nativeDevice[0x30]=uint8_t(rng()%2);device=nativeDevice.data();
      std::array<uint8_t,0x90> nativeParameters{};parameters=rng()%4 ? nativeParameters.data() : nullptr;
      control=rng();accum=rng()%5;o.exe.ref<uint32_t>(0xc2ea1f0)=control;o.exe.ref<uint32_t>(0xc2ea1f4)=accum;
      std::vector<float> expected(size_t(count)*perFrame+16),actual;
      for(auto& f:expected)f=float(int32_t(rng()%257)-128)/128;
      if(n%31==0)for(size_t j=8;j<expected.size()-8;j+=11)expected[j]=std::bit_cast<float>(0xffc17136u);
      actual=expected;env.calls.clear();boundaryBad=0;
      const auto priorFrames=frames;const auto priorSettings=settings;
      mix(&settings,frames.data(),count,baseInput,spatialInput,output,perFrame,device,parameters,expected.data()+8);
      const auto expectedCalls=env.calls;const auto nativeBad=boundaryBad;env.calls.clear();boundaryBad=0;
      MixChannelFrames(settings,frames,baseInput,spatialInput,output,perFrame,nativeDevice[0x30]!=0,parameters!=nullptr,env,
                       std::span(actual).subspan(8,size_t(count)*perFrame));
      if(bad<4 && std::memcmp(expected.data(),actual.data(),expected.size()*4)) {
        for(size_t j=0;j<expected.size();++j)if(std::bit_cast<uint32_t>(expected[j])!=std::bit_cast<uint32_t>(actual[j])) {
          std::printf("  word%zu native%x port%x spreadCorrect%u minControl%u blend%g output%x counts%u/%u\n",j,
                      std::bit_cast<uint32_t>(expected[j]),std::bit_cast<uint32_t>(actual[j]),settings.spreadCorrection,
                      settings.minimumControl,settings.blend,output,baseCount,spatialCount);break;
        }
      }
      frameCount+=count;serviceCalls+=expectedCalls.size();
      for(const auto& call:expectedCalls)blendCalls+=call.kind==3;
      check(std::memcmp(expected.data(),actual.data(),expected.size()*4)==0,mode,n,"whole output/padding/guards");
      check(env.calls==expectedCalls && nativeBad==0 && boundaryBad==0,mode,n,"cache/parameter order and arguments");
      check(std::memcmp(frames.data(),priorFrames.data(),frames.size()*sizeof(SpatialFrame))==0 &&
            std::memcmp(&settings,&priorSettings,sizeof settings)==0,mode,n,"input preservation");

      // Complete enclosing voice dispatch reuses this exact panner/cache/parameter fixture and original helper tree.
      const bool lfeOnly=n%17==0;
      const uint32_t lfeOutput=0x100|(outCount+1)|((masks[outCount-1]|8)<<12);
      const uint32_t lfeInput=(baseInput+1)|0x8000;
      const uint32_t voiceInput=lfeOnly?0x8101:n%4==0?lfeInput:baseInput;
      const uint32_t voiceOutput=lfeOnly?0xb103:n%4==0?lfeOutput:output;
      const uint32_t storedOutput=n%7==0?0x300:voiceOutput,alternate=voiceOutput;
      std::array<uint8_t,0x200> routingDevice{};device=routingDevice.data()+0xc8;
      routingDevice[0xf8]=nativeDevice[0x30];env.panDevice.headphones=routingDevice[0xf8]!=0;
      env.busConfig=n%13==0?0x300:voiceOutput;env.deviceAvailable=rng()%4;
      settings.positioned=uint8_t(lfeOnly?1:rng()%3);const bool force=rng()%2;const uint32_t routingFlags=rng();
      std::array<uint8_t,0x1b0> sourceBody{};source=sourceBody.data();
      std::array<uint8_t,16> sourceOuter{};std::array<uint8_t,0x1d0> sourceInner{};
      Put(sourceBody.data(),0x160,sourceOuter.data());Put(sourceBody.data(),0x1a8,routingFlags);
      Put(sourceOuter.data(),8,sourceInner.data());Put(sourceInner.data(),0x1c0,parameters);
      const uint32_t voiceSize=std::max(MatrixSize(voiceInput,voiceOutput),MatrixSize(alternate,voiceOutput));
      std::vector<float> voiceExpected(voiceSize+16),voiceActual,previous(voiceSize+16);
      for(size_t i=0;i<voiceExpected.size();++i) {
        voiceExpected[i]=float(int32_t(rng()%129)-64)/32;previous[i]=float(int32_t(rng()%257)-128)/64;
      }
      voiceActual=voiceExpected;
      std::array<uint8_t,0x120> nativeVoice{};
      Put(nativeVoice.data(),0x28,frames.front());Put(nativeVoice.data(),0x5c,settings);
      Put(nativeVoice.data(),0xc8,storedOutput);Put(nativeVoice.data(),0xd0,alternate);
      Put(nativeVoice.data(),0x108,voiceExpected.data()+8);Put(nativeVoice.data(),0x110,previous.data()+8);
      const auto beforeVoice=nativeVoice;const auto beforeSource=sourceBody;const auto beforePrevious=previous;
      env.calls.clear();boundaryBad=0;
      voiceMix(uint8_t(force),voiceInput,source,nativeVoice.data());
      const auto nativeVoiceCalls=env.calls;const auto voiceBad=boundaryBad;env.calls.clear();boundaryBad=0;
      VoiceChannelMatrix state{frames.front(),settings,storedOutput,alternate,routingFlags,parameters!=nullptr,
                                std::span(voiceActual).subspan(8,voiceSize),std::span(previous).subspan(8,voiceSize)};
      UpdateVoiceChannelMatrix(force,voiceInput,state,env);
      check(std::memcmp(voiceExpected.data(),voiceActual.data(),voiceExpected.size()*4)==0,mode,n,"voice whole output/padding/guards");
      check(env.calls==nativeVoiceCalls&&voiceBad==0&&boundaryBad==0,mode,n,"voice bus/device/panner/parameter order and arguments");
      check(nativeVoice==beforeVoice&&sourceBody==beforeSource&&previous==beforePrevious,mode,n,"voice/source/previous preservation");
      voiceCalls+=nativeVoiceCalls.size();

      // Complete gain caller and its actual4d6ab60 query; mode/property/vf6 fixture remains unmodified native code.
      std::array<uint8_t,16> modeOuter{};std::array<uint8_t,0x40> modeNode{};
      std::array<const void*,7> overrideVtable{};overrideVtable[6]=reinterpret_cast<const void*>(&OverrideMaximum);
      const void* overrideObject=overrideVtable.data();overrideIdentity=&overrideObject;
      const bool hasOverride=rng()%2;env.maximumOverride=rng()%2;const uint8_t authoredMode=uint8_t(rng());
      Put(sourceInner.data(),8,modeOuter.data());Put(modeOuter.data(),8,modeNode.data());modeNode[0x3a]=authoredMode;
      Put(sourceInner.data(),0x1c8,hasOverride?overrideIdentity:nullptr);
      const bool panning=rng()%2;
      const uint32_t gainMask=n%3==0?(voiceOutput>>12):((masks[rng()%7]|(rng()%2?8:0))&uint32_t(rng()));
      const uint32_t gainConfig=0x100|std::popcount(gainMask)|(gainMask<<12);
      std::vector<float> outputGains(std::popcount(gainMask));
      for(auto& g:outputGains)g=float(int32_t(rng()%257)-128)/64;
      const bool haveOutputGains=n%5!=0&&!outputGains.empty();
      std::array<uint8_t,0x98> gainState{};
      gainState[0x94]=uint8_t(panning);Put(gainState.data(),0x30,haveOutputGains?outputGains.data():nullptr);
      Put(gainState.data(),0x38,gainConfig);
      std::vector<float> weights(count);
      for(auto& w:weights)w=float(int32_t(rng()%257)-128)/64;
      if(n%19==0)weights[0]=std::bit_cast<float>(0x7fc34261u);
      if(n%41==0)weights.back()=std::bit_cast<float>(0x80000001u);
      if(n%53==0)weights.back()=std::bit_cast<float>(0xff800000u);
      voiceActual=voiceExpected;
      const bool gainAlias=n%29==0,previousAlias=n%37==0;
      Put(nativeVoice.data(),0x110,previousAlias?voiceExpected.data()+8:previous.data()+8);
      state.previous=previousAlias?std::span(voiceActual).subspan(8,voiceSize):std::span(previous).subspan(8,voiceSize);
      state.current=std::span(voiceActual).subspan(8,voiceSize);
      const auto beforeGainState=gainState;const auto beforeGainVoice=nativeVoice;const auto beforeGainInner=sourceInner;
      const auto beforeGainFrames=frames;const auto beforeWeights=weights,beforeOutputGains=outputGains;
      env.calls.clear();boundaryBad=0;
      gainMix(gainState.data(),count,nullptr,gainAlias?voiceExpected.data()+8:weights.data(),frames.data(),uint8_t(force),
              voiceInput,source,nativeVoice.data());
      const auto nativeGainCalls=env.calls;const auto gainBad=boundaryBad;env.calls.clear();boundaryBad=0;
      VoiceGainSettings gainSettings{panning,haveOutputGains?std::span(outputGains):std::span<const float>{},
                                      gainConfig,authoredMode,hasOverride};
      UpdateVoiceChannelGains(force,voiceInput,frames,
          gainAlias?std::span<const float>(voiceActual).subspan(8,count):std::span<const float>(weights),gainSettings,state,env);
      if(bad<4&&std::memcmp(voiceExpected.data(),voiceActual.data(),voiceExpected.size()*4))
        for(size_t j=0;j<voiceExpected.size();++j)if(std::bit_cast<uint32_t>(voiceExpected[j])!=std::bit_cast<uint32_t>(voiceActual[j])) {
          std::printf("  gain word%zu native%x port%x count%u input%x output%x mode%u pan%u positioned%u alias%u/%u\n",j,
              std::bit_cast<uint32_t>(voiceExpected[j]),std::bit_cast<uint32_t>(voiceActual[j]),count,voiceInput,voiceOutput,
              authoredMode,panning,settings.positioned,gainAlias,previousAlias);break;
        }
      check(std::memcmp(voiceExpected.data(),voiceActual.data(),voiceExpected.size()*4)==0,mode,n,"gain whole output/padding/guards");
      check(env.calls==nativeGainCalls&&gainBad==0&&boundaryBad==0,mode,n,"gain device/panner/parameter/override order and arguments");
      check(gainState==beforeGainState&&nativeVoice==beforeGainVoice&&sourceInner==beforeGainInner&&sourceBody==beforeSource&&
            previous==beforePrevious&&std::memcmp(frames.data(),beforeGainFrames.data(),frames.size()*sizeof(SpatialFrame))==0&&
            std::memcmp(weights.data(),beforeWeights.data(),weights.size()*4)==0&&
            std::memcmp(outputGains.data(),beforeOutputGains.data(),outputGains.size()*4)==0,mode,n,"gain state/input preservation");
      gainCalls+=nativeGainCalls.size();gainFrames+=count;
      for(const auto& call:nativeGainCalls)overrides+=call.kind==7;

      //Retained cached settings, including self-aliases and raw flag/float payloads; full native leaf unmodified.
      for(unsigned round=0;round<16;++round) {
        ChannelMixSettings contribution;auto* p=reinterpret_cast<uint8_t*>(&contribution);
        for(size_t j=0;j<sizeof contribution;++j)p[j]=uint8_t(rng());
        if(round%3==0)contribution.minimumIndex=UINT32_MAX;
        if(round%7==0)state.settings.minimumIndex=UINT32_MAX;
        if(round%11==0)contribution.minimum=std::bit_cast<float>(0x7fc43713u);
        if(round%13==0)contribution.center=std::bit_cast<float>(0xffc13678u);
        Put(nativeVoice.data(),0x5c,state.settings);
        auto portVoice=nativeVoice;const auto beforeContribution=contribution;
        const bool mergeAlias=(n+round)%5==0;
        mergeSettings(nativeVoice.data(),mergeAlias?reinterpret_cast<const ChannelMixSettings*>(nativeVoice.data()+0x5c):&contribution);
        MergeVoiceChannelSettings(state.settings,mergeAlias?state.settings:contribution);
        Put(portVoice.data(),0x5c,state.settings);
        check(portVoice==nativeVoice,mode,n,"cached settings full voice/flags/float/alias");
        check(std::memcmp(&contribution,&beforeContribution,sizeof contribution)==0,mode,n,"cached settings contribution preservation");
        ++mergeCases;mergeAliases+=mergeAlias;
      }
    }
  }
  simd::setcsr(oldCsr);

  //Real native matrix allocation/release bodies; only their pool5/6 allocator services are controlled.
  o.exe.patch_jump(0x4cec970,(const void*)&MatrixAllocate);o.exe.patch_jump(0x4cec920,(const void*)&MatrixFree);
  const auto resetInput=o.fn<MSABI uint32_t (*)(VoiceInputMatrix*,uint32_t)>(0x4e374e0);
  const auto ensureOutput=o.fn<MSABI uint32_t (*)(VoiceOutputMatrices*,uint32_t,uint32_t)>(0x4e4a650);
  const auto releaseOutput=o.fn<MSABI void (*)(VoiceOutputMatrices*)>(0x4e4a710);
  VoiceInputMatrix inputState;VoiceOutputMatrices outputState;
  for(auto& b:inputState.state)b=uint8_t(rng());
  inputState.config=rng();inputState.allocation=matrixMemory.arena.data()+64;
  outputState={matrixMemory.arena.data()+64,128,uint32_t(rng()),reinterpret_cast<float*>(matrixMemory.arena.data()+64),
                reinterpret_cast<float*>(matrixMemory.arena.data()+128)};
  activeMemory=&matrixMemory;
  size_t matrixCases=0,matrixServices=0,matrixFailures=0,matrixOverlaps=0;
  for(unsigned n=0;n<100000;++n) {
    const uint32_t operation=n%4;
    for(auto& b:matrixMemory.arena)b=uint8_t(rng());
    const bool alias=n%17==0;
    matrixMemory.input=alias&&operation==0?reinterpret_cast<VoiceInputMatrix*>(matrixMemory.arena.data()+32):&inputState;
    matrixMemory.output=alias&&operation!=0?reinterpret_cast<VoiceOutputMatrices*>(matrixMemory.arena.data()+32):&outputState;
    if(matrixMemory.input!=&inputState)std::memcpy(matrixMemory.input,&inputState,sizeof inputState);
    if(matrixMemory.output!=&outputState)std::memcpy(matrixMemory.output,&outputState,sizeof outputState);
    matrixMemory.fail=n%7==0;matrixMemory.mutate=n%3==0;
    const uint32_t requested=(rng()&0xffffff00)|(rng()%9),inputs=rng()%9,outputs=rng()%9;
    if(n%11==0)matrixMemory.output->bytes=((outputs+7)>>3)*inputs*64;
    if(n%13==0)matrixMemory.output->allocation=nullptr;
    if(n%19==0)matrixMemory.output->bytes=0;
    const auto beforeInput=inputState;const auto beforeOutput=outputState;const auto beforeArena=matrixMemory.arena;
    matrixMemory.calls.clear();uint32_t expectedStatus=0;
    if(operation==0)expectedStatus=resetInput(matrixMemory.input,requested);
    else if(operation<3)expectedStatus=ensureOutput(matrixMemory.output,inputs,outputs);
    else releaseOutput(matrixMemory.output);
    const auto expectedInput=inputState;const auto expectedOutput=outputState;const auto expectedArena=matrixMemory.arena;
    const auto expectedServices=matrixMemory.calls;
    inputState=beforeInput;outputState=beforeOutput;matrixMemory.arena=beforeArena;matrixMemory.calls.clear();uint32_t actualStatus=0;
    if(operation==0)actualStatus=ResetVoiceInputMatrix(*matrixMemory.input,requested,matrixMemory);
    else if(operation<3)actualStatus=EnsureVoiceOutputMatrices(*matrixMemory.output,inputs,outputs,matrixMemory);
    else ReleaseVoiceOutputMatrices(*matrixMemory.output,matrixMemory);
    check(expectedStatus==actualStatus,n%4,n,"matrix lifecycle result");
    check(std::memcmp(&inputState,&expectedInput,sizeof inputState)==0&&std::memcmp(&outputState,&expectedOutput,sizeof outputState)==0&&
          matrixMemory.arena==expectedArena,n%4,n,"matrix lifecycle full storage/overlap/padding/guards");
    check(matrixMemory.calls==expectedServices,n%4,n,"matrix lifecycle allocator order/arguments");
    ++matrixCases;matrixServices+=expectedServices.size();matrixFailures+=expectedStatus==2;matrixOverlaps+=alias;
  }
  activeMemory=nullptr;
  std::printf("wwise-mix:20000 complete routing cases/%zu prepared frames/%zu service calls/%zu parameter reads/%zu checks/%zu mismatches\n",
              frameCount,serviceCalls,blendCalls,checks,bad);
  std::printf("voice-matrix20000 complete dispatch cases/%zu services (default/copy/2D/positioned/LFE)/%zu total differences\n",voiceCalls,bad);
  std::printf("voice-gain:20000 complete calls/%zu frames/%zu services/%zu optional overrides/%zu total differences\n",
              gainFrames,gainCalls,overrides,bad);
  std::printf("voice-matrix-life:%zu retained operations/%zu allocator calls/%zu failures/%zu overlapping headers/%zu total differences\n",
              matrixCases,matrixServices,matrixFailures,matrixOverlaps,bad);
  std::printf("voice-settings:%zu retained merges/%zu self-aliases/%zu total differences\n",mergeCases,mergeAliases,bad);
  o.exe.patch_jump(0x4e21ce0,(const void*)&ObserverNode);o.exe.patch_jump(0x4d6a0a0,(const void*)&ObserverBus);
  o.exe.patch_jump(0x4d74500,(const void*)&ObserverNotifyPlaying);o.exe.patch_jump(0x4ddf680,(const void*)&ObserverNotifyBus);
  const auto observe=o.fn<MSABI void (*)(uint32_t*,void*)>(0x4db7520);
  std::array<uintptr_t,2> observerVtable{0,uintptr_t(&ObserverPlaying)};
  observerPlayingManager=observerEnv.state.nodes[0].data();observerBusManager=observerEnv.state.nodes[1].data();
  o.exe.ref<const void*>(0xc2e9cd8)=observerPlayingManager;o.exe.ref<const void*>(0xc2e9ce0)=observerBusManager;
  size_t playingObservers=0,busObservers=0,singleVoices=0,objectFallbacks=0,observerNodes=0;
  for(unsigned n=0;n<100000;++n) {
    auto& state=observerEnv.state;
    if(n%4==0) {
      for(auto& b:state.voice)b=uint8_t(rng());
      for(auto& row:state.children)for(auto& b:row)b=uint8_t(rng());
      for(auto& row:state.contexts)for(auto& b:row)b=uint8_t(rng());
      for(auto& row:state.nodes)for(auto& b:row)b=uint8_t(rng());
    }
    auto* p=state.Voice();
    for(unsigned i=0;i<3;++i) {
      Put(state.contexts[i].data(),0,observerVtable.data());Put(state.contexts[i].data(),8,state.nodes[i].data());
      Put<uint32_t>(state.children[i].data(),0xc8,(rng()%4)*0x100|(rng()%8));
      Put<uint32_t>(state.children[i].data(),0xd0,uint32_t(rng()));
      Put(state.children[i].data(),0x108,n%7==0?p+0xc:state.nodes[i].data());
    }
    Put(p,0x150,state.children[rng()%3].data());Put<uint32_t>(p,0x158,rng()%4);
    Put(p,0x160,state.contexts[rng()%3].data());state.nodeIndex=rng()%5;
    state.receiver=n%3?uint32_t(rng()):0;
    observerEnv.mutation=rng()%32;observerEnv.tick=0;observerEnv.calls.clear();observerEnv.errors=0;
    const auto before=state;
    observe(&state.receiver,p);
    const auto expected=state;const auto expectedCalls=observerEnv.calls;const auto expectedTick=observerEnv.tick;const auto expectedErrors=observerEnv.errors;
    state=before;observerEnv.tick=0;observerEnv.calls.clear();observerEnv.errors=0;
    alignas(8) std::array<std::byte,0x58> scratch;for(auto& b:scratch)b=std::byte(rng());const auto beforeScratch=scratch;
    ObserveVoiceMatrix(state.receiver,VoiceMatrixObserverRecord(reinterpret_cast<std::byte*>(p),0x168),
      VoiceMatrixObservation(scratch.data()+8,0x48),observerEnv);
    check(state==expected,0,n,"matrix observer complete voice/children/context/receiver guards");
    check(observerEnv.calls==expectedCalls&&observerEnv.tick==expectedTick&&!expectedErrors&&!observerEnv.errors,0,n,"matrix observer actual receiver/config/geometry/matrix/context callbacks/order");
    bool preserved=true;for(size_t i=0;i<8;++i)preserved&=scratch[i]==beforeScratch[i];
    if(expectedCalls.back().kind==3)for(size_t i=8;i<16;++i)preserved&=scratch[i]==beforeScratch[i];
    for(size_t i=0x50;i<scratch.size();++i)preserved&=scratch[i]==beforeScratch[i];
    if(expectedCalls.back().kind==3)for(size_t i=0x18;i<0x20;++i)preserved&=scratch[i]==beforeScratch[i];
    check(preserved,0,n,"matrix observer native unset bytes and caller scratch guards");
    playingObservers+=expectedCalls.back().kind==3;busObservers+=expectedCalls.back().kind==4;
    singleVoices+=Get<uint32_t>(before.voice.data()+8,0x158)==1;
    for(const auto& call:expectedCalls)if(call.kind>=3) {
      objectFallbacks+=Get<uint32_t>(call.payload.data(),0x24)==Get<uint32_t>(call.payload.data(),0x20);
      observerNodes+=Get<uint64_t>(call.payload.data(),0x40)!=0;
    }
  }
  check(playingObservers>10000&&busObservers>10000&&singleVoices>10000&&objectFallbacks>10000&&observerNodes>10000,0,0,"matrix observer positive playing/bus/single/object/node coverage");
  std::printf("voice-observer:100000 retained entries/%zu playing/%zu bus/%zu single voices/%zu object/fallback configs/%zu nodes/300001 added checks/%zu combined checks/%zu differences\n",
    playingObservers,busObservers,singleVoices,objectFallbacks,observerNodes,checks,bad);
  updateEnv.oracle=&o;activeMemory=&updateEnv;
  updateEnv.originalSelect=o.exe.ref<std::array<uint8_t,16>>(0x4dbaa70);
  o.exe.patch_jump(0x4dbaa70,(const void*)&UpdateEnv::nativeSelect);
  o.exe.patch_jump(0x4ddaea0,(const void*)&UpdateListener);
  o.exe.patch_jump(0x4db7870,(const void*)&UpdateFrames);
  o.exe.patch_jump(0x4db9730,(const void*)&UpdateGains);
  o.exe.patch_jump(0x4db7520,(const void*)&UpdateObserve);
  const auto update=o.fn<MSABI void (*)(void*,void*,void*,const uint32_t*)>(0x4e3aa80);
  std::array<uintptr_t,7> updateVtable{};updateVtable[6]=uintptr_t(&UpdateOverride);
  auto& minimumGain=o.exe.ref<float>(0xaaaf1c8);minimumGain=std::bit_cast<float>(0x37800000u);
  size_t updateAllocations=0,updateFrames=0,updateGains=0,updateObservers=0,updateAliases=0,updateShortened=0,updateExpanded=0,updateNoListener=0;
  for(unsigned n=0;n<100000;++n) {
    simd::setcsr(n<50000?0x1f80:0x9fc0);
    auto& state=updateEnv.state;
    if(n%4==0) {
      for(auto& b:state.root)b=uint8_t(rng());for(auto& b:state.inputs)b=uint8_t(rng());
      for(auto& b:state.routing)b=uint8_t(rng());for(auto& row:state.children)for(auto& b:row)b=uint8_t(rng());
      for(auto& b:state.heap)b=uint8_t(rng());for(auto& b:state.object)b=uint8_t(rng());
      for(auto& b:state.listener)b=uint8_t(rng());for(auto& b:state.overrideObject)b=uint8_t(rng());
      state.used=0x1000;
      for(unsigned i=0;i<4;++i) {
        auto* child=state.children[i].data();const uint32_t inputs=1+rng()%7,outputs=1+rng()%7;
        Put<uint32_t>(child,0xc8,n%9==0?0x300:0x100|outputs);
        Put<uint32_t>(child,0xd0,0x100|inputs);Put(child,0xf0,state.heap.data()+i*0x300);
        Put(child,0xf8,n%13?state.heap.data()+i*0x300+0x80:nullptr);
        Put<uint32_t>(child,0x100,inputs*(n%9==0?inputs:outputs)*64);
        Put(child,0x108,reinterpret_cast<float*>(state.heap.data()+i*0x300+0x80));
        Put(child,0x110,reinterpret_cast<float*>(state.heap.data()+i*0x300+0x180));
      }
    }
    state.aliasInputs=n%29==0;state.receiver=rng();
    auto* root=state.Root();auto* inputs=state.Inputs();auto* route=state.Routing();
    Put(root,0x150,state.children.data());const uint32_t childCount=rng()%5;Put(root,0x158,childCount);
    Put<uint64_t>(root,0x180,1);Put<uint32_t>(root,0x1a4,rng()%5);
    Put<float>(root,0x14,knobs[rng()%std::size(knobs)]);
    Put<float>(root,0x190,float(rng()%300)-100);Put<float>(root,0x194,float(rng()%300)-100);
    Put(route,0x198,state.rays.data());Put<uint32_t>(route,0x1a0,8);
    Put(state.overrideObject.data(),0,updateVtable.data());state.overrideObject[8]=uint8_t(rng()%255);
    Put(route,0x1c8,n%7?state.overrideObject.data():nullptr);
    Put(state.object.data(),0x20,state.listener.data());o.exe.ref<const void*>(0xc2e9cb8)=state.object.data();
    for(unsigned i=0;i<8;++i) {
      auto& ray=state.rays[i];auto* bytes=reinterpret_cast<uint8_t*>(&ray);for(unsigned j=0;j<sizeof ray;++j)bytes[j]=uint8_t(rng());
      Put(&ray,0x80,uint64_t(n%11?1+rng()%2:2));Put<float>(&ray,0x64,knobs[rng()%std::size(knobs)]);
      ray.dry=knobs[rng()%std::size(knobs)];ray.gameAux=knobs[rng()%std::size(knobs)];ray.userAux=knobs[rng()%std::size(knobs)];
      Put<float>(&ray,0x8c,float(rng()%300)-100);Put<float>(&ray,0x90,float(rng()%300)-100);
    }
    ChannelMixSettings contribution{knobs[rng()%5],knobs[rng()%5],knobs[rng()%5],knobs[rng()%5],knobs[rng()%5],
      uint8_t(rng()%3),uint8_t(rng()%3),uint8_t(rng()),uint8_t(rng()),knobs[rng()%5],uint32_t(rng()),uint8_t(rng()),{}};
    Put(inputs,4,contribution);inputs[0x28]=uint8_t(rng()%3);
    Put(inputs,0x30,n%3?state.object.data():nullptr);Put(inputs,0x38,n%5?state.overrideObject.data():nullptr);
    for(unsigned i=0;i<4;++i) {
      Put<uint32_t>(state.children[i].data(),0x11c,n%3?0x100|uint32_t(1+rng()%7):Get<uint32_t>(state.children[i].data(),0xd0));
      state.children[i][0x118]=uint8_t(rng()%3);
    }
    updateEnv.failInput=n%13==0;updateEnv.failOutput=n%17==0;
    updateEnv.objectFound=n%19!=0;updateEnv.listenerFound=n%23!=0;
    updateEnv.mutation=rng()%16384;updateEnv.native=true;updateEnv.tick=0;updateEnv.lastChild=nullptr;updateEnv.errors=0;updateEnv.calls.clear();
    const auto before=state;
    update(root,inputs,route,n%5?&state.receiver:nullptr);
    const auto expected=state;const auto expectedCalls=updateEnv.calls;const auto expectedTick=updateEnv.tick;const auto expectedErrors=updateEnv.errors;
    state=before;updateEnv.native=false;updateEnv.tick=0;updateEnv.lastChild=nullptr;updateEnv.errors=0;updateEnv.calls.clear();
    UpdateVoiceMatrices(updateEnv.Root(),VoiceUpdateInputs(reinterpret_cast<std::byte*>(inputs),0x40),
      VoiceUpdateRouting(reinterpret_cast<std::byte*>(route),0x1d0),n%5?&state.receiver:nullptr,minimumGain,updateEnv);
    check(state==expected,0,n,"voice update entire root/input/routing/children/heap/guards/history");
    check(updateEnv.calls==expectedCalls,0,n,"voice update complete selector/registry/allocator/frames/gain/observer arguments/order");
    check(updateEnv.tick==expectedTick&&!updateEnv.errors&&!expectedErrors,0,n,"voice update actual boundary/storage identity");
    for(const auto& call:expectedCalls) {updateAllocations+=call[0]==3;updateFrames+=call[0]==5;updateGains+=call[0]==6;updateObservers+=call[0]==7;}
    updateAliases+=state.aliasInputs;updateShortened+=Get<uint32_t>(expected.root.data()+8,0x158)<childCount;
    updateExpanded+=Get<uint32_t>(expected.root.data()+8,0x158)>childCount;updateNoListener+=!updateEnv.objectFound||!updateEnv.listenerFound;
  }
  activeMemory=nullptr;simd::setcsr(oldCsr);
  check(updateAllocations>10000&&updateFrames>10000&&updateGains==updateFrames&&updateObservers>10000&&updateAliases>1000&&
    updateShortened>1000&&updateExpanded>1000&&updateNoListener>1000,0,0,"voice update allocation/failure/dynamic-count/alias/listener/history coverage");
  std::printf("voice-update:100000 retained entries/%zu allocations/%zu frames/%zu gains/%zu observers/%zu aliases/%zu shorten/%zu expand/%zu no listener;300001 added checks/%zu combined checks/%zu differences\n",
    updateAllocations,updateFrames,updateGains,updateObservers,updateAliases,updateShortened,updateExpanded,updateNoListener,checks,bad);
  return bad?1:0;
}
