#include "msm2/wwise_matrix.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace msm2::wwise {
namespace {
void Require(std::span<float> matrix, size_t count) {
  if (matrix.size() < count) throw std::invalid_argument("audio matrix buffer too short");
}
// Sparse ambisonic-channel holes indexed by count-1, native0x8c1c448.
constexpr uint32_t holes[] = {0xe, 0xc, 4, 0, 0xe4, 0xe0, 0x7ce4, 0x7ce0, 0, 0, 0x7c00};
// Native downmix coefficients0x8c1bba0..0x8c1c397,18 speaker positions by1..7 outputs.
constexpr float down1[18][1] = {
  {0.707106769f},
  {0.707106769f},
  {1},
  {0},
  {0.5f},
  {0.5f},
  {0},
  {0},
  {0.5f},
  {0.5f},
  {0.5f},
  {1},
  {0.5f},
  {0.707106769f},
  {0.5f},
  {0.353553385f},
  {0},
  {0.353553385f},
};
constexpr float down2[18][2] = {
  {1, 0},
  {0, 1},
  {0.707106769f, 0.707106769f},
  {0, 0},
  {0.707106769f, 0},
  {0, 0.707106769f},
  {0, 0},
  {0, 0},
  {0.707106769f, 0.707106769f},
  {0.707106769f, 0},
  {0, 0.707106769f},
  {0.707106769f, 0.707106769f},
  {0.707106769f, 0},
  {0.5f, 0.5f},
  {0, 0.707106769f},
  {0.5f, 0},
  {0, 0},
  {0, 0.5f},
};
constexpr float down3[18][3] = {
  {1, 0, 0},
  {0, 1, 0},
  {0, 0, 1},
  {0, 0, 0},
  {0.707106769f, 0, 0},
  {0, 0.707106769f, 0},
  {0, 0, 0},
  {0, 0, 0},
  {0, 0, 0.707106769f},
  {0.707106769f, 0, 0},
  {0, 0.707106769f, 0},
  {0.577350259f, 0.577350259f, 0.577350259f},
  {0.707106769f, 0, 0},
  {0, 0, 0.707106769f},
  {0, 0.707106769f, 0},
  {0.5f, 0, 0},
  {0, 0, 0},
  {0, 0.5f, 0},
};
constexpr float down4[18][4] = {
  {1, 0, 0, 0},
  {0, 1, 0, 0},
  {0.707106769f, 0.707106769f, 0, 0},
  {0, 0, 0, 0},
  {0, 0, 1, 0},
  {0, 0, 0, 1},
  {0, 0, 0, 0},
  {0, 0, 0, 0},
  {0.707106769f, 0.707106769f, 0, 0},
  {0, 0, 1, 0},
  {0, 0, 0, 1},
  {0.5f, 0.5f, 0.5f, 0.5f},
  {0.707106769f, 0, 0, 0},
  {0.5f, 0.5f, 0, 0},
  {0, 0.707106769f, 0, 0},
  {0, 0, 0.707106769f, 0},
  {0, 0, 0, 0},
  {0, 0, 0, 0.707106769f},
};
constexpr float down5[18][5] = {
  {1, 0, 0, 0, 0},
  {0, 1, 0, 0, 0},
  {0, 0, 1, 0, 0},
  {0, 0, 0, 0, 0},
  {0, 0, 0, 1, 0},
  {0, 0, 0, 0, 1},
  {0, 0, 0, 0, 0},
  {0, 0, 0, 0, 0},
  {0, 0, 0.707106769f, 1, 0},
  {0, 0, 0, 1, 0},
  {0, 0, 0, 0, 1},
  {0.44721359f, 0.44721359f, 0.44721359f, 0.44721359f, 0.44721359f},
  {0.707106769f, 0, 0, 0, 0},
  {0, 0, 0.707106769f, 0, 0},
  {0, 0.707106769f, 0, 0, 0},
  {0, 0, 0, 0.707106769f, 0},
  {0, 0, 0, 0, 0},
  {0, 0, 0, 0, 0.707106769f},
};
constexpr float down6[18][6] = {
  {1, 0, 0, 0, 0, 0},
  {0, 1, 0, 0, 0, 0},
  {0.707106769f, 0.707106769f, 0, 0, 0, 0},
  {0, 0, 0, 0, 0, 0},
  {0, 0, 1, 0, 0, 0},
  {0, 0, 0, 1, 0, 0},
  {0, 0, 0, 0, 0, 0},
  {0, 0, 0, 0, 0, 0},
  {0.707106769f, 0.707106769f, 0, 0, 0, 0},
  {0, 0, 0, 0, 1, 0},
  {0, 0, 0, 0, 0, 1},
  {0.408248305f, 0.408248305f, 0.408248305f, 0.408248305f, 0.408248305f, 0.408248305f},
  {0.707106769f, 0, 0, 0, 0, 0},
  {0.5f, 0.5f, 0, 0, 0, 0},
  {0, 0.707106769f, 0, 0, 0, 0},
  {0, 0, 0, 0.707106769f, 0, 0},
  {0, 0, 0, 0, 0, 0},
  {0, 0, 0, 0, 0.707106769f, 0},
};
constexpr float down7[18][7] = {
  {1, 0, 0, 0, 0, 0, 0},
  {0, 1, 0, 0, 0, 0, 0},
  {0, 0, 1, 0, 0, 0, 0},
  {0, 0, 0, 0, 0, 0, 0},
  {0, 0, 0, 1, 0, 0, 0},
  {0, 0, 0, 0, 1, 0, 0},
  {0, 0, 0, 0, 0, 0, 0},
  {0, 0, 0, 0, 0, 0, 0},
  {0, 0, 0.707106769f, 0, 0, 0, 0},
  {0, 0, 0, 0, 0, 1, 0},
  {0, 0, 0, 0, 0, 0, 1},
  {0.377964467f, 0.377964467f, 0.377964467f, 0.377964467f, 0.377964467f, 0.377964467f, 0.377964467f},
  {0.707106769f, 0, 0, 0, 0, 0, 0},
  {0, 0, 0.707106769f, 0, 0, 0, 0},
  {0, 0.707106769f, 0, 0, 0, 0, 0},
  {0, 0, 0, 0.707106769f, 0, 0, 0},
  {0, 0, 0, 0, 0, 0, 0},
  {0, 0, 0, 0, 0.707106769f, 0, 0},
};
}
void DefaultMatrix(uint32_t input, uint32_t output, std::span<float> matrix) {
  const uint32_t ni = input & 255, no = output & 255, stride = MatrixStride(output);
  Require(matrix, ni * stride);
  std::fill_n(matrix.data(), ni * stride, 0.0f);
  if ((input & 0xf00) == 0x200) {
    uint32_t i = 0, bit = 1;
    for (uint32_t j = 0; j < no && i < ni; ++j, bit = std::rotl(bit, 1)) {
      if (ni <= 11 && (holes[ni - 1] & bit)) continue;
      matrix[i++ * stride + j] = 1;
    }
  } else {
    for (uint32_t i = 0; i < std::min(ni, no); ++i) matrix[i * stride + i] = 1;
  }
}
void LfeMatrix(uint32_t input, uint32_t output, std::span<float> matrix) {
  if (!(input & 0x8000)) return;
  const uint32_t ni = input & 255, no = output & 255;
  if (!ni || ((output & 0x8000) && !no)) throw std::invalid_argument("invalid LFE channel count");
  const uint32_t offset = (ni - 1) * MatrixStride(output);
  Require(matrix, offset + no);
  std::fill_n(matrix.data() + offset, no, 0.0f);
  if (output & 0x8000) matrix[offset + no - 1] = 1;
}

void SpeakerMatrix(uint32_t input, uint32_t output, uint32_t outputChannels, std::span<float> matrix) {
  const uint32_t inMask = input >> 12, outMask = output >> 12;
  const uint32_t stride = (outputChannels + 7) & ~7u;
  Require(matrix, std::popcount(inMask) * stride);
  const float* table = nullptr;
  uint32_t columns = 0;
  switch (outMask & 0x737) {
    case 4: table = &down1[0][0]; columns = 1; break;
    case 3: table = &down2[0][0]; columns = 2; break;
    case 7: table = &down3[0][0]; columns = 3; break;
    case 0x603: table = &down4[0][0]; columns = 4; break;
    case 0x607: table = &down5[0][0]; columns = 5; break;
    case 0x633: table = &down6[0][0]; columns = 6; break;
    case 0x637: table = &down7[0][0]; columns = 7; break;
  }
  if (table) {
    if (inMask >> 18 || outputChannels < columns)
      throw std::invalid_argument("speaker matrix outside native downmix table");
    uint32_t row = 0;
    for (uint32_t bit = 0; bit < 18; ++bit) {
      if (!(inMask & (1u << bit))) continue;
      auto* dst = matrix.data() + row++ * stride;
      std::fill_n(dst, outputChannels, 0.0f);
      std::copy_n(table + bit * columns, columns, dst);
    }
  }
  if ((outMask & 0xff9c0) && (inMask & 0xff9c0)) {
    uint32_t row = std::popcount(inMask & 0x63f);
    for (uint32_t bit = 0x800; bit <= inMask; bit <<= 1) {
      if (!(inMask & bit)) continue;
      auto* dst = matrix.data() + row++ * stride;
      std::fill_n(dst, outputChannels, 0.0f);
      if (outMask & bit) {
        const auto column = uint32_t(std::popcount(outMask & (bit - 1)));
        if (column >= outputChannels) throw std::invalid_argument("speaker mask exceeds output count");
        dst[column] = 1;
      }
    }
  }
}
}  // namespace msm2::wwise
