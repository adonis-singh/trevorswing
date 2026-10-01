// LedgePath curve objects rebuilt from the lp_curve records (InitFromBaked) of the first test set session that
// has them, for oracle tests that need real curve transforms.
#pragma once
#include <memory>
#include <vector>

#include "common.h"

namespace ledgetest {

struct LoadedCurve {
  std::unique_ptr<CurveObject> obj;
  std::vector<uint8_t> baked;  // the record InitFromBaked read
  uint32_t f5c;
  float f6c;  // the clock InitFromBaked writes to +0x6c
};

inline std::unique_ptr<CurveObject> build(const LoadedCurve& c) {
  auto obj = std::make_unique<CurveObject>();
  obj->x.f5c = c.f5c;
  InitFromBaked(*obj, c.baked.data(), c.f6c);
  return obj;
}

inline std::vector<LoadedCurve> load_curves(const char* recordings, const char* testset) {
  std::vector<LoadedCurve> curves;
  for (auto& dir : ts::testset(recordings, testset)) {
    const auto rec = ts::Recording::load(dir, {"lp_curve"});
    for (auto& c : rec.calls("lp_curve")) {
      auto src = c.pre_dump("src");
      auto Rw = c.post_dump("R");
      CurveXform want;
      std::memcpy(&want, Rw.data(), sizeof(want));
      if ((ts::at<uint32_t>(src, 0x7c) & 0x7fffffff) > src.size() || ts::at<uint16_t>(src, 0x9c) > 32 ||
          ts::at<uint16_t>(src, 0x9c) < 2 || want.curve.nsamples > 256)
        continue;
      LoadedCurve lc{nullptr, {src.begin(), src.end()}, want.f5c, want.f6c};
      lc.obj = build(lc);
      curves.push_back(std::move(lc));
    }
    if (!curves.empty()) break;
  }
  if (curves.empty()) {
    std::fprintf(stderr, "no lp_curve records\n");
    std::exit(2);
  }
  return curves;
}

}  // namespace ledgetest
