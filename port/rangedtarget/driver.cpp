// The per-type pick driver 0x10da470 (docs/re/ranged-target.md "Pick machinery"): picks one pick type's target over the query list with the type's
// persistent 0xe0-byte pick record (processor +0xd898 + 0xe0 type) and 12-byte result (+0xe3f8 + 0xc type), keeping the new pick or the previous one.
#include <cstdio>

#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
bool Same(sf x, sf y) { return !(x < y || x > y); }  // vucomiss / jne not taken: equal or unordered
bool NonZero(const uint8_t* v) {                      // some component is ordered-unequal to zero
  for (size_t k = 0; k < 12; k += 4) {
    const sf x = rdf(v, k);
    if (x < sf(0.0f) || x > sf(0.0f)) return true;
  }
  return false;
}
constexpr size_t kRecord = 0xe0, kResult = 12;
sf C(uint32_t bits) { return FloatFromBits(bits); }
}  // namespace

void NotPorted(const char* what) {
  std::fprintf(stderr, "ranged target: %s is not ported\n", what);
  std::abort();
}

void PickType(uint8_t* p, uint16_t type, uint8_t a, uint8_t b, uint8_t mode, Engine& e) {
  const sf zero(0.0f);
  const uint32_t bit = 1u << (type & 31);
  if (!(bit & rd<uint16_t>(p, 0xa194))) return;
  const PickGlobals& g = e.Globals();
  int32_t modeA = rd<int32_t>(p, 0xd7f8 + size_t(type) * 4);
  if (p[0x9fd8] & 0xc) modeA = 3;
  if (g.overrideType == type && g.overrideModeA != 0) modeA = g.overrideModeA;
  int32_t modeB = rd<int32_t>(p, 0xd82c + size_t(type) * 4);
  if (g.overrideType == type && g.overrideModeB != 0) modeB = g.overrideModeB;
  uint8_t notB = uint8_t(b ^ 1);  // sil
  const sf stick = (p[0x9fe0] == 0 && (rd<uint32_t>(p, 0xa064) & bit)) ? zero : rdf(p, 0x9fec);  // xmm7
  if (notB && modeA == 3 && Same(stick, zero)) notB = 0;

  uint8_t* persistent = p + 0xd898 + size_t(type) * kRecord;
  uint8_t* slot = p + 0xe3f8 + size_t(type) * kResult;
  alignas(16) uint8_t recA[kRecord], resA[kResult], recB[kRecord], resB[kResult];
  std::memcpy(recA, persistent, kRecord);
  std::memcpy(resA, slot, kResult);
  auto pickA = [&](bool ok) {
    if (!ok) return false;
    recA[0xd8] = uint8_t((recA[0xd8] & 0xfe) | a);
    BestPick(p, recA, resA, e);
    return true;
  };
  uint8_t keep = uint8_t(notB ^ 1);  // r14b
  if (notB != 0) {
    bool any = false;  // a narrow pick ran (the stack byte)
    if (stick > C(0x38d1b717) && (p[0xa068] & 2) && NonZero(p + 0xa028)) any = pickA(SetupDirectedNarrow(p, recA, type, rd<Vec3>(p, 0xa028), false));
    if (rd<uint32_t>(resA, 0) == 0 && (p[0xa068] & 1) && NonZero(p + 0xa04c)) any = pickA(SetupDirectedNarrow(p, recA, type, rd<Vec3>(p, 0xa04c), false)) || any;
    if (rd<uint32_t>(resA, 0) == 0) {
      bool go = true;
      if (!any || Same(stick, zero)) {
        const Vec3 along = rd<Vec3>(p, 0xa040);
        go = PickBySetup(p, type, uint32_t(modeA), &along, recA, a, resA, e) != 0;
      }
      if (go && rd<uint32_t>(resA, 0) == 0 && stick > zero) {
        const Vec3 along = rd<Vec3>(p, 0xa058);
        PickBySetup(p, type, uint32_t(modeB), &along, recA, a, resA, e);
      }
    }
  }
  // L7b2 / L850: the second record, from the first (and the second result from the stored one)
  if (notB != 0 && rd<uint32_t>(resA, 0) == 0 && modeB == 3) keep = 1;
  std::memcpy(recB, recA, kRecord);
  std::memcpy(resB, slot, kResult);
  if (keep) {
    bool ran = false;
    if (mode == 2) {
      NotPorted("the aim-mode pick setup 0x10e1bd0");
    } else if (mode == 1) {
      SetupAimView(p, recB, type, g.viewCone);
      ran = true;
    }
    if (ran) {
      recB[0xd8] = uint8_t((recB[0xd8] & 0xfe) | a);
      BestPick(p, recB, resB, e);
    }
  }

  const uint32_t handleB = rd<uint32_t>(resB, 0);  // r12d
  if (notB == 0) {
    // the latched stick pick: tried when the second pick found nothing; with it `notB` becomes 1. Without it (and `keep` is 1 here: it is notB ^ 1)
    // the second record is stored (the original's branch to 0x10daa7f).
    if (!(handleB == 0 && rd<int32_t>(p, 0xd860 + size_t(type) * 4) == 1 && SetupLatchedStick(p, recA, type, false))) {
      std::memcpy(persistent, recB, kRecord);
      std::memcpy(slot, resB, kResult);
      return;
    }
    recA[0xd8] = uint8_t((recA[0xd8] & 0xfe) | a);
    notB = 1;
    BestPick(p, recA, resA, e);
  }
  // 0x10da9a4: with `notB` set the first record is kept (stored) unless `keep` is set and it found nothing while the second did (the original's
  // 0x10da9a9 table collapses to that when sil is nonzero).
  const bool storeA = !(keep && rd<uint32_t>(resA, 0) == 0 && handleB != 0);
  std::memcpy(persistent, storeA ? recA : recB, kRecord);
  std::memcpy(slot, storeA ? resA : resB, kResult);
}

}  // namespace msm2::rt
