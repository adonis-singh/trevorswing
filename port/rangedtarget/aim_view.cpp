// 0x10e34c0 (the aim view line) and 0x10e1f90 (the aim-view pick setup): docs/re/ranged-target.md "Pick machinery".
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
sf Abs(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
sf C(uint32_t bits) { return FloatFromBits(bits); }
}  // namespace

bool ViewLine(uint8_t* p, const uint8_t* q, uint8_t* r, bool force) {
  const sf zero(0.0f), one(1.0f);
  const Vec3 d = {(rdf(q, 0x14) - rdf(p, 0x9f30)).v, (rdf(q, 0x18) - rdf(p, 0x9f34)).v, (rdf(q, 0x1c) - rdf(p, 0x9f38)).v};
  const Vec3 v = Rotate(d, rd<Quat>(p, 0x9f40));
  const sf vz(v.z);
  if (!(vz > zero) && !force) return false;
  sf ux(v.x), uy(v.y), uz = vz;
  if (vz > zero || vz < zero) {  // vucomiss / je: equal or unordered keeps the vector
    const sf k = one / vz;
    ux = k * sf(v.x);
    uy = k * sf(v.y);
    uz = k * vz;
  }
  const sf o0 = rdf(p, 0xa074), dx = rdf(p, 0xa08c), o1 = rdf(p, 0xa078), dy = rdf(p, 0xa090), o2 = rdf(p, 0xa07c), dz = rdf(p, 0xa094);
  const sf t0 = (ux - o0) * dx + (uy - o1) * dy;
  const sf t = fmin_sse(fmax_sse(t0 + (uz - o2) * dz, zero), rdf(p, 0xa098));
  const sf wx = dx * t + o0, wz = dz * t + o2, wy = dy * t + o1;
  if (!(wz > zero) && !force) return false;
  const sf m00 = rdf(p, 0x9f00), m01 = rdf(p, 0x9f04), m02 = rdf(p, 0x9f08), m10 = rdf(p, 0x9f10), m11 = rdf(p, 0x9f14),
           m12 = rdf(p, 0x9f18), m20 = rdf(p, 0x9f20), m21 = rdf(p, 0x9f24), m22 = rdf(p, 0x9f28);
  const sf ox = rdf(p, 0x9f30), oy = rdf(p, 0x9f34), oz = rdf(p, 0x9f38);
  std::memcpy(r + 0x38, p + 0x9f30, 8);
  std::memcpy(r + 0x40, p + 0x9f38, 4);
  std::memcpy(r + 0x44, p + 0x9f70, 8);
  std::memcpy(r + 0x4c, p + 0x9f78, 4);
  sf X = ((m00 * wx + wz * m20) + (m10 * wy + ox)) - ox;
  sf Y = ((m21 * wz + m01 * wx) + (m11 * wy + oy)) - oy;
  sf Z = ((m22 * wz + m02 * wx) + (m12 * wy + oz)) - oz;
  const sf m = fmax_sse(fmax_sse(Abs(Z), Abs(Y)), Abs(X));
  if (m > zero) {
    const sf k = one / m;
    const sf y = k * Y, z = k * Z, x = k * X;
    const sf k2 = one / sqrt_ss((y * y + x * x) + z * z);
    X = k2 * x;
    Y = k2 * y;
    Z = k2 * z;
  }
  wrf(r, 0x50, X);
  wrf(r, 0x54, Y);
  wrf(r, 0x58, Z);
  sf X2 = rdf(r, 0x50), Z2 = Z;
  const sf mxz = fmax_sse(fmax_sse(Abs(Z), zero), Abs(X2));
  if (mxz > zero) {
    const sf k = one / mxz;
    const sf x = k * X2, z = k * Z;
    const sf k2 = one / sqrt_ss(z * z + x * x);
    X2 = k2 * x;
    Z2 = k2 * z;
  }
  wrf(r, 0x5c, X2);
  wrf(r, 0x60, zero);
  wrf(r, 0x64, Z2);
  return true;
}

bool SetupAimView(uint8_t* p, uint8_t* r, uint16_t type, const ViewConeGlobals& g, uint64_t callback) {
  const sf zero(0.0f);
  wr<uint64_t>(r, 0, callback);
  wr<uint16_t>(r, 0x7a, 1);
  wr<uint16_t>(r, 0x78, type);
  wr<uint32_t>(r, 0x8c, 0);
  const sf a = rdf(p, 0xa0f8 + size_t(type) * 8), b = rdf(p, 0xa0fc + size_t(type) * 8);
  wrf(r, 0x90, a);
  wrf(r, 0x94, b);
  wrf(r, 0x98, !(a >= zero) ? sf(-1.0f) : a * a);
  wrf(r, 0x9c, !(b >= zero) ? sf(-1.0f) : b * b);
  const sf margin = rdf(p, 0xa160 + size_t(type) * 4);
  wrf(r, 0xa0, !(a >= zero) ? sf(-1.0f) : (a + margin) * (a + margin));
  wrf(r, 0xa4, !(b >= zero) ? sf(-1.0f) : (b + margin) * (b + margin));
  wr<uint32_t>(r, 0x84, 0);
  wr<uint32_t>(r, 0x88, 0x42b40000);
  std::memcpy(r + 0x38, p + 0x9f30, 8);
  r[0xd8] |= 4;
  std::memcpy(r + 0x40, p + 0x9f38, 4);
  wr<float>(r, 0x68, g.f[0]);
  wr<float>(r, 0x6c, g.f[2]);
  wr<float>(r, 0x74, g.f[3]);
  wr<float>(r, 0x70, g.f[1]);
  wrf(r, 0xb4, C(0x3e4ccccd) < rdf(p, 0xa070) ? C(0x3f666666) : C(0x3f4ccccd));
  wr<uint32_t>(r, 0x10, rd<uint32_t>(p, 0xe494 + size_t(type) * 0xc));
  wr<uint32_t>(r, 0xb8, 0x3f800000);
  return true;
}
}  // namespace msm2::rt
