#include "msm2/bitmap.h"

#include <bit>
#include <cstddef>
#include <cstring>

namespace msm2::bitmap {
namespace {
template<class T> T read(const void* p, size_t offset) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(p) + offset, sizeof v);
  return v;
}
template<class T> void write(void* p, size_t offset, T v) {
  std::memcpy(static_cast<uint8_t*>(p) + offset, &v, sizeof v);
}
int32_t signed32(uint32_t v) { return std::bit_cast<int32_t>(v); }
constexpr uint64_t kFirst = uint64_t(1) << 63;
}  // namespace

// 312b8b0..312b91e: propagate only a full leaf, then a full middle word.
void UpdateSummary(void* header, int32_t word) {
  if (word < 0 || signed32(uint32_t(word) << 6) >= read<int32_t>(header, 0x18)) return;
  auto* leaf = read<uint8_t*>(header, 0x10);
  if (read<uint64_t>(leaf, size_t(word) * 8) != UINT64_MAX) return;
  auto* middle = read<uint8_t*>(header, 8);
  const size_t offset = (size_t(word) >> 6) * 8;
  const uint64_t value = read<uint64_t>(middle, offset) | (kFirst >> (uint32_t(word) & 63));
  write(middle, offset, value);
  if (value == UINT64_MAX) {
    auto* top = read<uint8_t*>(header, 0);
    const size_t topOffset = (size_t(word) >> 12) * 8;
    write(top, topOffset, read<uint64_t>(top, topOffset) | (kFirst >> ((uint32_t(word) >> 6) & 63)));
  }
}

// 312af80..312b108: ordered three-level first-free search and counter publication.
uint32_t Allocate(void* header) {
  const int32_t capacity = read<int32_t>(header, 0x18);
  if (read<int32_t>(header, 0x1c) == capacity) return UINT32_MAX;
  const int32_t chunks = signed32(uint32_t(capacity) + 0x3ffffu) >> 18;
  if (chunks <= 0) return UINT32_MAX;
  auto* top = read<uint8_t*>(header, 0);
  for (int32_t chunk = 0; chunk < chunks; ++chunk) {
    const uint64_t occupied = read<uint64_t>(top, size_t(chunk) * 8);
    if (occupied == UINT64_MAX) continue;
    uint32_t index = uint32_t(chunk) * 64 + uint32_t(std::countl_zero(~occupied));
    auto* middle = read<uint8_t*>(header, 8);
    index = (index << 6) + uint32_t(std::countl_zero(~read<uint64_t>(middle, size_t(index) * 8)));
    auto* leaf = read<uint8_t*>(header, 0x10);
    index = (index << 6) + uint32_t(std::countl_zero(~read<uint64_t>(leaf, size_t(index) * 8)));
    if (signed32(index) < 0 || signed32(index) >= capacity) continue;
    const size_t offset = (size_t(index) >> 6) * 8;
    const uint64_t before = read<uint64_t>(leaf, offset), bit = kFirst >> (index & 63);
    if (!(before & bit)) {
      write(leaf, offset, before | bit);
      UpdateSummary(header, int32_t(index >> 6));
      const uint32_t count = read<uint32_t>(header, 0x1c) + 1;
      const int32_t peak = read<int32_t>(header, 0x24);
      write(header, 0x1c, count);
      write(header, 0x24, signed32(count) < peak ? uint32_t(peak) : count);
      if (signed32(index) > read<int32_t>(header, 0x20)) write(header, 0x20, index);
    }
    return index;
  }
  return UINT32_MAX;
}
}  // namespace msm2::bitmap
