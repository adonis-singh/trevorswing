// Original4dc50e0 and its unmodified balance/steering tree; no matrix helper is patched.
#include "msm2/wwise_pan2d.h"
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
int main() {
  auto& o=ts::Oracle::get();
  *reinterpret_cast<uint8_t*>(o.exe.base+0x50672d0)=0xc3;
  o.exe.set_import("vcruntime140.dll!memcpy",o.crt<const void*>("memcpy"));
  o.exe.set_import("vcruntime140.dll!memset",o.crt<const void*>("memset"));
  const auto native=o.fn<MSABI void (*)(float,float,float,float,uint8_t,uint32_t,uint32_t,float*,const void*)>(0x4dc50e0);
  constexpr uint32_t masks[]={4,3,7,0x603,0x607,0x633,0x637};
  constexpr float knobs[]={0,0.125f,0.25f,0.5f,0.75f,0.875f,1};
  std::mt19937 rng(0x4dc50e0);
  size_t checks=0,bad=0;
  std::array<size_t,4> modes{};
  const auto check=[&](bool good,unsigned scene,const char* label) {
    ++checks;if(!good&&bad++<12)std::printf("scene%u %s differs\n",scene,label);
  };
  const auto oldCsr=simd::getcsr();
  for(unsigned ftz=0;ftz<2;++ftz) {
    simd::setcsr(ftz?0x9fc0:0x1f80);
    for(unsigned n=0;n<20000;++n) {
      const auto inMask=masks[rng()%7]|(rng()%2?8u:0u),outMask=masks[rng()%7]|(rng()%2?8u:0u);
      const uint32_t input=0x100|std::popcount(inMask)|(inMask<<12),output=0x100|std::popcount(outMask)|(outMask<<12);
      const auto mode=uint8_t(rng()%4);++modes[mode];
      float x=knobs[rng()%7],y=knobs[rng()%7],z=knobs[rng()%7],center=knobs[rng()%7];
      if(n%31==0)x=std::bit_cast<float>(0x7fc15937u);
      if(n%37==0)y=std::bit_cast<float>(0xffc16427u);
      if(n%41==0)center=std::bit_cast<float>(0x7fc28754u);
      if(n%43==0)z=std::bit_cast<float>(0x7fc17539u);
      std::vector<float> expected(MatrixSize(input,output)+16),actual;
      for(auto& f:expected)f=std::bit_cast<float>(uint32_t(rng()));
      actual=expected;
      std::array<uint8_t,0x98> device{};device[0x30]=uint8_t(rng()%2);
      native(x,y,z,center,mode,input,output,expected.data()+8,device.data());
      Pan2D(x,y,z,center,mode,input,output,std::span(actual).subspan(8,MatrixSize(input,output)));
      if(bad<6&&std::memcmp(expected.data(),actual.data(),expected.size()*4)) {
        for(size_t j=0;j<expected.size();++j)if(std::bit_cast<uint32_t>(expected[j])!=std::bit_cast<uint32_t>(actual[j])) {
          std::printf("  ftz%u mode%u input%x output%x knobs%g/%g/%g/%g word%zu native%x port%x\n",
                      ftz,mode,input,output,x,y,z,center,j,std::bit_cast<uint32_t>(expected[j]),std::bit_cast<uint32_t>(actual[j]));
          break;
        }
      }
      check(!std::memcmp(expected.data(),actual.data(),expected.size()*4),n,"whole matrix/padding/guards");
    }
  }
  simd::setcsr(oldCsr);
  std::printf("native pan2d40000 cases/modes%zu,%zu,%zu,%zu/%zu checks/%zu mismatches\n",
              modes[0],modes[1],modes[2],modes[3],checks,bad);
  return bad?1:0;
}
