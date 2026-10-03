// Original4db8a30 and full4dc5690 panner; device caches/2D fallback/parameter service are controlled.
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
struct Env : ChannelMixEnv {
  bool pairsAvailable=true,samplesAvailable=true,parameterFound=true,parameterWrites=true;
  uint32_t sampleCount=4;
  float parameterValue=0;
  std::vector<Call> calls;
  std::span<const PanVector> HorizontalPairs(uint32_t config) override {
    calls.push_back({0,config,0,{}});const uint32_t count=config&255;
    return pairsAvailable?std::span(tables.pairs[count]).first(count<4?count+2:count):std::span<const PanVector>{};
  }
  std::span<const PanVector> SpreadSamples(uint32_t count,bool three) override {
    calls.push_back({1,count,uint32_t(three),{}});
    return samplesAvailable?std::span(tables.samples).first(sampleCount):std::span<const PanVector>{};
  }
  void Pan2D(const ChannelMixSettings& s,uint32_t input,uint32_t output,std::span<float> matrix) override {
    Call c{2,input,output,{std::bit_cast<uint32_t>(s.x),std::bit_cast<uint32_t>(s.y),std::bit_cast<uint32_t>(s.z),
                         std::bit_cast<uint32_t>(s.center),s.panMode}};calls.push_back(c);
    //An independent controlled service result; the original enclosing mixer consumes these exact bytes.
    for(size_t i=0;i<MatrixSize(input,output);++i)matrix[i]=float(i+1)/128;
  }
  bool BlendParameter(float input,float& value) override {
    calls.push_back({3,std::bit_cast<uint32_t>(input),std::bit_cast<uint32_t>(value),{}});
    if(parameterWrites)value=parameterValue;
    return parameterFound;
  }
} env;
const void* device;
const void* parameters;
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
MSABI void Pan2D(float x,float y,float z,float center,uint8_t mode,uint32_t input,uint32_t output,float* matrix,const void* d) {
  boundaryBad+=d!=device;ChannelMixSettings s{};s.x=x;s.y=y;s.z=z;s.center=center;s.panMode=mode;
  env.Pan2D(s,input,output,{matrix,MatrixSize(input,output)});
}
MSABI bool Parameter(const void* node,uint32_t property,uint32_t id,uint32_t accumulation,float input,float* value) {
  boundaryBad+=node!=parameters || property!=23 || id!=control || accumulation!=accum;
  return env.BlendParameter(input,*value);
}
}
int main() {
  auto& o=ts::Oracle::get();*reinterpret_cast<uint8_t*>(o.exe.base+0x50672d0)=0xc3;
  o.exe.set_import("vcruntime140.dll!memcpy",o.crt<const void*>("memcpy"));
  o.exe.set_import("vcruntime140.dll!memset",o.crt<const void*>("memset"));
  o.exe.patch_jump(0x4dc4ac0,(const void*)&Pairs);o.exe.patch_jump(0x4dc7bf0,(const void*)&Samples);
  o.exe.patch_jump(0x4dc50e0,(const void*)&Pan2D);o.exe.patch_jump(0x4d77560,(const void*)&Parameter);
  const auto build=o.fn<MSABI void (*)(uint32_t,const float*,void*)>(0x4dc1f20);
  const auto mix=o.fn<MSABI void (*)(const void*,const SpatialFrame*,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,const void*,const void*,float*)>(0x4db8a30);
  const std::array<float,3> angles{0.7f,1.6f,2.6f};
  for(uint32_t count=2;count<=7;++count) { auto* ptr=tables.pairs[count].data();build(0x100|count,angles.data(),&ptr); }
  std::mt19937 rng(0x4db8a30);
  constexpr uint32_t masks[]={4,3,7,0x603,0x607,0x633,0x637};
  constexpr float knobs[]={0,0.25f,0.5f,0.75f,1};
  constexpr float blends[]={-1,0,0.25f,0.5f,1,1.5f};
  size_t checks=0,bad=0,frameCount=0,serviceCalls=0,blendCalls=0,baseCalls=0;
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
      for(const auto& call:expectedCalls) { blendCalls+=call.kind==3;baseCalls+=call.kind==2; }
      check(std::memcmp(expected.data(),actual.data(),expected.size()*4)==0,mode,n,"whole output/padding/guards");
      check(env.calls==expectedCalls && nativeBad==0 && boundaryBad==0,mode,n,"cache/2D/parameter order and arguments");
      check(std::memcmp(frames.data(),priorFrames.data(),frames.size()*sizeof(SpatialFrame))==0 &&
            std::memcmp(&settings,&priorSettings,sizeof settings)==0,mode,n,"input preservation");
    }
  }
  simd::setcsr(oldCsr);
  std::printf("wwise-mix:20000 complete routing cases/%zu prepared frames/%zu service calls/%zu parameter reads/%zu 2D fallbacks/%zu checks/%zu mismatches\n",
              frameCount,serviceCalls,blendCalls,baseCalls,checks,bad);
  return bad?1:0;
}
