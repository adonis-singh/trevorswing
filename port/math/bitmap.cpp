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
void Occupy(void* header, uint32_t index, uint8_t* leaf, size_t offset, uint64_t value) {
  write(leaf, offset, value);
  UpdateSummary(header, int32_t(index >> 6));
  const uint32_t count = read<uint32_t>(header, 0x1c) + 1;
  const int32_t peak = read<int32_t>(header, 0x24);
  write(header, 0x1c, count);
  write(header, 0x24, signed32(count) < peak ? uint32_t(peak) : count);
  if (signed32(index) > read<int32_t>(header, 0x20)) write(header, 0x20, index);
}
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
    if (!(before & bit)) Occupy(header, index, leaf, offset, before | bit);
    return index;
  }
  return UINT32_MAX;
}

// 312b110..312b198: repeated sets succeed without changing counts or summaries.
bool Set(void* header, int32_t index) {
  if (index < 0 || index >= read<int32_t>(header, 0x18)) return false;
  auto* leaf = read<uint8_t*>(header, 0x10);
  const size_t offset = (size_t(index) >> 6) * 8;
  const uint64_t before = read<uint64_t>(leaf, offset), bit = kFirst >> (uint32_t(index) & 63);
  if (!(before & bit)) Occupy(header, uint32_t(index), leaf, offset, before | bit);
  return true;
}

// Complete 312b540..312b644: clear full-word summaries, then scan backwards
// only when removing the published highest bit. Native guard uses highest, not capacity.
void Clear(void* header, int32_t index) {
  if (index < 0 || index > read<int32_t>(header, 0x20)) return;
  auto* leaf = read<uint8_t*>(header, 0x10);
  const size_t offset = (size_t(index) >> 6) * 8;
  const uint64_t before = read<uint64_t>(leaf, offset), bit = kFirst >> (uint32_t(index) & 63);
  if (!(before & bit)) return;
  write(leaf, offset, before & ~bit);
  if (before == UINT64_MAX) {
    auto* middle = read<uint8_t*>(header, 8);
    const size_t middleOffset = (size_t(index) >> 12) * 8;
    const uint64_t middleBefore = read<uint64_t>(middle, middleOffset);
    write(middle, middleOffset, middleBefore & ~(kFirst >> ((uint32_t(index) >> 6) & 63)));
    if (middleBefore == UINT64_MAX) {
      auto* top = read<uint8_t*>(header, 0);
      const size_t topOffset = (size_t(index) >> 18) * 8;
      write(top, topOffset, read<uint64_t>(top, topOffset) & ~(kFirst >> ((uint32_t(index) >> 12) & 63)));
    }
  }
  write(header, 0x1c, read<uint32_t>(header, 0x1c) - 1);
  if (index != read<int32_t>(header, 0x20)) return;
  uint32_t highest = uint32_t(index) | 63;
  write(header, 0x20, highest);
  leaf = read<uint8_t*>(header, 0x10);
  while (signed32(highest) >= 0) {
    const uint64_t occupied = read<uint64_t>(leaf, (size_t(highest) >> 6) * 8);
    if (occupied) {
      highest -= uint32_t(std::countr_zero(occupied));
      write(header, 0x20, highest);
      break;
    }
    highest -= 64;
    write(header, 0x20, highest);
  }
}

// Complete 312b810..312b8a6: capacity is held across all three ordered fills.
void Reset(void* header) {
  const uint64_t capacity = uint64_t(int64_t(read<int32_t>(header, 0x18)));
  write(header, 0x1c, uint32_t(0));
  write(header, 0x20, UINT32_MAX);
  if (!capacity) return;
  std::memset(read<void*>(header, 0), 0, ((capacity + 0x3ffff) >> 15) & 0x1fffffffffff8ull);
  std::memset(read<void*>(header, 8), 0, ((capacity + 0xfff) >> 9) & 0x7ffffffffffff8ull);
  std::memset(read<void*>(header, 0x10), 0, ((capacity + 0x3f) >> 3) & 0x1ffffffffffffff8ull);
}

// 312b1a0..312b20f: hold highest/leaf once; hold each word while writing its indices.
uint32_t List(uint16_t* output, const void* header) {
  const int32_t highest = read<int32_t>(header, 0x20);
  const auto* leaf = read<const uint8_t*>(header, 0x10);
  const int32_t words = signed32(uint32_t(highest >> 6) + 1);
  uint32_t count = 0;
  for (int32_t word = 0; word < words; ++word) {
    uint64_t occupied = read<uint64_t>(leaf, size_t(word) * 8);
    uint32_t index = uint32_t(word) << 6;
    while (occupied) {
      if (occupied & kFirst) write(output, size_t(count++) * 2, uint16_t(index));
      ++index;
      occupied <<= 1;
    }
  }
  return count;
}

// Complete 312b720..312b801: no backing allocation or bounds invented here.
void Init(void* header, int32_t capacity, void* backing) {
  if (capacity <= 0 || !backing) {
    write(header, 0x20, UINT32_MAX);
    write(header, 0x18, uint64_t(0));
    write(header, 0x24, uint32_t(0));
    write(header, 0, uint64_t(0));
    write(header, 8, uint64_t(0));
    write(header, 0x10, uint64_t(0));
    return;
  }
  write(header, 0, backing);
  write(header, 0x18, capacity);
  write(header, 0x24, uint32_t(0));
  write(header, 0x1c, uint32_t(0));
  write(header, 0x20, UINT32_MAX);
  const uint64_t heldCapacity = uint64_t(capacity), topBytes = ((heldCapacity + 0x3ffff) >> 18) * 8,
                 middleBytes = ((heldCapacity + 0xfff) >> 12) * 8;
  const uintptr_t middle = reinterpret_cast<uintptr_t>(backing) + topBytes;
  write(header, 8, reinterpret_cast<void*>(middle));
  write(header, 0x10, reinterpret_cast<void*>(middle + middleBytes));
  std::memset(backing, 0, topBytes);
  std::memset(read<void*>(header, 8), 0, middleBytes);
  std::memset(read<void*>(header, 0x10), 0, ((heldCapacity + 0x3f) >> 3) & 0x1ffffffffffffff8ull);
}
}  // namespace msm2::bitmap
