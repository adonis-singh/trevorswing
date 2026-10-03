// Native prepared channel-frame routing4db8a30; device caches and parameter subscriptions remain actual inputs.
#pragma once
#include "msm2/wwise_panner.h"
#include "msm2/wwise_position.h"
#include <cstddef>

namespace msm2::wwise {
struct ChannelMixSettings {
  float center,x,y,z,blend;
  uint8_t reserved14,panMode,spreadCorrection;
  std::array<uint8_t,9> reserved17;
  uint8_t minimumControl;
  std::array<uint8_t,3> reserved21;
};
static_assert(sizeof(ChannelMixSettings)==0x24 && offsetof(ChannelMixSettings,minimumControl)==0x20);
struct ChannelMixEnv : SpeakerPanEnv {
  //4dc50e0: complete native 2D panner, including its default/speaker/ambisonic dispatch.
  virtual void Pan2D(const ChannelMixSettings&,uint32_t input,uint32_t output,std::span<float> matrix) = 0;
  //4d77560,property23: actual initialized context/control id/accumulation and shared subscription/cache state.
  virtual bool BlendParameter(float input,float& value) = 0;
};
//Frames borrow native prepared position/spread/focus/minimum/masks; matrices retain caller values.
//perFrame equals the base input's padded matrix size. No listener, parameter or device state is inferred.
void MixChannelFrames(const ChannelMixSettings&,std::span<const SpatialFrame> frames,
                      uint32_t baseInput,uint32_t spatialInput,uint32_t output,uint32_t perFrame,
                      bool headphones,bool hasParameters,ChannelMixEnv&,std::span<float> matrices);
}  // namespace msm2::wwise
