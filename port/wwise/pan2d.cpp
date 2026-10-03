#include "msm2/wwise_pan2d.h"
#include "msm2/wwise_matrix.h"
#include "tse/simd.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <stdexcept>

#include "../../engine/src/core/lifted/crt.h"

namespace msm2::wwise {
namespace pan2d {
#include "../../engine/src/core/lifted/runtime.h"
uint64_t G(uint64_t rva) { return 0x140000000ull+rva; }
[[noreturn]] void unsupported() { throw std::invalid_argument("unsupported ambisonic/height 2D audio path"); }
// Only registered as a pointer by the generated wrapper; these rejected channel types have no supplied tables.
constexpr const uint8_t* unavailableData=nullptr;
#include "pan2d_tables.inc"
void defaultMatrix(LiftCpu& c) {
  DefaultMatrix(uint32_t(c.g[1]),uint32_t(c.g[2]),
                {reinterpret_cast<float*>(c.g[8]),MatrixSize(uint32_t(c.g[1]),uint32_t(c.g[2]))});
}
void lfeMatrix(LiftCpu& c) {
  LfeMatrix(uint32_t(c.g[1]),uint32_t(c.g[2]),
            {reinterpret_cast<float*>(c.g[8]),MatrixSize(uint32_t(c.g[1]),uint32_t(c.g[2]))});
}
void speakerMatrix(LiftCpu& c) {
  SpeakerMatrix(uint32_t(c.g[1]),uint32_t(c.g[2]),uint32_t(c.g[8]),
                {reinterpret_cast<float*>(c.g[9]),MatrixSize(uint32_t(c.g[1]),uint32_t(c.g[2]))});
}
#include "pan2d.inc"
}
void Pan2D(float x,float y,float z,float center,uint8_t mode,uint32_t input,uint32_t output,
           std::span<float> matrix) {
  const auto valid=[](uint32_t config) {
    constexpr uint32_t masks[]={4,3,7,0x603,0x607,0x633,0x637};
    const auto mask=config>>12;
    return (config&0xf00)==0x100 && std::popcount(mask)==(config&255) &&
           std::find(std::begin(masks),std::end(masks),mask&~8u)!=std::end(masks);
  };
  if(!valid(input)||!valid(output)||matrix.size()<MatrixSize(input,output))
    throw std::invalid_argument("unsupported 2D speaker matrix domain");
  pan2d::f4dc50e0::pan2d(x,y,z,center,mode,input,output,matrix.data(),nullptr);
}
}  // namespace msm2::wwise
