// Native direction basis4dbf2d0, zero-spread directions4dc4540 and pair panning4dbe1d0.
#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace msm2::wwise {
struct SpatialFrame;
using PanVector = std::array<float, 4>;
using PanBasis = std::array<float, 9>;
PanBasis DirectionBasis(const std::array<float, 3>& direction);
// 4dca600: writes xyz only; native fourth lanes retain their prior values. In-place is supported.
void TransformDirections(std::span<const PanVector> input, const std::array<float, 3>& direction,
                         std::span<PanVector> output);
void ZeroSpreadDirections(const std::array<float, 3>& direction, std::span<PanVector> output);
struct SpeakerEdge { uint16_t angle, channel; };  // native channel-order record,4 bytes
// 4dc1f20: horizontal device speaker angles, radians; caller removes LFE. Counts2..7.
// Output has count+2 pairs for stereo/three channels, otherwise count pairs.
void BuildHorizontalPairs(uint32_t channels, const std::array<float, 3>& angles,
                          std::span<std::array<float, 4>> output);
// Pair inverse matrices come from native speaker-cache setup; edges contain one extra wrap entry.
// Accumulates power, not amplitude. The caller applies sample normalization and square root.
void PanDirection(std::span<const std::array<float, 4>> inversePairs,
                  std::span<const SpeakerEdge> edges, const std::array<float, 3>& direction,
                  float gain, std::span<float> output);

// Native4dc4ac0/4dc7bf0 device cache boundaries. Empty results preserve native cache-miss no-write behavior.
struct SpeakerPanEnv {
  virtual std::span<const PanVector> HorizontalPairs(uint32_t outputConfig) = 0;
  virtual std::span<const PanVector> SpreadSamples(uint32_t channels, bool threeDimensional) = 0;
};
struct SpreadSampleBuffer {
  PanVector* data = nullptr;
  uint32_t count = 0, capacity = 0;
};
struct SpreadSampleEnv {
  // Native4cec9a0 pool0 reallocation, preserving the current bytes on success and failure.
  virtual PanVector* Reallocate(PanVector* current, uint64_t bytes, uint32_t alignment) = 0;
};
// Native4dc2b30 sample templates. Density is the actual device+88 value; channels1..7.
// Returns native1(success) or2(allocation failure), retaining buffer metadata on failure.
uint32_t BuildSpreadSamples(uint32_t channels, bool threeDimensional, float density,
                            SpreadSampleBuffer&, SpreadSampleEnv&);
// 4dc5690 standard horizontal speaker dispatch, including spread/focus/center blending and power->amplitude.
// Caller supplies native device stereo mode and persistent caches. Matrix starts with the caller's existing values.
void PanSpeakers(const SpatialFrame&, float center, float spread, float focus,
                 uint32_t inputConfig, uint32_t channelMask, uint32_t outputConfig,
                 bool headphones, SpeakerPanEnv&, std::span<float> matrix);
}  // namespace msm2::wwise
