// Original4db8a30, full4dc5690 and2D fallback4dc50e0; device caches/parameter service are controlled.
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
struct Env : VoiceChannelEnv {
  bool pairsAvailable=true,samplesAvailable=true,parameterFound=true,parameterWrites=true;
  uint32_t sampleCount=4;
  float parameterValue=0;
  uint32_t busConfig=0;
  bool deviceAvailable=true;
  VoicePanDevice panDevice{};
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
template<class T> void Put(void* p,size_t at,T value) {std::memcpy(static_cast<uint8_t*>(p)+at,&value,sizeof value);}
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
  const std::array<float,3> angles{0.7f,1.6f,2.6f};
  for(uint32_t count=2;count<=7;++count) { auto* ptr=tables.pairs[count].data();build(0x100|count,angles.data(),&ptr); }
  std::mt19937 rng(0x4db8a30);
  constexpr uint32_t masks[]={4,3,7,0x603,0x607,0x633,0x637};
  constexpr float knobs[]={0,0.25f,0.5f,0.75f,1};
  constexpr float blends[]={-1,0,0.25f,0.5f,1,1.5f};
  size_t checks=0,bad=0,frameCount=0,serviceCalls=0,blendCalls=0,voiceCalls=0;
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
      std::array<uint8_t,16> sourceOuter{};std::array<uint8_t,0x1c8> sourceInner{};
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
    }
  }
  simd::setcsr(oldCsr);
  std::printf("wwise-mix:20000 complete routing cases/%zu prepared frames/%zu service calls/%zu parameter reads/%zu checks/%zu mismatches\n",
              frameCount,serviceCalls,blendCalls,checks,bad);
  std::printf("voice-matrix20000 complete dispatch cases/%zu services (default/copy/2D/positioned/LFE)/%zu total differences\n",voiceCalls,bad);
  return bad?1:0;
}
