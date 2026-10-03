#include "msm2/wwise_mix.h"
#include "msm2/wwise_matrix.h"
#include "msm2/wwise_pan2d.h"
#include "tse/simd.h"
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
  const auto output=[&] {return (voice.output&0xf00)==0x300?voice.alternate:voice.output;};
  if((bus&0xf00)==0x300) {DefaultMatrix(input,output(),voice.current);return;}
  if(!voice.settings.positioned) {
    if(!force&&!(voice.routingFlags&2)) {
      const size_t size=MatrixStride(output())*(voice.alternate&255);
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
}  // namespace msm2::wwise
