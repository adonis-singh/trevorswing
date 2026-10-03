// Native prepared channel-frame routing4db8a30; device caches and parameter subscriptions remain actual inputs.
#pragma once
#include "msm2/wwise_panner.h"
#include "msm2/wwise_position.h"
#include <cstddef>

namespace msm2::wwise {
struct ChannelMixSettings {
  float center,x,y,z,blend;
  uint8_t positioned,panMode,spreadCorrection;
  std::array<uint8_t,9> reserved17;
  uint8_t minimumControl;
  std::array<uint8_t,3> reserved21;
};
static_assert(sizeof(ChannelMixSettings)==0x24 && offsetof(ChannelMixSettings,minimumControl)==0x20);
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
  uint32_t output,alternate;      //voice+c8/d0; d0 also supplies previous-matrix row count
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
}  // namespace msm2::wwise
