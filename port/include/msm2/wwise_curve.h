// CAkConversionTable: an RTPC curve as Spider-Man2.exe builds (0x4cf39e0) and evaluates (0x4cf34f0) it.
#pragma once

#include <cstdint>
#include <vector>

#include "msm2/wwise_bank.h"

namespace msm2::wwise {

struct CurveTable {
  // The coefficients of a segment: t = (x - from) * a; b is the segment's rise, scaled for Log1 and Exp1.
  struct Coef {
    float a, b;
  };

  // The curve's points between two Constant end points at -FLT_MAX and FLT_MAX (holding the first and last
  // values), and the coefficients of each segment.
  explicit CurveTable(const Curve& curve);

  // The curve at `x`, searching from `segment` and leaving it on x's segment, then the scaling: 2 (dB) maps the
  // values -1..1 to dB, 3 is 10^v, 4 is dB to linear. `x` is finite and below FLT_MAX.
  float Eval(float x, uint32_t& segment) const;

  std::vector<GraphPoint> points;
  std::vector<Coef> coefs;  // points.size() - 1
  uint8_t scaling;
};

// The exe's fast 10^v (0x4cf3834; inlined as dB to linear, Pow10(dB * 0.05), in the HDR code): 0 below -37.
float Pow10(float v);

// The exe's fast 20 log10(x) for x > 0 (inlined in 0x4cf38f0, 0x4dd4206 and 0x4e3c0dd).
float LinToDb(float x);

}  // namespace msm2::wwise
