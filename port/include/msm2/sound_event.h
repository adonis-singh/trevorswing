// Native SoundComponent event policy2d331e0; authored rows come from the loaded sound metadata.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace msm2::audio {
struct EventPolicyRow {
  uint32_t event;
  uint16_t resourceOffset, flags;
  float maxDistance;
  uint32_t reserved;
};
static_assert(sizeof(EventPolicyRow) == 16);
struct EventPlayPolicy {
  const std::byte* resource;
  uint8_t kind;
  std::array<uint8_t, 3> reserved;
  uint32_t flags;
  float maxDistance;
  uint8_t distanceFlags, sourceType;
  std::array<uint8_t, 2> tail;
};
static_assert(sizeof(EventPlayPolicy) == 24);
// Missing rows preserve the entire output; a disabled matching row writes only resource and flags.
bool ReadEventPlayPolicy(std::span<const EventPolicyRow>, const std::byte* resources,
                         uint32_t event, EventPlayPolicy& out);
}  // namespace msm2::audio
