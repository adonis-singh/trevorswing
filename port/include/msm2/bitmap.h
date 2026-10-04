#pragma once
#include <cstdint>

namespace msm2::bitmap {
// Native 0x28-byte header: borrowed u64 arrays at +0/+8/+0x10 (full
// summaries/top, summaries/middle, occupied/leaf); signed capacity/count/
// highest index/peak count at +0x18/+0x1c/+0x20/+0x24. Bit zero is the MSB.
// Storage and initialization belong to the caller; these functions own no heap.
uint32_t Allocate(void* header);                  // 0x312af80, UINT32_MAX if exhausted.
void UpdateSummary(void* header, int32_t word);  // 0x312b8b0, a newly occupied leaf word.
}  // namespace msm2::bitmap
