#pragma once
#include <bit>
#include <cstdint>
#include <cstring>

namespace msm2::wwise::detail {
struct SortedAudioKey {const uint8_t* slot;bool found;};
//4d692e0/4d7ee20/4e1a210: unsigned keys, signed32 midpoint, native lower-bound update.
template<class Key> inline SortedAudioKey FindSortedAudioKey(const uint8_t* data,uint32_t remaining,uint32_t stride,Key key) {
  uint32_t begin=0;
  while(remaining) {
    const uint32_t middle=begin+(remaining>>1);
    const auto* slot=reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(data)+
                         uint64_t(int64_t(std::bit_cast<int32_t>(middle)))*stride);
    Key value;std::memcpy(&value,slot,sizeof value);
    if(value==key)return {slot,true};
    if(value<key) {begin=middle+1;--remaining;}
    remaining>>=1;
  }
  return {reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(data)+
               uint64_t(int64_t(std::bit_cast<int32_t>(begin)))*stride),false};
}
}
