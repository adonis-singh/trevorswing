// Native prepared channel-frame routing4db8a30; device caches and parameter subscriptions remain actual inputs.
#pragma once
#include "msm2/wwise_panner.h"
#include "msm2/wwise_position.h"
#include <cstddef>

namespace msm2::wwise {
struct ChannelMixSettings {
  float center,x,y,z,blend;
  uint8_t positioned,panMode,spreadCorrection,reserved17;
  float minimum;
  uint32_t minimumIndex;
  uint8_t minimumControl;
  std::array<uint8_t,3> reserved21;
};
static_assert(sizeof(ChannelMixSettings)==0x24 && offsetof(ChannelMixSettings,minimum)==0x18 &&
              offsetof(ChannelMixSettings,minimumControl)==0x20);
//4e3ade0: native cached voice settings merge, including minimum/index and byte flag priorities.
void MergeVoiceChannelSettings(ChannelMixSettings&,const ChannelMixSettings& contribution);
struct ChannelMixEnv : SpeakerPanEnv {
  //4d77560,property23: actual initialized context/control id/accumulation and shared subscription/cache state.
  virtual bool BlendParameter(float input,float& value) = 0;
};
//Frames borrow native prepared position/spread/focus/minimum/masks; matrices retain caller values.
//perFrame equals the base input's padded matrix size. No listener, parameter or device state is inferred.
void MixChannelFrames(const ChannelMixSettings&,std::span<const SpatialFrame> frames,
                      uint32_t baseInput,uint32_t spatialInput,uint32_t output,uint32_t perFrame,
                      bool headphones,bool hasParameters,ChannelMixEnv&,std::span<float> matrices);

struct VoiceChannelMatrix {
  SpatialFrame frame;             //native voice+28
  ChannelMixSettings settings;    //native voice+5c; positioned flag+70
  uint32_t output,storedInput;    //voice+c8/d0; input also supplies object-output fallback and previous row count
  uint32_t routingFlags;           //actual routing+1a8,bit1 forces non-positioned updates
  bool hasParameters;             //actual routing+160→8→1c0
  std::span<float> current;       //voice+108
  std::span<const float> previous;//voice+110
};
struct VoicePanDevice { bool headphones; }; //actual device+c8,+30
struct VoiceChannelEnv : ChannelMixEnv {
  virtual uint32_t BusChannelConfig() = 0; //4e21d00, actual bus
  virtual const VoicePanDevice* Device() = 0; //4e21cf0→4dcdce0; null preserves positioned no-write
};
//4db92a0: default/retained/2D/positioned routing, reusing the checked matrix and panner ports.
void UpdateVoiceChannelMatrix(bool force,uint32_t input,VoiceChannelMatrix&,VoiceChannelEnv&);

struct VoiceGainSettings {
  bool panning;                         //native gain state+94
  std::span<const float> outputGains;    //native gain state+30; empty means absent
  uint32_t outputGainConfig;            //native gain state+38
  uint8_t accumulationMode;             //actual parameter context+8→8,+3a
  bool hasMaximumOverride;             //actual parameter context+1c8
};
struct VoiceGainEnv : VoiceChannelEnv {
  virtual bool OverrideMaximum() = 0;   //actual optional context+1c8,vf6
};
//4db9730 with complete4d6ab60 query: per-frame/output gains, sum or maximum-magnitude accumulation.
//Prepared frames, per-frame gains and routing/voice/context fields are actual caller inputs.
void UpdateVoiceChannelGains(bool force,uint32_t input,std::span<const SpatialFrame>,std::span<const float> gains,
                            const VoiceGainSettings&,VoiceChannelMatrix&,VoiceGainEnv&);

//Native voice+d0,40B: fields between config and allocation retain their exact reset/write boundaries.
struct VoiceInputMatrix {
  uint32_t config;
  std::array<uint8_t,0x1c> state;
  uint8_t* allocation;
};
static_assert(sizeof(VoiceInputMatrix)==0x28&&offsetof(VoiceInputMatrix,allocation)==0x20);
//Native voice+f8,32B: one pool5 allocation owns current and previous padded matrices.
struct VoiceOutputMatrices {
  uint8_t* allocation;
  uint32_t bytes,reserved0c;
  float* current;
  float* previous;
};
static_assert(sizeof(VoiceOutputMatrices)==0x20&&offsetof(VoiceOutputMatrices,current)==0x10);
struct VoiceMatrixAllocator {
  virtual uint8_t* Allocate(uint32_t pool,uint32_t bytes,uint32_t alignment) = 0; //4cec970
  virtual void Free(uint32_t pool,uint8_t* allocation) = 0;                    //4cec920
};
//4e374e0: resets input metadata and replaces pool6 allocation; returns native1 success/2 failure.
uint32_t ResetVoiceInputMatrix(VoiceInputMatrix&,uint32_t config,VoiceMatrixAllocator&);
//4e4a650/4e4a710: exact-size reuse, aligned double-buffer allocation and release; reserved0c remains untouched.
uint32_t EnsureVoiceOutputMatrices(VoiceOutputMatrices&,uint32_t inputs,uint32_t outputs,VoiceMatrixAllocator&);
void ReleaseVoiceOutputMatrices(VoiceOutputMatrices&,VoiceMatrixAllocator&);
using VoiceMatrixObserverRecord = std::span<std::byte,0x168>;
using VoiceMatrixObservation = std::span<std::byte,0x48>;
struct VoiceMatrixObserverEnv {
  virtual std::byte* ObserverNode(VoiceMatrixObserverRecord) = 0; //4e21ce0, actual voice node
  virtual uint64_t PlayingIdentity(std::byte* context) = 0; //actual context vf1
  virtual uint32_t BusIdentity(std::byte* context) = 0; //4d6a0a0, actual voice+160->8
  virtual void NotifyPlaying(uint32_t id,VoiceMatrixObservation) = 0; //4d74500(actual c2e9cd8)
  virtual void NotifyBus(uint32_t id,VoiceMatrixObservation) = 0; //4ddf680(actual c2e9ce0)
};
//Complete4db7520. Playing scratch retains native unset fields00/10; bus clears them. id is the actual receiver's first dword.
void ObserveVoiceMatrix(const uint32_t& id,VoiceMatrixObserverRecord,VoiceMatrixObservation,VoiceMatrixObserverEnv&);
using VoiceUpdateRecord = std::span<std::byte,0x1a8>;
using VoiceUpdateInputs = std::span<std::byte,0x40>;
using VoiceUpdateRouting = std::span<std::byte,0x1d0>;
struct VoiceUpdateEnv : VoiceMatrixAllocator {
  //4dbaa70: adapter to the checked selector with actual root/header and borrowed minimum fields.
  virtual uint32_t SelectRays(VoiceUpdateRecord,std::span<std::byte,0x10> header,
    std::span<const AttenuationRay*> rays,std::span<float> gains,float& minimum,uint32_t& minimumIndex,
    const float& minimumGain) = 0;
  virtual uint8_t SpreadOverride(std::byte* context) = 0; //actual routing+1c8 vf6
  virtual std::byte* ListenerObject(uint64_t key) = 0; //4ddaea0(actual c2e9cb8); listener is object+20
  //4db7870: checked frame adapter; listener and curve identities/cursors remain actual runtime bindings.
  virtual void PrepareFrames(const SpatialFrame&,std::span<const AttenuationRay* const>,uint8_t transform,
    uint8_t type,std::byte* listener,std::byte* spread,std::byte* focus,std::span<SpatialFrame> out) = 0;
  //4db9730: checked gain adapter with actual root/child/context/parameter/routing records.
  virtual void ChannelGains(std::byte* listener,std::span<const AttenuationRay* const>,std::span<const float> gains,
    std::span<const SpatialFrame> frames,uint8_t force,uint32_t input,VoiceUpdateRecord,std::byte* child) = 0;
  virtual void Observe(const uint32_t& receiver,VoiceUpdateRecord) = 0; //checked4db7520 adapter
};
//Complete4e3aa80 +4d6c110/4dbacd0. Actual retained child/input/output matrices are modified in native order.
void UpdateVoiceMatrices(VoiceUpdateRecord,VoiceUpdateInputs,VoiceUpdateRouting,const uint32_t* receiver,
                         const float& minimumGain,VoiceUpdateEnv&);
}  // namespace msm2::wwise
