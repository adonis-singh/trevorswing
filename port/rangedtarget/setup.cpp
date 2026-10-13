// The pick setups 0x10e2110, 0x10e24e0, 0x10e28a0 and 0x10e2c10 (docs/re/ranged-target.md "Pick machinery"): they differ in where
// the direction comes from and in a few flag bits, and share everything else.
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
sf Abs(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
bool IsZero(sf x) { return !(x < sf(0.0f) || x > sf(0.0f)); }  // vucomiss / jne: equal or unordered

enum class Flags { Stick, Directed, Narrow, Target };

// Fills the record from the direction's three floats (already stored at +0x50) and the processor; `flags` selects the +0xd8 bits.
void Fill(uint8_t* p, uint8_t* r, uint16_t type, uint16_t kind, Flags flags, bool flag, bool setBit0InD9) {
  const sf zero(0.0f), one(1.0f);
  const uint8_t* cfg = rd<const uint8_t*>(p, off::kSelection);
  wr<uint64_t>(r, 0, callback::kGeneral);
  wr<uint16_t>(r, 0x7a, kind);
  wr<uint16_t>(r, 0x78, type);
  {  // the direction's XZ, normalized; the record's +0x5c holds (x, 0, z)
    sf x = rdf(r, 0x50), z = rdf(r, 0x58);
    const sf m = fmax_sse(fmax_sse(Abs(z), zero), Abs(x));
    if (m > zero) {
      const sf s = one / m;
      const sf nz = s * z, nx = s * x;
      const sf k = one / sqrt_ss(nz * nz + nx * nx);
      x = k * nx;
      z = k * nz;
    }
    wrf(r, 0x5c, x);
    wrf(r, 0x60, zero);
    wrf(r, 0x64, z);
  }
  std::memcpy(r + 0x44, p + off::kHeroPosition, 8);
  std::memcpy(r + 0x4c, p + off::kHeroPosition + 8, 4);
  std::memcpy(r + 0x38, p + off::kHeroPosition, 8);
  std::memcpy(r + 0x40, p + off::kHeroPosition + 8, 4);
  FindPerAction(p, r, flags != Flags::Target);  // the 0x10e11a0 loop (inline in 0x10e2110 / 0x10e24e0 / 0x10e2f40, which does not adopt a stick type)
  const uint32_t bit = 1u << (type & 31);
  wr<uint64_t>(r, 0x30, 0);
  r[0xbd] = 0;
  if (bit & 0x1106) {
    wr<const uint8_t*>(r, 0x30, cfg + 0x588);
  } else if (bit & 0xc88) {
    wr<const uint8_t*>(r, 0x30, cfg + 0x598);
    r[0xbd] = 1;
  }
  wr<uint32_t>(r, 0x8c, 0);
  const sf a = rdf(p, 0xa0f8 + size_t(type) * 8), b = rdf(p, 0xa0fc + size_t(type) * 8);
  wrf(r, 0x90, a);
  wrf(r, 0x94, b);
  wrf(r, 0x98, !(a >= zero) ? sf(-1.0f) : a * a);
  wrf(r, 0x9c, !(b >= zero) ? sf(-1.0f) : b * b);
  const sf margin = rdf(p, 0xa160 + size_t(type) * 4);
  wrf(r, 0xa0, !(a >= zero) ? sf(-1.0f) : (a + margin) * (a + margin));
  wrf(r, 0xa4, !(b >= zero) ? sf(-1.0f) : (b + margin) * (b + margin));
  wr<uint32_t>(r, 0xb0, 0x3dfae147);
  const uint8_t* entry = rd<const uint8_t*>(r, 0x28);
  const uint8_t bit6 = (entry && entry[0xc]) ? 0x40 : 0;
  const uint8_t d8 = r[0xd8];
  uint8_t v = d8;
  switch (flags) {
    case Flags::Stick:
      v = uint8_t((d8 & 0xfd) | uint8_t(flag + flag));
      r[0xd8] = uint8_t((v & 0xb7) | bit6);
      break;
    case Flags::Directed:
      v = uint8_t((d8 & 0xfd) | uint8_t(flag + flag));
      r[0xd8] = uint8_t((v & 0xb7) | 0x10 | bit6);
      break;
    case Flags::Narrow: r[0xd8] = uint8_t((d8 & 0xb5) | bit6); break;
    case Flags::Target: r[0xd8] = uint8_t((d8 & 0xbd) | 8 | bit6); break;
  }
  const uint8_t* instance = DynArrayData(cfg + 0xd8 + 0x3e0) + size_t(r[0x7b]) * 0x50;
  if (setBit0InD9) r[0xd9] |= 1;
  r[0xd8] = uint8_t((r[0xd8] & 0x7f) | uint8_t(instance[0x44] << 7));
  sf pitch = zero;
  if (IsZero(rdf(r, 0x50)) && IsZero(rdf(r, 0x54)) && IsZero(rdf(r, 0x58))) {
    wrf(r, 0x7c, zero);
  } else {
    wrf(r, 0x7c, sf(Atan2(rd<float>(r, 0x50), rd<float>(r, 0x58))));
    pitch = sf(NegElev(rd<Vec3>(r, 0x50)));
  }
  wrf(r, 0x80, pitch);
  if (flags == Flags::Target) {
    wr<uint32_t>(r, 0x84, 0x43340000);
    wr<uint32_t>(r, 0x88, 0x43340000);
    wr<uint32_t>(r, 0xb8, 0x3f800000);
    return;
  }
  const Vec3 stick = rd<Vec3>(r, 0x50), facing = rd<Vec3>(p, 0x9f54);
  wr<float>(r, 0xb8, AngleConfidence(p, stick, facing));
  float inner, outer;
  AngleRegionAt(p, stick, facing, &inner, &outer);
  wr<float>(r, 0x84, inner);
  wr<float>(r, 0x88, outer);
}

void CopyDirection(uint8_t* r, const uint8_t* from) {
  std::memcpy(r + 0x50, from, 8);
  std::memcpy(r + 0x58, from + 8, 4);
}
}  // namespace

bool SetupStick(uint8_t* p, uint8_t* r, uint16_t type, bool flag) {
  // Fill needs the direction at +0x50 first and writes the kind before reading it: the original stores the kind, the type and the
  // direction in that order, then normalizes; none of the three depends on the others.
  CopyDirection(r, p + 0xa034);
  Fill(p, r, type, 3, Flags::Stick, flag, true);
  return true;
}

bool SetupDirected(uint8_t* p, uint8_t* r, uint16_t type, const Vec3& direction, bool flag) {
  CopyDirection(r, reinterpret_cast<const uint8_t*>(&direction));
  Fill(p, r, type, 6, Flags::Directed, flag, true);
  return true;
}

bool SetupLatchedStick(uint8_t* p, uint8_t* r, uint16_t type, bool flag) {
  if (IsZero(rdf(p, 0xa1e4)) && IsZero(rdf(p, 0xa1e8)) && IsZero(rdf(p, 0xa1ec))) return false;
  CopyDirection(r, p + 0xa1e4);
  Fill(p, r, type, 0, Flags::Stick, flag, true);
  if ((p[0x9fe0] == 0 && ((rd<uint32_t>(p, 0xa064) >> (type & 31)) & 1)) || IsZero(rdf(p, 0x9fec)))
    wrf(r, 0x88, fmax_sse(rdf(r, 0x88), sf(90.0f)));
  return true;
}

bool SetupDirectedNarrow(uint8_t* p, uint8_t* r, uint16_t type, const Vec3& direction, bool extraAngle) {
  if (IsZero(direction.x) && IsZero(direction.y) && IsZero(direction.z)) return false;
  CopyDirection(r, reinterpret_cast<const uint8_t*>(&direction));
  Fill(p, r, type, 0x100, Flags::Narrow, false, false);
  if (extraAngle) wrf(r, 0x88, fmax_sse(rdf(r, 0x88), sf(90.0f)));
  return true;
}

bool SetupTowardTarget(uint8_t* p, uint8_t* r, uint16_t type, uint8_t handleSlot, Engine& e) {
  const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(p, 0x9fa0 + size_t(handleSlot) * 4));
  if (!actor) return false;
  const Vec3 position = e.ActorPosition(actor);
  const sf zero(0.0f), one(1.0f);
  sf dx = sf(position.x) - rdf(p, off::kHeroPosition), dz = sf(position.z) - rdf(p, off::kHeroPosition + 8),
     dy = sf(position.y) - rdf(p, off::kHeroPosition + 4);
  const sf m = fmax_sse(fmax_sse(Abs(dz), Abs(dy)), Abs(dx));
  if (m > zero) {
    const sf s = one / m;
    const sf ny = s * dy, nz = s * dz, nx = s * dx;
    const sf k = one / sqrt_ss((ny * ny + nx * nx) + nz * nz);
    dx = k * nx;
    dy = k * ny;
    dz = k * nz;
  }
  wrf(r, 0x50, dx);
  wrf(r, 0x54, dy);
  wrf(r, 0x58, dz);
  Fill(p, r, type, 5, Flags::Target, false, false);
  wr<uint32_t>(r, 0xc, 0xffffffffu);
  wr<uint32_t>(r, 8, e.ActorHandle(actor));
  return true;
}
}  // namespace msm2::rt
