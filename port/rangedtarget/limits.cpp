// Stage 1b (0x10e80e0): the per-pick-type range limits and the short timers (docs/re/ranged-target.md). The limits +0xa0f8 .. +0xa15c (13 pairs) and +0xa160 ..
// +0xa190 come from the selection config (+0x10 .. +0x40 with +0x50 .. +0x80 and +0x90 .. +0xc0), or, with the debug switch byte +0xa1e0, from the processor's own
// copies (+0xa1a8 ..); the aim modes widen them; the timers at +0xfff8 .. +0x10008 count down by dt and set the bits of the word at +0xa194. Comparisons are the
// original's vcomiss branches: `jbe` / `jb` / `jae` take the unordered side.
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace {
using detail::C;

// A countdown: while the timer exceeds dt (or dt is negative / NaN) it keeps counting and the bit is set; otherwise it rests at zero with the bit clear.
bool Countdown(uint8_t* p, size_t at, sf dt) {
  const sf t = rdf(p, at);
  if (t > dt || !(dt >= sf(0.0f))) {
    wrf(p, at, t - dt);
    return true;
  }
  wrf(p, at, sf(0.0f));
  return false;
}
void SetBit(uint16_t* w, uint16_t bit, bool on) { *w = uint16_t(on ? (*w | bit) : (*w & ~bit)); }
}  // namespace

void LimitStage(uint8_t* p, float dtArg, Engine& e) {
  const sf dt(dtArg), zero(0.0f);
  const uint8_t* sel = rd<const uint8_t*>(p, off::kSelection);
  const uint64_t aim = rd<uint64_t>(rd<const uint8_t*>(p, 0x48), 0x128);
  const bool debug = p[0xa1e0] != 0;
  // 13 consecutive floats: the stick-pick limits of the types (the processor's copies in debug mode, the config's otherwise)
  const uint8_t* v = debug ? p + 0xa1a8 : sel + 0x10;
  const auto V = [&](int k) { return rdf(v, 4 * size_t(k)); };

  wr<uint32_t>(p, 0xa0f4, 0);
  wr<uint32_t>(p, 0xa198, 0x762583);
  // a0f8 + 8 i = the first limit; a0fc + 8 i = the config's +0x50 (the larger of the two when debugging)
  const sf x4 = V(0), b5 = rdf(sel, 0x50), blend5 = debug ? fmax_sse(b5, x4) : b5;
  for (int i = 0; i < 13; ++i) {
    wrf(p, 0xa0f8 + 8 * size_t(i), x4);
    wrf(p, 0xa0fc + 8 * size_t(i), blend5);
  }
  if (!(zero >= V(0))) wrf(p, 0xa0f8, x4);
  const struct {
    int k;
    size_t at;
  } over[] = {{1, 0xa100}, {2, 0xa110}, {3, 0xa118}, {4, 0xa120}, {5, 0xa128}, {7, 0xa130}, {8, 0xa148}, {9, 0xa150}, {10, 0xa158}, {11, 0xa138}, {12, 0xa140}};
  for (const auto& o : over)
    if (V(o.k) > zero) wrf(p, o.at, V(o.k));
  if (!(zero >= b5)) wrf(p, 0xa0fc, b5);
  const struct {
    size_t from, at;
  } cfg[] = {{0x54, 0xa104}, {0x58, 0xa114}, {0x5c, 0xa11c}, {0x60, 0xa124}, {0x64, 0xa12c}, {0x6c, 0xa134}, {0x74, 0xa154}, {0x78, 0xa15c}, {0x7c, 0xa13c}, {0x80, 0xa144}};
  for (const auto& o : cfg)
    if (rdf(sel, o.from) > zero) wrf(p, o.at, rdf(sel, o.from));
  const struct {
    size_t from, at;
  } floors[] = {{0x90, 0xa160}, {0x94, 0xa164}, {0x98, 0xa16c}, {0x9c, 0xa170}, {0xa0, 0xa174}, {0xa4, 0xa178}, {0xac, 0xa17c}, {0xb4, 0xa18c}, {0xb8, 0xa190}, {0xbc, 0xa180}, {0xc0, 0xa184}};
  for (const auto& o : floors) wrf(p, o.at, fmax_sse(rdf(sel, o.from), zero));

  uint16_t* word = reinterpret_cast<uint16_t*>(p + 0xa194);
  if (p[0x9fda] & 1) {  // an aim mode: the aim manager's mode (+0x68) picks the widened limits
    const bool latched = e.ComponentWord(aim, 0x68) == 2;
    wr<uint32_t>(p, 0xa0f4, uint32_t(latched) + 1);
    *word |= 1;
    wr<uint32_t>(p, 0xa198, latched ? 0x200022 : 0x17625e3);
    const sf b = rdf(sel, 0x68), x3 = V(6);
    wrf(p, 0xa0f8, x3);
    const sf blended = debug ? fmax_sse(b, x3) : b;
    for (int i = 0; i < 13; ++i) {
      if (i != 5) wrf(p, 0xa0fc + 8 * size_t(i), blended);  // all but a124
    }
    for (size_t at : {0xa100, 0xa110, 0xa118, 0xa128, 0xa130, 0xa138, 0xa140, 0xa148, 0xa150, 0xa158}) wrf(p, at, x3);
  } else {
    *word &= 0xfffe;
  }
  if (!debug || zero >= rdf(p, 0xa1d4)) wr<uint64_t>(p, 0xa138, rd<uint64_t>(p, 0xa100));
  wr<uint64_t>(p, 0xa108, rd<uint64_t>(p, 0xa100));
  // each pair's larger value moves up
  const struct {
    size_t a, b, to;
  } maxes[] = {{0xa0f8, 0xa0fc, 0xa0fc}, {0xa104, 0xa100, 0xa104}, {0xa108, 0xa10c, 0xa10c}, {0xa114, 0xa110, 0xa114}, {0xa118, 0xa11c, 0xa11c}, {0xa124, 0xa120, 0xa124},
               {0xa128, 0xa12c, 0xa12c}, {0xa134, 0xa130, 0xa134}, {0xa13c, 0xa138, 0xa13c}, {0xa140, 0xa144, 0xa144}, {0xa14c, 0xa148, 0xa14c}, {0xa150, 0xa154, 0xa154},
               {0xa158, 0xa15c, 0xa15c}};
  for (const auto& m : maxes) wrf(p, m.to, fmax_sse(rdf(p, m.a), rdf(p, m.b)));

  const uint32_t mode = (p[0x9fd8] >> 6) & 1;
  wr<uint32_t>(p, 0xd864, mode);
  wr<uint32_t>(p, 0xd890, mode);
  const uint8_t flags = p[0x9fd9];
  uint16_t r8 = *word;
  SetBit(&r8, 0x20, !(flags & 0x10));
  SetBit(&r8, 4, !(flags & 0x41));
  SetBit(&r8, 0x40, (flags & 0x80) != 0);
  SetBit(&r8, 0x80, Countdown(p, 0xfff8, dt));
  SetBit(&r8, 0x400, Countdown(p, 0x10000, dt));
  *word = r8;
  {  // a plain countdown with no bit
    const sf t = rdf(p, 0x10004);
    wrf(p, 0x10004, (t > dt || !(dt >= zero)) ? t - dt : zero);
  }
  const bool manager = e.GameManagerFlag();
  r8 = *word;
  SetBit(&r8, 0x800, !(zero >= rdf(p, 0x10004)) || (manager && e.Globals().holdGate > 0));
  SetBit(&r8, 0x1000, Countdown(p, 0x10008, dt));
  uint8_t last = p[0x1000c];
  if (last & 4) {
    r8 |= 0x100;
  } else {
    const sf t = rdf(p, 0xfffc);
    if (t > dt || !(dt >= zero)) {
      wrf(p, 0xfffc, t - dt);
      r8 |= 0x100;
    } else {
      wr<uint32_t>(p, 0xfffc, 0);
      r8 &= 0xfeff;
    }
  }
  *word = r8;
  const uint8_t macro = p[0x9fd8];
  const bool pressed = (macro & 0xc) && !(p[0x9fda] & 2);
  uint8_t bit3 = 0;
  if ((macro & 1) || pressed) {
    last |= 2;
    bit3 = 8;
  } else {
    last &= 0xfd;
    if (C(0x38d1b717) > rdf(p, 0x9fec)) bit3 = 8;
  }
  p[0x1000c] = uint8_t((last & 0xf7) | bit3);
}
}  // namespace msm2::rt
