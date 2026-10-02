// Inline length / normalize idioms, each in the instruction order of the site named in math.h.
#include "msm2/math.h"

namespace msm2 {

sf Len_MaxYZX(const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  sf m = fmax_sse(fmax_sse(fabs_bits(y), fabs_bits(z)), fabs_bits(x));
  sf s = sf(1.0f) / m;
  sf ys = s * y, zs = z * s, xs = x * s;
  sf r = sqrt_ss((ys * ys + xs * xs) + zs * zs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

sf LenDiv_MaxYZX(const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  sf m = fmax_sse(fmax_sse(fabs_bits(y), fabs_bits(z)), fabs_bits(x));
  sf qy = y / m, qx = x / m, qz = z / m;
  sf r = sqrt_ss((qy * qy + qx * qx) + qz * qz) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

Vec3 Norm_MaxYZX(const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  sf m = fmax_sse(fmax_sse(fabs_bits(y), fabs_bits(z)), fabs_bits(x));
  if (!(m > sf(0.0f))) return v;
  sf s = sf(1.0f) / m;
  sf ys = s * y, zs = s * z, xs = s * x;
  sf k = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
  return {float(k * xs), float(k * ys), float(k * zs)};
}

Vec3 NormVK_MaxZYX(const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(m > sf(0.0f))) return v;
  sf s = sf(1.0f) / m;
  sf ys = y * s, zs = z * s, xs = x * s;
  sf k = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
  return {float(xs * k), float(ys * k), float(zs * k)};
}

sf LenXZ_MaxZX(sf x, sf z) {
  sf m = fmax_sse(fabs_bits(z), fabs_bits(x));
  sf s = sf(1.0f) / m;
  sf zs = s * z, xs = s * x;
  sf r = sqrt_ss(zs * zs + xs * xs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

sf LenXZ_MaxZ0X(sf x, sf z) {
  sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  sf s = sf(1.0f) / m;
  sf xs = s * x, zs = s * z;
  sf r = sqrt_ss(zs * zs + xs * xs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

sf LenXZ_MaxXZ(sf x, sf z) {
  sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
  sf s = sf(1.0f) / m;
  sf zs = s * z, xs = s * x;
  sf r = sqrt_ss(zs * zs + xs * xs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

sf LenXZ_MaxXZ_SumXZ(sf x, sf z) {
  sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
  sf s = sf(1.0f) / m;
  sf zs = s * z, xs = s * x;
  sf r = sqrt_ss(xs * xs + zs * zs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

XZ NormXZ_MaxZX(sf x, sf z) {
  sf m = fmax_sse(fabs_bits(z), fabs_bits(x));
  if (!(m > sf(0.0f))) return {x, z};
  sf s = sf(1.0f) / m;
  sf zs = s * z, xs = s * x;
  sf k = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
  return {k * xs, k * zs};
}

XZ NormXZ_MaxZ0X(sf x, sf z) {
  sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return {x, z};
  sf s = sf(1.0f) / m;
  sf zs = s * z, xs = s * x;
  sf k = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
  return {k * xs, k * zs};
}

}  // namespace msm2
