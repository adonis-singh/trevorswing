#include "msm2/wwise_mix.h"
#include "msm2/wwise_matrix.h"
#include "msm2/wwise_pan2d.h"
#include "tse/simd.h"
#include "../../engine/src/core/lifted/crt.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace msm2::wwise {
namespace {
using simd::add_ss;
using simd::mul_ss;
constexpr float F(uint32_t bits) { return std::bit_cast<float>(bits); }
bool Below(float a,float b) { return simd::comi_ss(simd::set_ss(a),simd::set_ss(b)).cf; }
bool Above(float a,float b) { const auto flags=simd::comi_ss(simd::set_ss(a),simd::set_ss(b));return !flags.cf && !flags.zf; }
float Max(float a,float b) { return simd::cvtss_f32(simd::max_ss(simd::set_ss(a),simd::set_ss(b))); }
float LengthSquared(const SpatialFrame& frame) {
  const auto& p=frame.position;
  return add_ss(add_ss(mul_ss(p[0],p[0]),mul_ss(p[1],p[1])),mul_ss(p[2],p[2]));
}
//Native8c1b1b8/1c4/1cc/1d0/1d4/1d8/1dc polynomial; different final offset from ray-angle acos.
float RearSpread(const SpatialFrame& frame,float length) {
  const float x=mul_ss(simd::div_ss(-1,simd::sqrt_ss(length)),frame.position[1]);
  const float absolute=F(std::bit_cast<uint32_t>(x)&0x7fffffff);
  float p=simd::sub_ss(mul_ss(absolute,F(0x42a8a11b)),F(0x4372b84f));
  p=add_ss(mul_ss(p,absolute),F(0x43836812));p=simd::sub_ss(mul_ss(p,absolute),F(0x43031cc3));
  p=add_ss(mul_ss(p,absolute),F(0x41ed4ad5));p=simd::sub_ss(mul_ss(p,absolute),F(0x3fb9d5d7));
  p=add_ss(mul_ss(p,absolute),F(0x3d06871e));
  if(Below(x,0))p=F(std::bit_cast<uint32_t>(p)^0x80000000);
  return mul_ss(p,F(0x3ea2f983));
}
void Blend(std::span<float> row,std::span<const float> base,float weight) {
  const float other=simd::sub_ss(1,weight);
  const size_t vectorCount=row.size()&~size_t(15);
  //Native vector blocks and scalar tails use opposite multiply operand order, observable with NaN payloads.
  for(size_t i=0;i<vectorCount;++i)row[i]=mul_ss(row[i],weight);
  for(size_t i=vectorCount;i<row.size();++i)row[i]=mul_ss(weight,row[i]);
  for(size_t i=0;i<vectorCount;++i)row[i]=add_ss(mul_ss(base[i],other),row[i]);
  for(size_t i=vectorCount;i<row.size();++i)row[i]=add_ss(mul_ss(other,base[i]),row[i]);
}
}
void MergeVoiceChannelSettings(ChannelMixSettings& voice,const ChannelMixSettings& contribution) {
  voice.center=mul_ss(voice.center,contribution.center);
  voice.x=add_ss(contribution.x,voice.x);voice.y=add_ss(contribution.y,voice.y);voice.z=add_ss(contribution.z,voice.z);
  voice.blend=mul_ss(contribution.blend,voice.blend);
  if(contribution.panMode)voice.panMode=contribution.panMode;
  voice.spreadCorrection&=contribution.spreadCorrection;
  if(Below(contribution.minimum,voice.minimum)||(voice.minimumIndex==UINT32_MAX&&contribution.minimumIndex!=UINT32_MAX)) {
    voice.minimum=contribution.minimum;voice.minimumIndex=contribution.minimumIndex;
  }
  voice.minimumControl|=contribution.minimumControl;
}
void MixChannelFrames(const ChannelMixSettings& settings,std::span<const SpatialFrame> frames,
                      uint32_t baseInput,uint32_t spatialInput,uint32_t output,uint32_t perFrame,
                      bool headphones,bool hasParameters,ChannelMixEnv& env,std::span<float> matrices) {
  if(frames.empty() || perFrame!=MatrixSize(baseInput,output) || perFrame<MatrixSize(spatialInput,output) ||
     matrices.size()<frames.size()*perFrame)
    throw std::invalid_argument("incomplete native channel-frame matrix storage");
  const bool correction=settings.spreadCorrection && (output&0xf00)==0x100;
  const bool rear=(output&0xff9c0000)!=0;
  uint32_t minimumIndex=UINT32_MAX;float minimum=1;
  for(uint32_t i=0;i<frames.size();++i) {
    const auto& frame=frames[i];
    if(!Below(frame.minimum,0) && (minimumIndex==UINT32_MAX || Below(frame.minimum,minimum))) {
      minimum=frame.minimum;minimumIndex=i;
    }
    float spread=frame.spread;
    if(correction) {
      if(!rear) {
        const float length=LengthSquared(frame);
        if(Above(length,0))spread=Max(simd::div_ss(mul_ss(frame.position[1],frame.position[1]),length),spread);
      } else if(Below(frame.position[1],0)) {
        const float length=LengthSquared(frame);
        if(Above(length,0))spread=Max(RearSpread(frame,length),spread);
      }
    }
    PanSpeakers(frame,settings.center,spread,frame.focus,spatialInput,frame.channelMask,output,headphones,env,
                matrices.subspan(size_t(i)*perFrame,perFrame));
  }
  const bool selected=minimumIndex!=UINT32_MAX && (Below(minimum,1) || settings.minimumControl);
  if(!Above(1,settings.blend) && !selected)return;
  std::vector<float> base(perFrame);
  if(selected) {
    const auto& frame=frames[minimumIndex];
    PanSpeakers(frame,settings.center,1,frame.focus,spatialInput,frame.channelMask,output,headphones,env,base);
  } else Pan2D(settings.x,settings.y,settings.z,settings.center,settings.panMode,baseInput,output,base);
  for(uint32_t i=0;i<frames.size();++i) {
    float weight=settings.blend;
    if(!Below(frames[i].minimum,0)) {
      weight=frames[i].minimum;
      if(settings.minimumControl && hasParameters) {
        env.BlendParameter(mul_ss(simd::sub_ss(1,weight),100),weight);
        //Native scales the output even when the parameter lookup reports a miss.
        weight=mul_ss(weight,F(0x3c23d70a));
      }
    }
    Blend(matrices.subspan(size_t(i)*perFrame,perFrame),base,weight);
  }
}
void UpdateVoiceChannelMatrix(bool force,uint32_t input,VoiceChannelMatrix& voice,VoiceChannelEnv& env) {
  const uint32_t bus=env.BusChannelConfig();
  const auto output=[&] {return (voice.output&0xf00)==0x300?voice.storedInput:voice.output;};
  if((bus&0xf00)==0x300) {DefaultMatrix(input,output(),voice.current);return;}
  if(!voice.settings.positioned) {
    if(!force&&!(voice.routingFlags&2)) {
      const size_t size=MatrixStride(output())*(voice.storedInput&255);
      if(voice.current.size()<size||voice.previous.size()<size)
        throw std::invalid_argument("incomplete native previous voice matrix storage");
      if(size)std::memcpy(voice.current.data(),voice.previous.data(),size*sizeof(float));
      return;
    }
    env.Device(); //native2D horizontal path does not dereference an absent device
    Pan2D(voice.settings.x,voice.settings.y,voice.settings.z,voice.settings.center,voice.settings.panMode,
          input,output(),voice.current);return;
  }
  const auto* device=env.Device();
  if(!device)return;
  uint32_t spatial=input;
  if((input&0xf00)==0x100) {
    const uint32_t mask=(input>>12)&0x637;
    spatial=(mask<<12)|std::popcount(mask)|(input&0xf00);
  }
  const uint32_t channels=output(),size=MatrixSize(input,channels);
  if(voice.current.size()<size)throw std::invalid_argument("incomplete native positioned voice matrix storage");
  auto matrix=voice.current.first(size);std::fill(matrix.begin(),matrix.end(),0.f);
  if(spatial&255)MixChannelFrames(voice.settings,std::span(&voice.frame,1),input,spatial,channels,size,
                                 device->headphones,voice.hasParameters,env,matrix);
  if((input>>12)&8 && (channels&0x8000)) {
    const size_t at=size_t((input&255)-1)*MatrixStride(channels)+(channels&255)-1;
    if(at>=matrix.size())throw std::invalid_argument("incomplete native LFE voice matrix storage");
    matrix[at]=1;
  }
}

namespace gain {
#include "../../engine/src/core/lifted/runtime.h"
uint64_t G(uint64_t rva) {return 0x140000000ull+rva;}
struct Context {
  VoiceGainEnv& env;
  std::array<uint8_t,0x200> device{};
  const void* overrideIdentity;
};
thread_local Context* active=nullptr;
[[noreturn]] void unsupportedAmbisonic() {throw std::invalid_argument("unsupported ambisonic voice accumulation");}
uint64_t resolveDevice() {
  const auto* device=active->env.Device();
  if(!device)return 0;
  active->device[0xf8]=uint8_t(device->headphones);
  return reinterpret_cast<uint64_t>(active->device.data());
}
bool overrideMaximum(uint64_t receiver) {
  if(reinterpret_cast<const void*>(receiver)!=active->overrideIdentity)
    throw std::logic_error("voice accumulation override receiver differs");
  return active->env.OverrideMaximum();
}
void pan2D(LiftCpu& c) {
  const uint32_t input=rd<uint32_t>(c.g[4]+0x28),output=rd<uint32_t>(c.g[4]+0x30);
  Pan2D(lane0(c.x[0]),lane0(c.x[1]),lane0(c.x[2]),lane0(c.x[3]),uint8_t(rd<uint32_t>(c.g[4]+0x20)),
        input,output,{reinterpret_cast<float*>(rd<uint64_t>(c.g[4]+0x38)),MatrixSize(input,output)});
}
void panFrames(LiftCpu& c) {
  const uint32_t count=uint32_t(c.g[8]),perFrame=rd<uint32_t>(c.g[4]+0x30);
  const auto* device=reinterpret_cast<const uint8_t*>(rd<uint64_t>(c.g[4]+0x38));
  if(device!=active->device.data()+0xc8)throw std::logic_error("voice panner device receiver differs");
  MixChannelFrames(*reinterpret_cast<const ChannelMixSettings*>(c.g[1]),
      {reinterpret_cast<const SpatialFrame*>(c.g[2]),count},uint32_t(c.g[9]),
      rd<uint32_t>(c.g[4]+0x20),rd<uint32_t>(c.g[4]+0x28),perFrame,device[0x30]!=0,
      rd<uint64_t>(c.g[4]+0x40)!=0,active->env,
      {reinterpret_cast<float*>(rd<uint64_t>(c.g[4]+0x48)),size_t(count)*perFrame});
}
#include "gain.inc"
template<class T> void put(void* ptr,size_t offset,const T& value) {
  std::memcpy(static_cast<uint8_t*>(ptr)+offset,&value,sizeof value);
}
}
void UpdateVoiceChannelGains(bool force,uint32_t input,std::span<const SpatialFrame> frames,std::span<const float> gains,
                            const VoiceGainSettings& settings,VoiceChannelMatrix& voice,VoiceGainEnv& env) {
  const uint32_t output=(voice.output&0xf00)==0x300?voice.storedInput:voice.output;
  const size_t size=MatrixSize(input,output),clearSize=MatrixStride(output)*(voice.storedInput&255);
  //Bound the exported lifted stack; never truncate native matrices or prepared frames.
  if(frames.empty()||gains.size()<frames.size()||voice.current.size()<(frames.size()>1?std::max(size,clearSize):size)||
      frames.size()*size>8192||!(input&255)||!(output&255))
    throw std::invalid_argument("incomplete native voice gain storage or lifted stack capacity");
  if(settings.panning&&!voice.settings.positioned&&!force&&!(voice.routingFlags&2)&&frames.size()==1&&
      voice.previous.size()<size)
    throw std::invalid_argument("incomplete previous voice gain matrix storage");
  if(!settings.outputGains.empty()&&settings.outputGains.size()<size_t(std::popcount(settings.outputGainConfig>>12)))
    throw std::invalid_argument("incomplete native output-channel gains");
  std::array<uint8_t,0x98> state{};
  std::array<uint8_t,0x120> nativeVoice{};
  std::array<uint8_t,0x1b0> routing{};
  std::array<uint8_t,16> outer{},modeOuter{};
  std::array<uint8_t,0x1d0> context{};
  std::array<uint8_t,0x40> modeNode{};
  std::array<uint8_t,8> overrideObject{};
  gain::put(state.data(),0x30,settings.outputGains.empty()?nullptr:settings.outputGains.data());
  gain::put(state.data(),0x38,settings.outputGainConfig);state[0x94]=uint8_t(settings.panning);
  gain::put(nativeVoice.data(),0x5c,voice.settings);
  gain::put(nativeVoice.data(),0xc8,voice.output);gain::put(nativeVoice.data(),0xd0,voice.storedInput);
  gain::put(nativeVoice.data(),0x108,voice.current.data());gain::put(nativeVoice.data(),0x110,voice.previous.data());
  gain::put(routing.data(),0x160,outer.data());gain::put(routing.data(),0x1a8,voice.routingFlags);
  gain::put(outer.data(),8,context.data());gain::put(context.data(),8,modeOuter.data());
  gain::put(modeOuter.data(),8,modeNode.data());modeNode[0x3a]=settings.accumulationMode;
  gain::put(context.data(),0x1c0,voice.hasParameters?&state:nullptr);
  gain::put(context.data(),0x1c8,settings.hasMaximumOverride?overrideObject.data():nullptr);
  gain::Context scoped{env,{},overrideObject.data()};
  struct Scope {
    gain::Context* prior;
    explicit Scope(gain::Context* p):prior(gain::active) {gain::active=p;}
    ~Scope() {gain::active=prior;}
  } scope(&scoped);
  gain::f4db9730::voiceGain(state.data(),uint32_t(frames.size()),nullptr,gains.data(),frames.data(),
                          uint32_t(force),input,routing.data(),nativeVoice.data());
}

uint32_t ResetVoiceInputMatrix(VoiceInputMatrix& matrix,uint32_t config,VoiceMatrixAllocator& env) {
  env.Free(6,matrix.allocation);
  matrix.allocation=nullptr;
  auto* data=reinterpret_cast<uint8_t*>(&matrix);
  data[0x0d]|=0x0f;data[0x19]|=0x0f;
  std::memset(data+4,0,8);data[0x0c]=0;
  std::memset(data+0x10,0,8);data[0x18]=0;
  matrix.config=config;
  const uint32_t bytes=(config&255)*32+0x38;
  auto* allocation=env.Allocate(6,bytes,16);
  if(allocation) {
    std::memset(allocation,0,bytes);
    gain::put(allocation,0x28,allocation+0x38);
    gain::put(allocation,0x30,allocation+0x38+(config&255)*16);
    matrix.allocation=allocation;
    return 1;
  }
  matrix.allocation=nullptr;
  env.Free(6,nullptr);
  matrix.allocation=nullptr;
  return 2;
}
void ReleaseVoiceOutputMatrices(VoiceOutputMatrices& matrix,VoiceMatrixAllocator& env) {
  if(matrix.allocation)env.Free(5,matrix.allocation);
  matrix.allocation=nullptr;matrix.bytes=0;matrix.current=nullptr;matrix.previous=nullptr;
}
uint32_t EnsureVoiceOutputMatrices(VoiceOutputMatrices& matrix,uint32_t inputs,uint32_t outputs,VoiceMatrixAllocator& env) {
  const uint32_t bytes=((outputs+7)>>3)*inputs*64;
  if(matrix.bytes==bytes)return 1;
  if(matrix.bytes)ReleaseVoiceOutputMatrices(matrix,env);
  if(!bytes)return 1;
  auto* allocation=env.Allocate(5,bytes,16);
  matrix.allocation=allocation;
  if(!allocation)return 2;
  matrix.current=reinterpret_cast<float*>(allocation);
  matrix.previous=reinterpret_cast<float*>(allocation+size_t(bytes)/2);
  matrix.bytes=bytes;
  return 1;
}
namespace {
template<class T> T ObservationValue(const void* p,size_t at) {
  T value;std::memcpy(&value,static_cast<const std::byte*>(p)+at,sizeof value);return value;
}
template<class T> void ObservationValue(void* p,size_t at,T value) {
  std::memcpy(static_cast<std::byte*>(p)+at,&value,sizeof value);
}
}
void ObserveVoiceMatrix(const uint32_t& id,VoiceMatrixObserverRecord record,VoiceMatrixObservation scratch,
                         VoiceMatrixObserverEnv& env) {
  auto* voice=record.data();auto* output=scratch.data();
  uint32_t input=0x300,config=0x300;const std::byte* matrix=nullptr;
  if(ObservationValue<uint32_t>(voice,0x158)==1) {
    const auto* child=ObservationValue<const std::byte*>(voice,0x150);
    config=ObservationValue<uint32_t>(child,0xc8);input=ObservationValue<uint32_t>(child,0xd0);
    matrix=ObservationValue<const std::byte*>(child,0x108);
    if((config&0xf00)==0x300)config=input;
  }
  ObservationValue(output,0x18,matrix);ObservationValue(output,0x20,input);ObservationValue(output,0x24,config);
  ObservationValue(output,0x28,voice+0xc);ObservationValue(output,0x30,voice+0x14);ObservationValue(output,0x38,voice);
  const auto* node=env.ObserverNode(record);
  ObservationValue(output,0x40,node?node+0xa0:nullptr);
  const auto identity=env.PlayingIdentity(ObservationValue<std::byte*>(voice,0x160));
  ObservationValue(output,8,identity);
  const uint32_t receiver=id;
  if(receiver)env.NotifyPlaying(receiver,scratch);
  else {
    ObservationValue<uint64_t>(output,0,0);ObservationValue<uint64_t>(output,0x10,0);
    const auto* context=ObservationValue<const std::byte*>(voice,0x160);
    const auto bus=env.BusIdentity(ObservationValue<std::byte*>(context,8));
    env.NotifyBus(bus,scratch);
  }
}
void UpdateVoiceMatrices(VoiceUpdateRecord record,VoiceUpdateInputs inputs,VoiceUpdateRouting routing,
                         const uint32_t* receiver,const float& minimumGain,VoiceUpdateEnv& env) {
  auto* root=record.data();auto* contribution=inputs.data();auto* route=routing.data();
  const auto capacity=ObservationValue<uint32_t>(route,0x1a0);
  std::vector<const AttenuationRay*> rays(capacity);
  std::vector<float> gains(capacity);
  const auto count=env.SelectRays(record,std::span<std::byte,0x10>(route+0x198,0x10),rays,gains,
    *reinterpret_cast<float*>(contribution+0x1c),*reinterpret_cast<uint32_t*>(contribution+0x20),minimumGain);
  if(count>capacity)throw std::invalid_argument("native voice selection exceeded routing storage");
  rays.resize(count);gains.resize(count);
  if(count>1) {
    auto* context=ObservationValue<std::byte*>(route,0x1c8);
    if(context&&env.SpreadOverride(context)) {
      std::vector<RayMix> mixes(count);
      for(uint32_t i=0;i<count;++i)mixes[i]={rays[i],gains[i]};
      NormalizeRaySpread(ObservationValue<float>(root,0x190),ObservationValue<float>(root,0x194),mixes);
      for(uint32_t i=0;i<count;++i)gains[i]=mixes[i].gain;
    }
  }
  //4dbacd0 performs the real registry query even when the selected ray count is zero.
  auto* object=env.ListenerObject(ObservationValue<uint64_t>(root,0x180));
  auto* listener=object?ObservationValue<std::byte*>(object,0x20):nullptr;
  if(!count||!listener)return;
  std::vector<SpatialFrame> frames(count);
  auto* child=ObservationValue<std::byte*>(root,0x150);
  auto end=[&] {return reinterpret_cast<std::byte*>(uintptr_t(ObservationValue<std::byte*>(root,0x150))+
    size_t(ObservationValue<uint32_t>(root,0x158))*0x128);};
  if(child==end())return;
  do {
    const uint32_t config=ObservationValue<uint32_t>(child,0x11c);
    const uint32_t channels=config&255;
    bool fresh=false;
    auto& input=*reinterpret_cast<VoiceInputMatrix*>(child+0xd0);
    auto& output=*reinterpret_cast<VoiceOutputMatrices*>(child+0xf8);
    if(channels!=(input.config&255)) {
      if(ResetVoiceInputMatrix(input,config,env)!=1)goto next;
      const auto authored=ObservationValue<uint32_t>(child,0xc8);
      const uint32_t outputs=((authored&0xf00)==0x300?input.config:authored)&255;
      ReleaseVoiceOutputMatrices(output,env);
      if(EnsureVoiceOutputMatrices(output,channels,outputs,env)!=1)goto next;
      const uint32_t words=((outputs+7)&~7u)*channels;
      if(words) {
        std::memset(output.previous,0,size_t(words)*4);
        std::memset(output.current,0,size_t(words)*4);
      }
      fresh=true;
    }
    if(!output.allocation)goto next;
    {
      std::swap(output.current,output.previous);
      MergeVoiceChannelSettings(*reinterpret_cast<ChannelMixSettings*>(child+0x5c),
        *reinterpret_cast<const ChannelMixSettings*>(contribution+4));
      {
        const uint8_t transform=ObservationValue<uint8_t>(child,0x70);
        env.PrepareFrames(*reinterpret_cast<const SpatialFrame*>(child+0x28),rays,transform,
          ObservationValue<uint8_t>(contribution,0x18),listener,ObservationValue<std::byte*>(contribution,0x30),
          ObservationValue<std::byte*>(contribution,0x38),frames);
        const auto type=ObservationValue<uint8_t>(contribution,0x18);
        if(type>transform)ObservationValue(child,0x70,type);
      }
      const auto force=ObservationValue<uint8_t>(contribution,0x28);
      env.ChannelGains(listener,rays,gains,frames,uint8_t(force||fresh),
        input.config,record,child);
      if(receiver)env.Observe(*receiver,record);
      if(fresh&&ObservationValue<uint8_t>(child,0x118)) {
        const auto authored=ObservationValue<uint32_t>(child,0xc8);
        const uint32_t outputs=((authored&0xf00)==0x300?input.config:authored)&255;
        const uint32_t words=((outputs+7)&~7u)*(input.config&255);
        if(words)std::memcpy(output.previous,output.current,size_t(words)*4);
      }
    }
  next:
    child+=0x128;
  } while(child!=end());
}
}  // namespace msm2::wwise
