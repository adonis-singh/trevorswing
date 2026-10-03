// Shared native308def0/3099fa0 middle-equality search over sorted uint32 keys.
#pragma once
#include <cstdint>
#include <cstring>
namespace msm2::audio {
inline int64_t FindEventKey(const uint8_t* data, uint32_t count, uint32_t stride, uint32_t key) {
  uint32_t first=0;
  while (count) {
    const uint32_t middle=count/2;
    uint32_t value;
    std::memcpy(&value,data+uint64_t(first+middle)*stride,sizeof value);
    if (value>key) { count=middle; continue; }
    if (value<key) { first+=middle+1; count=(count-1)/2; continue; }
    return first+middle;
  }
  return -1;
}
}  // namespace msm2::audio
