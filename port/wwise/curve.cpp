#include "msm2/wwise_curve.h"

#include <bit>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace msm2::wwise {

namespace {

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2 wwise curve: %s\n", what);
  std::abort();
}

constexpr float F(uint32_t bits) { return std::bit_cast<float>(bits); }

constexpr float kHalfPi = F(0x3fc90fdb), kPi = F(0x40490fdb);

// The dB scaling (0x4cf38f0): v in -1..1 to sign(v) * -20 log10(1 - |v|).
float SliderToDb(float v) {
  float sign, m;
  if (v >= 0) {
    sign = -1, m = v < 1.f ? v : 1.f;
  } else {
    sign = 1, m = v >= -1.f ? v : -1.f;
  }
  return LinToDb(sign * m + 1.f) * sign;
}

}  // namespace

// v scaled into float bits, the mantissa through a quadratic.
float Pow10(float v) {
  if (!(v >= -37.f)) return 0;
  const uint32_t i = uint32_t(int64_t(v * F(0x4bd49a78) + F(0x4e7e0000)));
  const float m = F((i & 0x7fffff) + 0x3f800000);
  float r = m * F(0x3ea67f46) + F(0x3caa70de);
  r *= m;
  r += F(0x3f272ddb);
  return r * F(i & 0xff800000);
}

// The exponent times 20 log10(2) plus a rational fit of the mantissa's log.
float LinToDb(float x) {
  const uint32_t bits = std::bit_cast<uint32_t>(x);
  const float mant = F((bits & 0x7fffff) + 0x3f800000);
  const float up = mant + 1.f;
  float num = mant * mant * mant - 1.f;
  const float den = up * up * up;
  float exp = float(bits >> 23 & 0xff);
  num *= F(0x3f943d3b);
  exp -= 127.f;
  num /= den;
  exp *= F(0x40c0a8c2);
  num *= 20.f;
  return num + exp;
}

CurveTable::CurveTable(const Curve& curve) : scaling(curve.scaling) {
  if (curve.points.empty()) Fail("curve without points");
  points.reserve(curve.points.size() + 2);
  points.push_back({-FLT_MAX, curve.points.front().to, 9});
  points.insert(points.end(), curve.points.begin(), curve.points.end());
  points.push_back({FLT_MAX, curve.points.back().to, 9});
  coefs.resize(points.size() - 1);
  for (size_t i = 0; i < coefs.size(); ++i) {
    const GraphPoint &p = points[i], &q = points[i + 1];
    Coef& c = coefs[i];
    c.b = q.to - p.to;
    c.a = 1.f / (q.from - p.from);
    switch (p.interp) {
      case 9:
        c.a = 0;
        break;
      case 4:
        c.a = (q.to - p.to) * c.a;
        break;
      case 1:
      case 7:
        c.a *= kHalfPi;
        break;
      case 3:
      case 5:
        c.a *= kPi;
        break;
      case 2:
        c.b *= -0.5f;
        break;
      case 6:
        c.b *= 0.5f;
        break;
    }
  }
}

float CurveTable::Eval(float x, uint32_t& segment) const {
  const uint32_t n = uint32_t(points.size());
  uint32_t i = segment;
  if (!(x < points[i].from)) {
    while (i + 1 < n && !(x < points[i + 1].from)) segment = ++i;
  } else {
    while (i != 0 && x < points[i].from) segment = --i;
  }
  const GraphPoint &p = points[i], &q = points[i + 1];
  const float t = (x - p.from) * coefs[i].a, b = coefs[i].b, y0 = p.to, y1 = q.to;
  float v;
  switch (p.interp) {
    case 4:
    case 9:
      v = t + y0;
      break;
    case 6:  // Exp1
      v = (t + 1.f) * t * b + y0;
      break;
    case 7: {  // SineRecip: cos by polynomial
      const float t2 = t * t;
      float k = F(0x3d29ef0f) - t2 * F(0x3aa69eb6);
      k *= t2;
      k -= F(0x3efff486);
      k *= t2;
      k += F(0x3f7fff90);
      v = y1 - k * b;
      break;
    }
    case 8:  // Exp3
      v = t * t * (t * b) + y0;
      break;
    case 2:  // Log1
      v = (t - 3.f) * t * b + y0;
      break;
    case 1: {  // Sine: sin by polynomial
      const float k = ((F(0x3ebac154) - t * F(0x3dedc8ba)) * t - (F(0x3dedc8b9) - t * F(0x3d1760c7)) * t * t) +
                      (F(0x3f7c9c57) - t * F(0x3ea0d125));
      v = k * t * b + y0;
      break;
    }
    case 0: {  // Log3
      const float u = 1.f - t;
      v = y1 - b * u * (u * u);
      break;
    }
    case 5: {  // SCurve: (1 - cos) / 2 by polynomial
      const float t2 = t * t;
      float k = t2 * F(0x39fe3151) - F(0x3ca0ad34);
      k *= t2;
      k += F(0x3e7d9e76);
      k *= t2;
      k += F(0x3a36a2e4);
      v = (k < 1.f ? k : 1.f) * b + y0;
      break;
    }
    case 3: {  // InvSCurve: sin / 2 by polynomial, mirrored past pi/2
      const bool far = t > kHalfPi;
      const float u = far ? kPi - t : t, u2 = u * u;
      float k = F(0x3b881741) - u2 * F(0x38c08e8f);
      k *= u2;
      k -= F(0x3daaa5d9);
      k *= u2;
      k += F(0x3effffc7);
      k *= u;
      v = (far ? 1.f - k : k) * b + y0;
      break;
    }
    default:
      v = 0;
  }
  switch (scaling) {
    case 2:
      return SliderToDb(v);
    case 3:
      return Pow10(v);
    case 4:
      return Pow10(v * 0.05f);
    default:
      return v;
  }
}

}  // namespace msm2::wwise
