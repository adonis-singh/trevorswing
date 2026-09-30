// Shared helpers for the web-zip differential tests (spec: harness/hook/specs/testset/zip.spec).
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "msm2/zip.h"
#include "recording.h"

namespace zt {

template <class T>
T load(std::span<const uint8_t> d) {
  T v;
  if (d.size() < sizeof(T)) {
    std::memset(&v, 0, sizeof(T));
    std::memcpy(&v, d.data(), d.size());
  } else {
    std::memcpy(&v, d.data(), sizeof(T));
  }
  return v;
}

inline msm2::Vec3 vec(std::span<const uint8_t> d, size_t off = 0) {
  return {ts::at<float>(d, off), ts::at<float>(d, off + 4), ts::at<float>(d, off + 8)};
}

// The raw dump of a phase record by label; nullptr when absent or unreadable in the game.
inline const ts::Dump* raw(const ts::Recording& rec, const ts::CallRecord* r, const char* label) {
  if (!r) return nullptr;
  const ts::HookDef& h = rec.hooks.at(r->hook);
  for (auto& d : r->dumps)
    for (auto& def : h.dumps)
      if (def.id == d.id && def.label == label) return d.ok ? &d : nullptr;
  return nullptr;
}

// Index of a record in the recording (records are in write order).
inline size_t idx(const ts::Recording& rec, const ts::CallRecord* r) { return (size_t)(r - rec.records.data()); }

// The single complete call of `hook` on outer's thread whose post record lies strictly inside the call `outer`,
// or nullptr.
inline const ts::Call* inner(const ts::Recording& rec, const std::vector<ts::Call>& calls, const ts::Call& outer) {
  const ts::Call* found = nullptr;
  size_t a = idx(rec, outer.pre), b = idx(rec, outer.post);
  for (auto& c : calls) {
    size_t i = idx(rec, c.post);
    if (i > a && i < b && c.post->tid == outer.pre->tid) {
      if (found) {
        std::fprintf(stderr, "two inner calls of %s in one call\n", c.hook->name.c_str());
        __builtin_trap();
      }
      found = &c;
    }
  }
  return found;
}

// All complete calls of `hook` on outer's thread made inside the call `outer`, in call order.
inline std::vector<const ts::Call*> inner_all(const ts::Recording& rec, const std::vector<ts::Call>& calls,
                                              const ts::Call& outer) {
  std::vector<const ts::Call*> v;
  size_t a = idx(rec, outer.pre), b = idx(rec, outer.post);
  for (auto& c : calls) {
    size_t i = idx(rec, c.pre);
    if (i > a && i < b && c.pre->tid == outer.pre->tid) v.push_back(&c);
  }
  std::sort(v.begin(), v.end(), [&](const ts::Call* x, const ts::Call* y) { return idx(rec, x->pre) < idx(rec, y->pre); });
  return v;
}

// MoverStandard kinematics from a dump that starts at mover+0x2d0.
inline msm2::zip::MoverKinematics mover_kin(std::span<const uint8_t> mv) {
  return {vec(mv, 0x2d4 - 0x2d0), vec(mv, 0x304 - 0x2d0), vec(mv, 0x3c4 - 0x2d0), ts::at<float>(mv, 0x44c - 0x2d0)};
}

inline void eq_vec(ts::Checker& chk, const msm2::Vec3& got, const msm2::Vec3& want, const char* what, uint64_t f) {
  char b[96];
  std::snprintf(b, sizeof b, "%s.x", what);
  chk.eq_f32(got.x, want.x, b, f);
  std::snprintf(b, sizeof b, "%s.y", what);
  chk.eq_f32(got.y, want.y, b, f);
  std::snprintf(b, sizeof b, "%s.z", what);
  chk.eq_f32(got.z, want.z, b, f);
}

}  // namespace zt
