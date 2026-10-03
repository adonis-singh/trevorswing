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
static_assert(sizeof(SpreadSampleBuffer) == 16);
struct SpreadSampleEnv {
  // Native4cec9a0 pool0 reallocation, preserving the current bytes on success and failure.
  virtual PanVector* Reallocate(PanVector* current, uint64_t bytes, uint32_t alignment) = 0;
};
// Native4dc2b30 sample templates. Density is the actual device+88 value; channels1..7.
// Returns native1(success) or2(allocation failure), retaining buffer metadata on failure.
uint32_t BuildSpreadSamples(uint32_t channels, bool threeDimensional, float density,
                            SpreadSampleBuffer&, SpreadSampleEnv&);
struct SpeakerPairEntry { uint32_t config, reserved; PanVector* data; };
struct SpeakerSpreadEntry { uint32_t key, reserved; SpreadSampleBuffer samples; };
template<class Entry> struct SpeakerCacheBuffer {
  Entry* data = nullptr;
  uint32_t count = 0, capacity = 0;
};
struct SpeakerCacheState {
  SpeakerCacheBuffer<SpeakerPairEntry> pairs;
  SpeakerCacheBuffer<SpeakerSpreadEntry> spreads;
  std::array<float, 3> angles;  // actual device+90 speaker angles
  float density;              // actual device+88 sample density
};
enum class SpeakerCacheKind { Pairs, Spread };
struct SpeakerCacheEnv : SpreadSampleEnv {
  virtual void* Allocate(uint64_t bytes) = 0;  // native4cec980, pool0
  virtual void* ReallocateUnaligned(void* current, uint64_t bytes) = 0;  //4cec990,pool0
  virtual void Free(void*) = 0;                //4cec920,pool0
  virtual void Lock(SpeakerCacheKind) = 0;     // native device+38/+60 critical sections
  virtual void Unlock(SpeakerCacheKind) = 0;
};
// Native4dc4ac0/4dc7bf0 lookups with4dc2990/4dc2fb0 creation, growth and failure rollback.
// Returned samples borrow cache storage until native device invalidation/teardown by its owner.
std::span<const PanVector> GetHorizontalPairs(SpeakerCacheState&, uint32_t config, SpeakerCacheEnv&);
std::span<const PanVector> GetSpreadSamples(SpeakerCacheState&, uint32_t channels, bool threeDimensional, SpeakerCacheEnv&);
// 4dc5690 standard horizontal speaker dispatch, including spread/focus/center blending and power->amplitude.
// Input is horizontal without LFE; output may include LFE. Native device mode/caches and initial matrix remain caller-owned.
void PanSpeakers(const SpatialFrame&, float center, float spread, float focus,
                 uint32_t inputConfig, uint32_t channelMask, uint32_t outputConfig,
                 bool headphones, SpeakerPanEnv&, std::span<float> matrix);
}  // namespace msm2::wwise
