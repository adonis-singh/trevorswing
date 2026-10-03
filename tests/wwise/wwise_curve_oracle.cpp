// msm2::wwise::CurveTable against Spider-Man2.exe's CAkConversionTable: random curves (1-8 points, repeated x,
// every interpolation, scalings 0-4) built by 0x4cf39e0 and ours, the points and segment coefficients bit-equal;
// then 50 evaluations each through 0x4cf34f0 from a random start segment: value bits and the segment it leaves.
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "msm2/wwise_curve.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

using namespace msm2::wwise;

namespace {

MSABI void* Memcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }

// The exe's table: points (count of them, then one coefficient pair per point), count, scaling.
struct ExeTable {
  uint8_t* points;
  uint32_t count, scaling;
};

bool Same(float a, float b) { return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b) || (std::isnan(a) && std::isnan(b)); }

}  // namespace

int main() {
  const ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memcpy", (const void*)&Memcpy);
  const auto build = o.fn<MSABI void (*)(ExeTable*, const GraphPoint*, uint32_t, uint32_t)>(0x4cf39e0);
  const auto eval = o.fn<MSABI float (*)(const ExeTable*, float, uint32_t*)>(0x4cf34f0);

  std::mt19937_64 gen(1);
  const auto uniform = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(gen); };
  const auto real = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(gen); };
  size_t curves = 0, evals = 0, badBuild = 0, badEval = 0;
  for (int c = 0; c < 100000; ++c, ++curves) {
    Curve curve;
    curve.scaling = uint8_t(uniform(0, 4));
    const int n = uniform(1, 8);
    float x = real(-100, 100);
    for (int k = 0; k < n; ++k) {
      const float to = curve.scaling == 2 ? real(-1.2f, 1.2f) : curve.scaling == 3 ? real(-40, 5) : real(-100, 20);
      curve.points.push_back({x, to, uint32_t(uniform(0, 9))});
      x += uniform(0, 7) == 0 ? 0 : real(0.01f, 50);
    }
    const CurveTable ours(curve);
    std::vector<uint8_t> buffer((n + 2) * 20);
    ExeTable exe{buffer.data(), uint32_t(n + 2), 0};
    build(&exe, curve.points.data(), uint32_t(n), curve.scaling);
    bool same = exe.scaling == ours.scaling && std::memcmp(buffer.data(), ours.points.data(), (n + 2) * 12) == 0 &&
                std::memcmp(buffer.data() + (n + 2) * 12, ours.coefs.data(), (n + 1) * 8) == 0;
    if (!same) {
      if (++badBuild <= 10) std::printf("curve %d (%d points, scaling %d): built tables differ\n", c, n, curve.scaling);
      continue;
    }
    for (int e = 0; e < 50; ++e, ++evals) {
      const float at = uniform(0, 4) == 0 ? curve.points[uniform(0, n - 1)].from
                                          : real(curve.points.front().from - 20, curve.points.back().from + 20);
      uint32_t segExe = uint32_t(uniform(0, n)), segOurs = segExe;
      const float theirs = eval(&exe, at, &segExe), mine = ours.Eval(at, segOurs);
      if (!Same(theirs, mine) || segExe != segOurs) {
        if (++badEval <= 20)
          std::printf("curve %d (%d points, scaling %d) at %a: exe %a segment %u, ours %a segment %u\n", c, n,
                      curve.scaling, at, theirs, segExe, mine, segOurs);
        break;
      }
    }
  }
  std::printf("wwise_curve_oracle: %zu curves (%zu built differently), %zu evaluations, %zu mismatched\n", curves,
              badBuild, evals, badEval);
  return badBuild || badEval ? 1 : 0;
}
