// HeroTraversalTracker frame update 0xf2f120 with 0xf359b0 (momentum), 0xf37100 (swing setup by momentum),
// 0xf35640 (updraft zone) and the list walks 0xf2f440 / 0xf2f5f0.
#include <cstring>

#include "msm2/math.h"
#include "msm2/tracker_update.h"

namespace msm2::tracker {

namespace {

constexpr float kEps = FloatFromBits(0x38d1b717);  // 1e-4

float G(const uint8_t* p, uint32_t off) {
  float v;
  std::memcpy(&v, p + off, 4);
  return v;
}
void S(uint8_t* p, uint32_t off, float v) { std::memcpy(p + off, &v, 4); }
uint32_t U(const uint8_t* p, uint32_t off) {
  uint32_t v;
  std::memcpy(&v, p + off, 4);
  return v;
}
float Lerp(const uint8_t* lo, const uint8_t* hi, uint32_t off, float t) {
  return (G(hi, off) - G(lo, off)) * t + G(lo, off);
}

// 0xf2fe00 (off 8: MaxMomentumBaseStart +0xc00 .. BaseFinal +0xc08) and 0xf30000 (off 0xc: FullStart +0xc04 ..
// FullFinal +0xc0c).
float BonusCap(UpdateHost& h, const uint8_t* cfg, uint32_t off) {
  const float lo = G(cfg, 0xbf8 + off), hi = G(cfg, 0xc00 + off);
  return Sat(h.BonusSum(off)) * (hi - lo) + lo;
}

// 0xf2f440: the HeroMomentumDecayData list for the hero's state.
const uint8_t* DecayList(const uint8_t* trk, const UpdateIn& in, uint32_t* n) {
  const uint8_t* cfg = in.momentum.config;
  int i;
  if (trk[0x76f] & 0x20) i = 0;
  else if (trk[0x770] & 2) i = 2;
  else i = Len(in.moverVelNoPlatform) >= FloatFromBits(0x3c23d70a) ? 1 : 3;
  *n = U(cfg, 0xc20 + 0x10 * i);
  return in.momentum.decay[i];
}

// 0xf359b0's walk of a decay list at momentum m (field off of the bracketing items).
float DecayValue(const uint8_t* items, uint32_t n, float m, uint32_t off) {
  if (n == 0) return 1.0f;
  const uint8_t *lo = items, *hi = items;
  float t = 1.0f;
  for (uint32_t i = 1; i < n; i++) {
    const uint8_t* it = items + i * 0x18;
    if (G(it, 8) > m) {
      lo = hi;
      hi = it;
      t = Ramp(m, G(lo, 8), G(hi, 8));
      break;
    }
    lo = hi = it;
  }
  return Lerp(lo, hi, off, t);
}


// Fields of a SwingSetupConfig block that the reflected copies (0x1f92760, 0x1f924c0, 0x1f92bc0 with 0x1f92d20)
// and the blends (0xf2e810, 0xf2e430 with 0xf2dcc0, 0xf2ec10, 0xf2e340) touch: [first, last] dword offsets.
struct Range {
  uint32_t first, last;
};
struct Block {
  uint32_t trk, setup;
  Range ranges[9];
};
constexpr Block kSearch{0x418, 0x30, {{0x8, 0x58}}};
constexpr Block kMotion{0x478, 0x90, {{0x10, 0x2c}, {0x38, 0x6c}, {0x78, 0xcc}, {0xd8, 0xfc}}};
constexpr Block kRelease{0x578, 0x1e0, {{0x10, 0x28}, {0x40, 0x60}, {0x70, 0x90}, {0xa0, 0xc0}, {0xd0, 0xf0},
                                        {0x108, 0x120}, {0x130, 0x148}, {0x158, 0x170}, {0x178, 0x178}}};
constexpr uint32_t kAnimTrk = 0x6f8, kAnimSetup = 0x360;  // SwingAnimParameters: one byte at +8

void CopyBlock(uint8_t* trk, const uint8_t* setup, const Block& b) {
  for (const Range& r : b.ranges)
    if (r.first) std::memcpy(trk + b.trk + r.first, setup + b.setup + r.first, r.last + 4 - r.first);
}
void BlendBlock(uint8_t* trk, const uint8_t* lo, const uint8_t* hi, const Block& b, float t) {
  for (const Range& r : b.ranges)
    for (uint32_t off = r.first; r.first && off <= r.last; off += 4)
      S(trk, b.trk + off, Lerp(lo + b.setup, hi + b.setup, off, t));
}

// 0xf2f5f0(DragParams, out, m): DragBase, then each DragMomentum item up to m, the last one blended.
void Drag(const SwingSetup& s, uint8_t* out, float m) {
  std::memcpy(out + 8, s.bytes + 0x198 + 8, 0x24);
  float prev = G(s.bytes, 0x1a0);
  const uint32_t n = U(s.bytes, 0x1d0);
  for (uint32_t i = 0; i < n; i++) {
    const uint8_t* it = s.drag + i * 0x30;
    const float x = G(it, 8);
    if (!(m > x)) {
      const float t = Ramp(m, prev, x);
      for (uint32_t off = 0xc; off <= 0x28; off += 4) S(out, off, Lerp(out, it, off, t));
      return;
    }
    std::memcpy(out + 8, it + 8, 0x24);
    prev = x;
  }
}

void UseSetup(uint8_t* trk, const SwingSetup& s) {
  CopyBlock(trk, s.bytes, kSearch);
  CopyBlock(trk, s.bytes, kMotion);
  CopyBlock(trk, s.bytes, kRelease);
  trk[kAnimTrk + 8] = s.bytes[kAnimSetup + 8];
  Drag(s, trk + 0x708, fmax_sse(G(trk, 0x338), G(trk, 0x334)));
}

// 0xf37100(trk): the swing setup in the tracker, blended from low to high by min(momentum, 1). The speed
// momentum +0x738 grows with the horizontal speed from 8 to 30 m/s.
void Setup(uint8_t* trk, const UpdateIn& in) {
  if (in.trackerSetup.bytes && !in.dataOverride) return UseSetup(trk, in.trackerSetup);
  const bool nearGround = !(in.moverHeight >= 8.0f);
  if (in.tmFixedSetup) return UseSetup(trk, in.fixed);
  float speedMomentum = in.mover716 ? G(trk, 0x738) : 0.0f;
  S(trk, 0x738, speedMomentum);
  if (!in.tmNoSpeedMomentum) {
    const float r = Sat((float(LenXZ_MaxXZ(in.moverVel.x, in.moverVel.z)) - 8.0f) * FloatFromBits(0x3d3a2e8c));
    speedMomentum = fmax_sse(r, G(trk, 0x738));
    S(trk, 0x738, speedMomentum);
  }
  const float m = fmax_sse(speedMomentum, G(trk, 0x338));
  S(trk, 0x338, m);
  const float mm = fmax_sse(m, G(trk, 0x334));
  const float t = fmin_sse(mm, 1.0f);
  const uint8_t *lo = in.low.bytes, *hi = in.high.bytes;
  BlendBlock(trk, lo, hi, kSearch, t);
  BlendBlock(trk, lo, hi, kMotion, t);
  BlendBlock(trk, lo, hi, kRelease, t);
  trk[kAnimTrk + 8] = (t > 0.5f ? hi : lo)[kAnimSetup + 8];
  uint8_t a[0x30], b[0x30];
  Drag(in.low, a, mm);
  Drag(in.high, b, mm);
  for (uint32_t off = 0xc; off <= 0x28; off += 4) S(trk, 0x708 + off, Lerp(a, b, off, t));
  if (nearGround) {
    CopyBlock(trk, in.fixed.bytes, kRelease);
    trk[kAnimTrk + 8] = in.fixed.bytes[kAnimSetup + 8];
  }
}

// 0xf35640(trk): +0x771 bit 1 inside a WingsuitUpdraftVolume (id +0x768), bit 4 with bit 3 or bits 2 and 4.
void Updraft(uint8_t* trk, UpdateHost& h, const UpdateIn& in) {
  uint32_t id;
  const bool inside = h.UpdraftVolume(&id);
  uint8_t& f = trk[0x771];
  if (inside) {
    std::memcpy(trk + 0x768, &id, 4);
    if (!(f & 2)) h.Event(0x61133628);
  } else if (f & 2) {
    h.Event(0xfdf7e177);
  }
  f = uint8_t(inside << 1) | (f & 0xfd);
  if (f & 0x10) f = (f & 0xef) | (in.tmAe0 && inside ? 0x10 : 0);
  bool on;
  if (!(f & 8) && (f & 0x14) != 0x14) {
    on = false;
    if (f & 4) h.Event(0xa0728624);
  } else {
    on = true;
    if (!(f & 4)) h.Event(0x59a4e7e5);
  }
  f = (f & 0xfb) | uint8_t(on << 2);
}

FallSpeed LoadFall(const uint8_t* trk) {
  FallSpeed f;
  f.gravityOverride = G(trk, 0x148);
  f.terminalOverride = G(trk, 0x14c);
  f.slowRate = G(trk, 0x150);
  f.terminal = G(trk, 0x154);
  f.gravity = G(trk, 0x158);
  f.gravityOverride2 = G(trk, 0x1a0);
  f.terminalOverride2 = G(trk, 0x1a8);
  f.slowRate2 = G(trk, 0x1ac);
  f.flags = trk[0x76d];
  return f;
}

}  // namespace

// 0xf359b0(trk, dt): momentum +0x338 (capped, decayed after the delay +0x33c), fall momentum +0x334 and the
// HeroMomentumStage +0x370 at max(+0x338, +0x334).
void MomentumUpdate(uint8_t* trk, UpdateHost& h, const UpdateIn& in) {
  const uint8_t* cfg = in.momentum.config;
  const float capC = BonusCap(h, cfg, 0xc);
  const float cap8 = BonusCap(h, cfg, 8);
  const float fallCap = BonusCap(h, cfg, 0xc) / G(cfg, 0xc0c) * G(cfg, 0xc10);
  const float diveCap = BonusCap(h, cfg, 0xc) / G(cfg, 0xc0c) * G(cfg, 0xc14);
  const float limit = G(trk, 0x1b4) == FloatFromBits(0x7149f2ca) ? capC : G(trk, 0x1b4);

  uint32_t n;
  const uint8_t* decay = DecayList(trk, in, &n);
  const float delayScale = DecayValue(decay, n, G(trk, 0x338), 0x10);
  const float cap = fmin_sse(fmax_sse(limit, 0.0f), capC);
  const float floor = fmin_sse(G(trk, 0x1b8), cap);
  const float m = fmax_sse(fmin_sse(G(trk, 0x338), cap), floor);
  S(trk, 0x338, m);
  const float delay = fmax_sse(G(trk, 0x33c) - delayScale * in.dt, 0.0f);
  S(trk, 0x33c, delay);
  const bool hold = (trk[0x76e] & 0x10) && !(m > cap8);
  if (!(delay >= kEps) && !hold) {
    decay = DecayList(trk, in, &n);
    S(trk, 0x338, fmax_sse(m - DecayValue(decay, n, m, 0xc) * in.dt, floor));
  }

  const float t = Ramp(fabs_bits(fmin_sse(in.tm7a8.y, 0.0f)), G(cfg, 0xf98), G(cfg, 0xf9c));
  float fall = crt_powf(t, G(cfg, 0xfa0)) * (int8_t(trk[0x770]) < 0 ? diveCap : fallCap);
  if (trk[0x76e] & 0x10) fall = fmax_sse(G(trk, 0x334), fall);
  S(trk, 0x334, fall);

  uint8_t base[0x28] = {};  // HeroMomentumStage defaults (0x1f97500)
  for (uint32_t off = 0x14; off <= 0x20; off += 4) S(base, off, 1.0f);
  const float mm = fmax_sse(G(trk, 0x338), G(trk, 0x334));
  const uint8_t *lo = base, *hi = base;
  float s = 0.0f;
  const uint32_t stages = U(cfg, 0xc60);
  for (uint32_t i = 0; i < stages; i++) {
    const uint8_t* it = in.momentum.stages + i * 0x28;
    if (G(it, 8) > mm) {
      lo = hi;
      hi = it;
      s = Ramp(mm, G(lo, 8), G(hi, 8));
      break;
    }
    lo = hi = it;
    s = 1.0f;
  }
  S(trk, 0x378, mm);
  for (uint32_t off = 0xc; off <= 0x20; off += 4) S(trk, 0x370 + off, Lerp(lo, hi, off, s));
}

void Update(uint8_t* trk, UpdateHost& h, const UpdateIn& in) {
  const float dt = in.dt;
  MomentumUpdate(trk, h, in);
  const float aero = fmax_sse(G(trk, 0x39c) - dt, 0.0f);
  S(trk, 0x39c, aero);
  if (!(aero >= kEps)) S(trk, 0x398, MoveTowards(G(trk, 0x398), 0.0f, G(in.momentum.config, 0x102c), dt));
  Setup(trk, in);
  FallSpeed fall = LoadFall(trk);
  FallSpeedUpdate(fall, in.fall, in.moverVel.y, dt);
  S(trk, 0x154, fall.terminal);
  S(trk, 0x158, fall.gravity);
  trk[0x76d] = fall.flags;
  Updraft(trk, h, in);

  const float t320 = fmax_sse(G(trk, 0x320) - dt, 0.0f);
  S(trk, 0x320, t320);
  if (!(t320 >= kEps)) S(trk, 0x31c, fmax_sse(G(trk, 0x31c) - dt * G(trk, 0x324), 0.0f));
  const float t310 = fmax_sse(G(trk, 0x310) - dt, 0.0f);
  const float t314 = fmax_sse(G(trk, 0x314) - dt, 0.0f);
  S(trk, 0x318, fmax_sse(G(trk, 0x318) - dt, 0.0f));
  S(trk, 0x310, t310);
  S(trk, 0x314, t314);
  if (t310 >= kEps || !(t314 > kEps)) return;
  sf dx = in.tm740.x, dy = 0.0f, dz = in.tm740.z;
  const sf m = fmax_sse(fmax_sse(sf(0.0f), fabs_bits(dz)), fabs_bits(dx));
  if (m > sf(0.0f)) {
    const sf k = sf(1.0f) / m;
    const sf ys = k * dy, zs = k * dz, xs = k * dx;
    const sf inv = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
    dx = inv * xs;
    dy = inv * ys;
    dz = inv * zs;
  }
  if (!(in.tm7d4 >= FloatFromBits(0x3c23d70a)) ||
      (dy * in.tm760.y + dx * in.tm760.x) + dz * in.tm760.z > FloatFromBits(0xbf333333))
    S(trk, 0x314, 0.0f);
  if (!h.Feature5a() && !in.tm802b5) S(trk, 0x314, 0.0f);
}

void SetMomentum(Tracker& t, TrackerHost& h, const MomentumConfig& c, float a, float b, float cc, float d) {
  uint8_t* p = reinterpret_cast<uint8_t*>(&t);
  if (!(kEps > G(p, 0x348)) && a >= 0.0f) return;
  FallMomentum(t, h, c, a, b, cc);
  S(p, 0x348, d);
}

}  // namespace msm2::tracker
