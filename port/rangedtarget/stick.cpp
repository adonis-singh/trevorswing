// 0x10d9780: the processor's move-stick turn (docs/re/ranged-target.md, stage 3).
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
sf Abs(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
bool IsZero(sf x) { return !(x < sf(0.0f) || x > sf(0.0f)); }  // vucomiss / jne: equal or unordered
}  // namespace

Vec3 StickTurn(const uint8_t* p, const Vec3& in, bool enabled) {
  if (!enabled) return in;
  const uint8_t* cfg = rd<const uint8_t*>(p, off::kSelection);
  const sf limit = rdf(cfg, 0xc8);
  const sf zero(0.0f), one(1.0f);
  if (IsZero(limit)) return in;
  if (IsZero(in.x) && IsZero(in.y) && IsZero(in.z)) return in;
  const sf x(in.x), z(in.z);
  const sf m = fmax_sse(Abs(x), Abs(z));
  const sf s = one / m;
  const sf nz = z * s, nx = x * s;
  const sf l = sqrt_ss(nz * nz + nx * nx);
  const sf len = zero < m ? l * m : zero;
  const sf k = one / len;
  const sf dot = (k * x) * rdf(p, 0x9f54) + (k * z) * rdf(p, 0x9f5c);
  const sf angle = sf(crt_acosf(fmin_sse(fmax_sse(dot, sf(-1.0f)), one).v)) * FloatFromBits(0x42652ee0);
  const sf elevation = rdf(p, 0x9f50);
  const sf ramp = sf(Ramp(angle.v, 90.0f, 45.0f)) * elevation;
  const sf turn = zero <= elevation ? ramp : -ramp;
  const sf capped = fmin_sse(turn, limit * FloatFromBits(0x3c8efa35));
  const sf radians = zero <= elevation ? capped : -capped;
  const Vec3 axis = {in.z, 0.0f, (-x).v};
  return Rotate(in, AxisAngle(axis, radians.v));
}
}  // namespace msm2::rt
