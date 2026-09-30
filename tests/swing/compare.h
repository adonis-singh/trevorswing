// Field-by-field comparison helpers for swing driver dumps.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "recording.h"

namespace ts {

// Byte offsets of the driver that hold pointers (the port and the oracle hold their own objects there).
inline bool drv_pointer_word(size_t off) {
  static const size_t ptrs[] = {0x10, 0x128, 0x398, 0x3a0, 0x3a8, 0x3b0, 0x3b8};
  for (size_t p : ptrs)
    if (off == p || off == p + 4) return true;
  return false;
}

// Per-offset mismatch counts, printed as a table at the end.
struct FieldStats {
  std::map<size_t, uint64_t> bad;
  void print(const char* title) const {
    if (bad.empty()) return;
    std::printf("%s: mismatching words (offset: count)\n", title);
    for (auto& [off, n] : bad) std::printf("  +0x%03zx: %llu\n", off, (unsigned long long)n);
  }
};

// Compares two 0x730-byte driver images word by word, skipping pointer words.
inline void compare_drv(Checker& chk, FieldStats& st, std::span<const uint8_t> got, std::span<const uint8_t> want,
                        uint64_t frame, const char* prefix = "drv") {
  for (size_t off = 0; off + 4 <= want.size(); off += 4) {
    if (drv_pointer_word(off)) continue;
    uint32_t g, w;
    std::memcpy(&g, got.data() + off, 4);
    std::memcpy(&w, want.data() + off, 4);
    char label[48];
    std::snprintf(label, sizeof label, "%s+0x%03zx", prefix, off);
    if (!chk.eq_u32(g, w, label, frame)) st.bad[off]++;
  }
}

// Session list: explicit directories after the two standard arguments, otherwise the test set.
inline std::vector<std::string> sessions(int argc, char** argv) {
  if (argc > 3) return {argv + 3, argv + argc};
  return testset(argv[1], argv[2]);
}

}  // namespace ts
