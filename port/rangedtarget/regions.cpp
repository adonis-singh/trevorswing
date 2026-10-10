// 0x10dd170 / 0x10dd840: the stick-relative angle regions of the move-stick scoring (docs/re/ranged-target.md).
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
sf Abs(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }

struct XZ {
  sf x, z;
};
// The (x, z) of a vector scaled to unit length by the robust form (left alone when its largest component is not above 0).
XZ UnitXZ(const Vec3& v) {
  const sf zero(0.0f), one(1.0f);
  sf x(v.x), z(v.z);
  const sf m = fmax_sse(fmax_sse(Abs(z), zero), Abs(x));
  if (m > zero) {
    const sf s = one / m;
    const sf nz = s * z, nx = s * x;
    const sf k = one / sqrt_ss(nz * nz + nx * nx);
    x = k * nx;
    z = k * nz;
  }
  return {x, z};
}

sf AngleDegrees(const Vec3& a, const Vec3& b) {
  const XZ u = UnitXZ(a), w = UnitXZ(b);
  const sf dot = w.z * u.z + w.x * u.x;
  return sf(crt_acosf(fmin_sse(fmax_sse(dot, sf(-1.0f)), sf(1.0f)).v)) * FloatFromBits(0x42652ee0);
}

// The nearest region at or above / at or below the angle (the loop of both functions): indices or -1.
struct Neighbours {
  int above = -1, below = -1;
};
template <class Angle> Neighbours Nearest(int32_t count, sf angle, Angle regionAngle) {
  Neighbours n;
  sf distAbove(-1.0f), distBelow(-1.0f);
  for (int32_t i = 0; i < count; ++i) {
    const sf a = regionAngle(i);
    if (a >= angle) {  // not below (vcomiss / jb)
      const sf d = a - angle;
      if (n.above == -1 || !(d >= distAbove)) {
        n.above = i;
        distAbove = d;
      }
      if (a > angle) continue;
    }
    const sf d = angle - a;
    if (n.below == -1 || !(d >= distBelow)) {
      n.below = i;
      distBelow = d;
    }
  }
  return n;
}

// The interpolation fraction between the lower and upper region angles.
sf Fraction(sf angle, sf lower, sf upper) {
  const sf zero(0.0f), one(1.0f);
  const sf span = upper - lower;
  if (Abs(span) > FloatFromBits(0x38d1b717)) return fmin_sse(fmax_sse((angle - lower) / span, zero), one);
  if (angle >= lower) return lower < angle ? one : sf(0.5f);
  return zero;
}
}  // namespace

float AngleConfidence(const uint8_t* p, const Vec3& stick, const Vec3& reference) {
  const sf zero(0.0f), one(1.0f);
  const uint8_t* cfg = rd<const uint8_t*>(p, off::kSelection);
  const sf angle = AngleDegrees(stick, reference);
  const int32_t count = rd<int32_t>(cfg, 0xf8);
  const uint8_t* regions = DynArrayData(cfg + 0xf0);
  const auto region = [&](int32_t i) { return regions + size_t(i) * 0x10; };
  sf confidence = one;
  if (count > 0) {
    const Neighbours n = Nearest(count, angle, [&](int32_t i) { return rdf(region(i), 8); });
    if (n.below != -1) {
      const uint8_t* lower = region(n.below);
      if (n.above != -1) {
        const uint8_t* upper = region(n.above);
        const sf t = Fraction(angle, rdf(lower, 8), rdf(upper, 8));
        confidence = (rdf(upper, 0xc) - rdf(lower, 0xc)) * t + rdf(lower, 0xc);
      } else {
        confidence = rdf(lower, 0xc);
      }
    } else if (n.above != -1) {
      confidence = rdf(region(n.above), 0xc);
    }
  }
  const sf blend = fmin_sse(fmax_sse(rdf(p, 0x9f14) * FloatFromBits(0x3f8e38e4), zero), one);
  return ((confidence - one) * blend + one).v;
}

void AngleRegionAt(const uint8_t* p, const Vec3& stick, const Vec3& reference, float* inner, float* outer) {
  const uint8_t* cfg = rd<const uint8_t*>(p, off::kSelection);
  const sf angle = AngleDegrees(stick, reference);
  const int32_t count = rd<int32_t>(cfg, 0xe8);
  const uint8_t* regions = DynArrayData(cfg + 0xe0);
  const auto region = [&](int32_t i) { return regions + size_t(i) * 0x18; };
  if (count <= 0) {
    *inner = 0.0f;
    *outer = 45.0f;
    return;
  }
  const Neighbours n = Nearest(count, angle, [&](int32_t i) { return rdf(region(i), 0x10); });
  if (n.below != -1 && n.above != -1) {
    const uint8_t* lower = region(n.below);
    const uint8_t* upper = region(n.above);
    const sf t = Fraction(angle, rdf(lower, 0x10), rdf(upper, 0x10));
    *inner = ((rdf(upper, 8) - rdf(lower, 8)) * t + rdf(lower, 8)).v;
    *outer = ((rdf(upper, 0xc) - rdf(lower, 0xc)) * t + rdf(lower, 0xc)).v;
  } else if (n.below != -1 || n.above != -1) {
    const uint8_t* e = region(n.below != -1 ? n.below : n.above);
    *inner = rd<float>(e, 8);
    *outer = rd<float>(e, 0xc);
  } else {
    *inner = 0.0f;
    *outer = 45.0f;
  }
}
}  // namespace msm2::rt
