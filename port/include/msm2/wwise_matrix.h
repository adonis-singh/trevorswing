// Native Wwise channel matrices: default4dc79d0, LFE4dc7e50, speaker downmix4dbf660.
#pragma once
#include <cstdint>
#include <span>

namespace msm2::wwise {
// AkChannelConfig serialization: count bits0..7, type8..11, speaker mask12..31.
// Matrices are input-major, each output row padded to a multiple of eight floats.
constexpr uint32_t MatrixStride(uint32_t output) { return ((output & 255) + 7) & ~7u; }
constexpr uint32_t MatrixSize(uint32_t input, uint32_t output) { return (input & 255) * MatrixStride(output); }
void DefaultMatrix(uint32_t input, uint32_t output, std::span<float> matrix);
void LfeMatrix(uint32_t input, uint32_t output, std::span<float> matrix);
// Both configs use native speaker masks; outputChannels includes output LFE. Preserves row padding.
void SpeakerMatrix(uint32_t input, uint32_t output, uint32_t outputChannels, std::span<float> matrix);
}  // namespace msm2::wwise
