// The Hero rope overrides of the web-line update: the swing line's hand curve (vf+0x88 0x10e9af0), the width, noise
// and three strands (vf+0x90 0x10ea3f0) and their noise 0x10eb920. Every product and sum is in the original's
// instruction order.
#include <cstdlib>

#include "msm2/webline.h"

namespace msm2::webline {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

const sf kZero = 0.0f, kOne = 1.0f, kHalf = 0.5f;
const sf kEps = F(0x38d1b717);  // 1e-4
const sf kTiny = F(0x26901d7d);  // 1e-15
const sf kMilli = F(0x3a83126f);  // 0.001
const sf kPi = F(0x40490fdb);
const sf kTwoPi = F(0x40c90fdb);
const sf kHalfPi = F(0x3fc90fdb);

float Floor(float x) {
  return simd::cvtss_f32(simd::round_ss<simd::kRoundFloor>(simd::setzero_ps(), simd::set_ss(x)));
}

// 0x10eb920(out, p, a, b, t, period, freq, amp): p moved along a and b by a triangle wave of period `period` times
// the sine and cosine of t*freq.
Vec3 Noise(const Vec3& p, const Vec3& a, const Vec3& b, sf t, sf period, sf freq, sf amp) {
  const sf x = t / period;
  const sf f = x - Floor(float(x));
  const sf q = F(0x3e800000), tq = F(0x3f400000);  // 0.25, 0.75
  sf A;
  if (!(f >= q)) A = Sat(f * 4.0f) * amp;
  else if (!(f >= tq)) A = amp - ((amp + amp) * Sat(((f - q) + f) - q));
  else A = (Sat((f - tq) * 4.0f) - kOne) * amp;
  const sf ph = (t * freq) * kTwoPi;
  const sf s = Sin(float(ph));
  const sf c = Sin(float(ph - kHalfPi));
  return {float((((s * a.x) * A) + p.x) + ((c * b.x) * A)), float((((s * a.y) * A) + p.y) + ((c * b.y) * A)),
          float((((s * a.z) * A) + p.z) + ((c * b.z) * A))};
}

}  // namespace

void HandCurve(RopeManager& m, Rope& r, float dt_, int* first, RopeCalls& c) {
  if ((r.flags & 2) || *first < 2 || r.kind != 2) return;
  const sf dt = dt_;
  const int n = r.cfg != 0 && c.Config(r.cfg).f180 ? 8 : 0;
  HeroRope& rec = c.Record(m, r.index);
  const Vec3 S = Slot(m, m.web_start, r.slot, c);
  const Vec3 G = Slot(m, m.gun_attach, r.slot, c);
  const Vec3 W = Slot(m, m.web_attach, r.slot, c);
  if (uint32_t(r.slot) > 10) std::abort();  // the original reads past slot_vel
  const Vec3 vel = m.slot_vel[r.slot];
  const sf g = fmin_sse(dt * rec.grab_rate + rec.grab, kOne);
  rec.grab = float(g);
  const sf g6 = fmax_sse(g, kMilli);
  int added = 0;
  if (rec.slot2 != -1) {
    const Vec3 w2 = Slot(m, m.web_attach, rec.slot2, c);
    const Vec3 g2 = Slot(m, m.gun_attach, rec.slot2, c);
    r.pts[n] = w2;
    r.pts[n + 1] = g2;
    added = 2;
  }
  const sf grab = rec.grab;
  r.pts[n + added] = {float((sf(W.x) - S.x) * grab + S.x), float((sf(W.y) - S.y) * grab + S.y),
                      float((sf(W.z) - S.z) * grab + S.z)};
  r.pts[n + added + 1] = {float((sf(G.x) - S.x) * g6 + S.x), float((sf(G.y) - S.y) * g6 + S.y),
                          float((sf(G.z) - S.z) * g6 + S.z)};
  *first = n + added + 2;

  const sf L = Len(vel);
  const sf t1 = Ramp(r.age, F(0x3d4ccccd), F(0x3e4ccccd));  // 0.05, 0.2
  const sf a44 = ((sf(Ramp(float(L), 8.0f, 30.0f)) * F(0x3e4ccccc)) + 0.25f) * t1;
  const sf a6c = (((kOne - Ramp(float(L), 4.0f, 14.0f)) * F(0x3d23d70a)) + F(0x3ca3d70a)) * t1;  // 0.04, 0.02
  const sf a64 = sf(Ramp(float(L), 3.0f, 24.0f)) * t1;
  const Vec3 P = r.pts[n];
  if (n != 0) {
    const sf fn = float(n);
    const sf a70 = a44 / fn;
    const sf inv = kOne / fn;
    sf qx = P.x, qy = P.y, qz = P.z;
    for (int j = n - 1; j >= 0; j--) {
      const sf u = kOne - sf(float(j)) * inv;
      const sf w = (sqrt_ss(u) * a6c) * (u * u);
      const sf ox0 = -(w * vel.x);
      const sf oy0 = (-(u * a44)) - w * vel.y;
      const sf oz0 = -(sf(vel.z) * w);
      sf X = sf(P.x) + ox0, Y = sf(P.y) + oy0, Z = oz0 + P.z;
      Vec3 o{float(ox0), float(oy0), float(oz0)};
      const sf ex = X - qx, ey = Y - qy, ez = Z - qz;
      if (sf(Len({float(ex), float(ey), float(ez)})) > a70) {
        const sf q = (ey * ey + ex * ex) + ez * ez;
        const sf k = a70 / sqrt_ss(q);
        const bool tiny = q < kTiny;
        X = (tiny ? a70 : ex * k) + qx;
        Y = (tiny ? kZero : ey * k) + qy;
        Z = (tiny ? kZero : ez * k) + qz;
        o = {float(X - P.x), float(Y - P.y), float(Z - P.z)};
      }
      r.hand[j] = MoveTowardsV(r.hand[j], o, F(0x3ea8f5c3), dt_);  // 0.33
      r.pts[j] = {float(X), float(Y), float(Z)};
      qx = X, qy = Y, qz = Z;
    }
  }

  sf dx = sf(P.x) - r.pts[0].x, dy = sf(P.y) - r.pts[0].y, dz = sf(P.z) - r.pts[0].z;
  if (!(sf(fabs_bits(dx)) > kEps) && !(sf(fabs_bits(dy)) > kEps) && !(sf(fabs_bits(dz)) > kEps)) return;
  const sf mx = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  if (mx > kZero) {
    const sf s = kOne / mx;
    const sf ys = s * dy, zs = s * dz, xs = s * dx;
    const sf k = kOne / sqrt_ss((ys * ys + xs * xs) + zs * zs);
    dx = k * xs, dy = k * ys, dz = k * zs;
  }
  const Mat3 B = BasisFromDir({float(dx), float(dy), float(dz)}, {0, 1, 0});
  const Vec3 U = B.r[1], Sd = B.r[0];
  if (n == 0) return;
  const sf inv = kOne / sf(float(n));
  for (int i = 0; i < n; i++) {
    const sf t = F(0x4116cbe4) * r.age;  // 3 pi
    const sf u = kOne - sf(float(i)) * inv;
    const sf a = ((u * a44) * kPi) + t * a64;
    const sf s1 = Sin(float(a));
    const sf x8 = (s1 * F(0x3d4ccccd)) * a64;
    const sf s2 = Sin(float(a + F(0x3f490fdb)));  // pi/4
    const sf w = Sat(u * 4.0f);
    const sf k2 = F(0x3ca3d70a);  // 0.02
    Vec3& p = r.pts[i];
    p.x = float(((((s2 * Sd.x) * k2) * a64) + (x8 * U.x)) * w + p.x);
    p.y = float(((((s2 * Sd.y) * k2) * a64) + (x8 * U.y)) * w + p.y);
    p.z = float(((((s2 * Sd.z) * k2) * a64) + (x8 * U.z)) * w + p.z);
  }
}

void Strands(RopeManager& m, Rope& r, int first, const Vec3& up, const Vec3& side, RopeCalls& c) {
  const RopeConfig& cfg = c.Config(r.cfg);
  if (c.StrandWidth()) {
    const sf w = cfg.width;
    const sf h = kHalf * w;
    r.width = float((w - h) * r.amp + h);
  }
  HeroRope& rec = c.Record(m, r.index);
  if (!rec.strands_on) return;
  r.width = float(sf(cfg.strand_width) * r.width);

  Vec3 prev = r.pts[first];
  sf acc = kZero;
  for (int i = first + 1; i < r.count; i++) {
    const Vec3 p = r.pts[i];
    acc = acc + Len({float(sf(prev.x) - p.x), float(sf(prev.y) - p.y), float(sf(prev.z) - p.z)});
    prev = p;
    r.pts[i] = Noise(p, up, side, acc, 6.0f, 3.0f, F(0x3c03126f));  // 0.008
  }

  const sf shape = Sat(sf(cfg.shape)) + kOne;
  const sf w0 = Sat((sf(cfg.window[0]) - -1.0f) * kHalf);
  const sf w1 = Sat((sf(cfg.window[1]) - -1.0f) * kHalf);
  const sf w2 = Sat((sf(cfg.window[2]) - -1.0f) * kHalf);
  const sf w3 = kOne - Sat((sf(cfg.window[3]) - -1.0f) * kHalf);
  const sf age = r.age;
  sf g;
  if (!(age >= sf(cfg.amp_rise))) {
    sf t;
    if (sf(fabs_bits(cfg.amp_rise)) > kEps) t = Sat(age / cfg.amp_rise);
    else if (!(age >= kZero)) t = kZero;
    else t = kZero < age ? kOne : kHalf;
    g = (kOne - cfg.amp_start) * t + cfg.amp_start;
  } else {
    const sf a = sf(cfg.amp_rise2) * cfg.strand_c0;
    const sf den = sf(cfg.amp_end) * cfg.strand_c4 - a;
    sf t;
    if (sf(fabs_bits(den)) > kEps) t = Sat((age - a) / den);
    else if (!(age >= a)) t = kZero;
    else t = a < age ? kOne : kHalf;
    g = kOne - t;
  }

  const int count = r.count;
  for (int k = 0; k < 3; k++) {
    rec.strand_count[k] = count - first + 1;
    rec.strand[k][0] = r.pts[first - 1];
    rec.strand[k][count - first] = r.pts[count - 1];
  }
  const Vec3 A = r.pts[first - 1], Z = r.pts[count - 1];
  const sf L = LenVS({float(sf(A.x) - Z.x), float(sf(A.y) - Z.y), float(sf(A.z) - Z.z)});
  if (uint32_t(first) >= uint32_t(count - 1)) return;

  const float f[3] = {0.5f, F(0x3f0ccccd), F(0x3ee66666)};  // 0.5, 0.55, 0.45
  const float freq[3] = {F(0x4141eb85), F(0x4180e148), 30.0f};  // 12.12, 16.11, 30
  const float amps[3] = {F(0x3cfdf3b6), F(0x3cc49ba6), F(0x3ced9168)};  // 0.031, 0.024, 0.029
  const sf inv = kOne / sf(float(count - first));
  for (uint32_t i = first; i < uint32_t(count - 1); i++) {
    const int j = int(i) - first + 1;
    const sf pw = crt_powf(float(sf(float(j)) * inv), float(shape));
    const sf pl = pw * L;
    const sf win = Window(float(pw), float(w0), float(w1), float(w2), float(w3));
    const sf amp = (sf(cfg.strand_to) - cfg.strand_from) * (win * g) + cfg.strand_from;
    for (int k = 0; k < 3; k++) {
      const sf fk = float(k);
      const sf a = ((pl * f[k]) * kTwoPi) + fk * F(0x40060a92);  // 2 pi / 3
      const sf s = Sin(float(a));
      const sf cs = Sin(float(a - kHalfPi));
      const Vec3 p = r.pts[i];
      sf x = ((s * up.x) * amp) + p.x;
      sf y = ((s * up.y) * amp) + p.y;
      sf z = ((s * up.z) * amp) + p.z;
      x = ((cs * side.x) * amp) + x;
      y = ((cs * side.y) * amp) + y;
      z = ((cs * side.z) * amp) + z;
      rec.strand[k][j] = Noise({float(x), float(y), float(z)}, up, side, fk * 117.0f + pl, kOne, freq[k],
                               sf(amps[k]) * cfg.strand_amp);
    }
  }
}

}  // namespace msm2::webline
