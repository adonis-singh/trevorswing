// Shared helpers for the camera differential tests.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/camera.h"
#include "recording.h"

namespace camtest {

// Sessions: tests/testset.txt, or CAMERA_SESSIONS=a,b,c (directories under the recordings dir) for dev work.
inline std::vector<std::string> sessions(const std::string& rec_dir, const std::string& testset_file) {
  const char* env = std::getenv("CAMERA_SESSIONS");
  if (!env) return ts::testset(rec_dir, testset_file);
  std::vector<std::string> out;
  std::string s = env;
  size_t p = 0;
  while (p <= s.size()) {
    size_t q = s.find(',', p);
    if (q == std::string::npos) q = s.size();
    if (q > p) out.push_back(rec_dir + "/" + s.substr(p, q - p));
    p = q + 1;
  }
  return out;
}

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() != sizeof(T)) {
    std::fprintf(stderr, "dump size %zu != %zu\n", d.size(), sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

// Position of a call's pre record in the recording's record list (file order).
inline size_t pre_index(const ts::Recording& rec, const ts::Call& c) { return c.pre - rec.records.data(); }
inline size_t post_index(const ts::Recording& rec, const ts::Call& c) { return c.post - rec.records.data(); }

// Calls of a hook the session may predate (empty then).
inline std::vector<ts::Call> calls_if(const ts::Recording& rec, const char* name) {
  return rec.hook_by_name(name) ? rec.calls(name) : std::vector<ts::Call>{};
}

// Calls of one hook indexed by pre record, to find the call nested inside an outer call (mid hooks).
struct Nested {
  std::vector<std::pair<size_t, const ts::Call*>> calls;
  const ts::Call* inside(const ts::Recording& rec, const ts::Call& outer) const {
    size_t a = pre_index(rec, outer), b = post_index(rec, outer);
    auto it = std::upper_bound(calls.begin(), calls.end(), a, [](size_t v, auto& e) { return v < e.first; });
    return it != calls.end() && it->first < b ? it->second : nullptr;
  }
};

inline Nested nested(const ts::Recording& rec, const std::vector<ts::Call>& calls) {
  Nested n;
  for (auto& c : calls) n.calls.push_back({pre_index(rec, c), &c});
  return n;
}

// The call of an outer hook that encloses a given call (for inputs dumped once per outer call).
struct Enclosing {
  std::vector<std::pair<size_t, const ts::Call*>> calls;
  const ts::Call* of(const ts::Recording& rec, const ts::Call& inner) const {
    size_t a = pre_index(rec, inner);
    auto it = std::upper_bound(calls.begin(), calls.end(), a, [](size_t v, auto& e) { return v < e.first; });
    if (it == calls.begin()) return nullptr;
    --it;
    return post_index(rec, *it->second) > post_index(rec, inner) ? it->second : nullptr;
  }
};

inline Enclosing enclosing(const ts::Recording& rec, const std::vector<ts::Call>& calls) {
  Enclosing e;
  for (auto& c : calls) e.calls.push_back({pre_index(rec, c), &c});
  return e;
}

// Compares two structs as 32-bit words; prints the byte offset of the first few mismatches.
template <class T>
bool eq_words(ts::Checker& chk, const T& got, const T& want, const char* what, uint64_t frame) {
  static_assert(sizeof(T) % 4 == 0);
  uint32_t g[sizeof(T) / 4], w[sizeof(T) / 4];
  std::memcpy(g, &got, sizeof(T));
  std::memcpy(w, &want, sizeof(T));
  chk.checked++;
  int bad = 0;
  for (size_t i = 0; i < sizeof(T) / 4; i++) {
    if (g[i] == w[i]) continue;
    if (chk.failed < 20 && bad < 6) {
      float gf, wf;
      std::memcpy(&gf, &g[i], 4);
      std::memcpy(&wf, &w[i], 4);
      std::printf("  %s frame %llu %s+0x%zx: got %08x (%.9g) want %08x (%.9g)\n", chk.name.c_str(),
                  (unsigned long long)frame, what, i * 4, g[i], gf, w[i], wf);
    }
    bad++;
  }
  if (bad) chk.failed++;
  return bad == 0;
}

}  // namespace camtest
