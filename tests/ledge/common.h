// Shared helpers for the LedgePath tests: optional dumps and curve transforms rebuilt from dumps.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "msm2/ledge.h"
#include "recording.h"

namespace ledgetest {

using namespace msm2;
using namespace msm2::ledge;

// Dump bytes, or an empty span if the dump was unreadable (null pointer in the game).
inline std::span<const uint8_t> opt_dump(const ts::Call& c, int phase, const std::string& label) {
  const ts::CallRecord* cr = phase ? c.post : c.pre;
  for (auto& def : c.hook->dumps) {
    if (def.phase != phase || def.label != label) continue;
    for (auto& d : cr->dumps)
      if (d.id == def.id) return d.ok ? std::span<const uint8_t>(d.data) : std::span<const uint8_t>();
  }
  std::fprintf(stderr, "hook %s has no dump %s\n", c.hook->name.c_str(), label.c_str());
  std::abort();
}

// Address a dump was taken at (for size-0 dumps: the register value).
inline uint64_t addr(const ts::Call& c, const char* label, int phase = 0) {
  for (auto& def : c.hook->dumps)
    if (def.phase == phase && def.label == label)
      for (auto& d : (phase ? c.post : c.pre)->dumps)
        if (d.id == def.id) return d.addr;
  std::fprintf(stderr, "hook %s has no dump %s\n", c.hook->name.c_str(), label);
  std::abort();
}

inline Vec3 v3(std::span<const uint8_t> d, size_t off = 0) {
  return {ts::at<float>(d, off), ts::at<float>(d, off + 4), ts::at<float>(d, off + 8)};
}

// A curve transform whose curve points at copies of the dumped arrays. Curves longer than the dumps do not
// fit (fits() false). The curve points into the object itself: not copyable.
struct OwnedCurve {
  CurveXform x;
  Spline s;
  std::vector<uint8_t> pts, coef, seg;

  OwnedCurve() = default;
  OwnedCurve(const OwnedCurve&) = delete;
  bool fits() const {
    return x.curve.npts * sizeof(Vec3) <= pts.size() &&
           (!x.curve.spline || (s.n * 4 * sizeof(Vec3) <= coef.size() && (!s.seg || s.n * 2 * sizeof(float) <= seg.size())));
  }
};

// From a call with `R`, `pts`, `spl`, `coef`, `seg` dumps in `phase`.
inline void curve_from(OwnedCurve& o, const ts::Call& c, int phase) {
  auto R = phase ? c.post_dump("R") : c.pre_dump("R");
  std::memcpy(&o.x, R.data(), sizeof(CurveXform));
  auto pts = opt_dump(c, phase, "pts");
  o.pts.assign(pts.begin(), pts.end());
  o.x.curve.pts = reinterpret_cast<const Vec3*>(o.pts.data());
  o.x.curve.up = nullptr;
  o.x.curve.samples = nullptr;
  auto spl = opt_dump(c, phase, "spl");
  if (spl.empty()) {
    o.x.curve.spline = nullptr;
    return;
  }
  std::memcpy(&o.s, spl.data(), sizeof(Spline));
  auto coef = opt_dump(c, phase, "coef");
  auto seg = opt_dump(c, phase, "seg");
  o.coef.assign(coef.begin(), coef.end());
  o.seg.assign(seg.begin(), seg.end());
  o.s.coef = reinterpret_cast<const Vec3*>(o.coef.data());
  o.s.up = nullptr;
  o.s.seg = o.seg.empty() ? nullptr : reinterpret_cast<const float*>(o.seg.data());
  o.x.curve.spline = &o.s;
}

}  // namespace ledgetest
