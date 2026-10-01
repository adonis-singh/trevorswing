// 0x3080580 / 0x307f6a0: the engine's qsort (BSD libc, Bentley-McIlroy). The element order for equal keys is
// part of the behaviour, so callers that sort records with ties use this instead of std::sort.
#pragma once
#include <cstddef>

namespace msm2 {

// cmp(a, b) < 0 when a sorts first.
using QsortCmp = int (*)(const void* a, const void* b);

void Qsort(void* base, size_t n, size_t es, QsortCmp cmp);

}  // namespace msm2
