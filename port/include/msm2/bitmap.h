#pragma once
#include <cstdint>

namespace msm2::bitmap {
// Native 0x28-byte header: borrowed u64 arrays at +0/+8/+0x10 (full
// summaries/top, summaries/middle, occupied/leaf); signed capacity/count/
// highest index/peak count at +0x18/+0x1c/+0x20/+0x24. Bit zero is the MSB.
// Storage and initialization belong to the caller; these functions own no heap.
uint32_t Allocate(void* header);                  // 0x312af80, UINT32_MAX if exhausted.
void UpdateSummary(void* header, int32_t word);  // 0x312b8b0, a newly occupied leaf word.
bool Set(void* header, int32_t index);           // 0x312b110, true also if already set.
void Clear(void* header, int32_t index);         // 0x312b540, preserves peak count.
void Reset(void* header);                       // 0x312b810, zero all levels, preserve peak.
// 0x312b1a0: caller supplies enough u16 entries for every bit through highest;
// output indices deliberately truncate above 65535. No count/capacity clamp.
uint32_t List(uint16_t* output, const void* header);
// 0x312b720: partition caller-owned contiguous storage into top/middle/leaf
// arrays and clear them. Nonpositive capacity/null backing clears the header.
void Init(void* header, int32_t capacity, void* backing);
}  // namespace msm2::bitmap
