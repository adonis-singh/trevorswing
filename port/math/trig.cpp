// Engine trigonometry (0x3126590..0x3127160): double-precision polynomials, rounded to float.
#include <cmath>

#include "msm2/math.h"
#include "sincosf_tables.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

namespace {
// Shared sine polynomial in quarter turns: P(y) ~ sin(pi/2*y), 0xa019a90..0xa019ab0.
const sd S1 = D(0x3ff921fb520817f7), S3 = D(0xbfe4abbc16acf9cd), S5 = D(0x3fb4668af65619a5),
         S7 = D(0xbf7324cc645b6d0e), S9 = D(0x3f23daf748a890af);
const sd INV2PI = D(0x3fc45f306dc9c883);

// Order used by Sin/Cos (0x3127090, 0x3126af0).
inline sd poly_a(sd y) {
  sd y2 = y * y;
  sd A = (y * S7) * y2 + y * S5;
  sd B = (y * S3) * y2 + y * S1;
  sd y4 = y2 * y2;
  sd r = A * y4 + B;
  return r + (y * S9) * (y4 * y4);
}
}  // namespace

float Cos(float x) {
  sd u = widen(x) * INV2PI;
  sd t = (u - floor_sd(u)) * 4.0;
  sd a = t - 3.0, b = sd(2.0) - t, c = sd(1.0) - t;
  sd y = sd(0.0) <= b ? c : a;
  return float(narrow(poly_a(y)));
}

float Sin(float x) {
  sd u = widen(x) * INV2PI - 0.25;
  sd t = (u - floor_sd(u)) * 4.0;
  sd a = t - 3.0, b = sd(2.0) - t, c = sd(1.0) - t;
  sd y = sd(0.0) <= b ? c : a;
  return float(narrow(poly_a(y)));
}

void SinCos(float* s, float* c, float x) {
  sd u = widen(x) * INV2PI;
  sd t = (u - floor_sd(u)) * 4.0;
  sd t3 = t - 3.0, t4 = t - 4.0, om = sd(1.0) - t, tw = sd(2.0) - t;
  sd ys0 = sd(0.0) <= om ? t : tw;
  sd ys = sd(0.0) <= t3 ? t4 : ys0;
  sd yc = sd(0.0) <= tw ? om : t3;

  sd yc2 = yc * yc;
  sd ys2 = ys * ys;
  sd ys4 = ys2 * ys2;
  sd A = (ys * S7) * ys2 + ys * S5;
  sd r = A * ys4;
  sd B = (ys * S3) * ys2 + ys * S1;
  r = r + B;
  sd yc4 = yc2 * yc2;
  *s = float(narrow(r + (ys * S9) * (ys4 * ys4)));

  sd Ac = (yc * S7) * yc2 + yc * S5;
  sd rc = Ac * yc4;
  sd Bc = (yc * S3) * yc2 + yc * S1;
  rc = rc + Bc;
  *c = float(narrow(rc + (yc4 * yc4) * (yc * S9)));
}

float Atan2(float y, float x) {
  const sd PI = D(0x400921fb54442d18), PI2 = D(0x3ff921fb54442d18);
  const sd A0 = D(0x3feffffe99da7961), A1 = D(0xbfd554c37c49b02b), A2 = D(0x3fc98814b6ba498f),
               A3 = D(0xbfc1cd8c5acdc925), A4 = D(0x3fb8aefbe8169fed), A5 = D(0xbfaca03878a529dc),
               A6 = D(0x3f9662ca3afc494a), A7 = D(0xbf709afce86ada61);
  sd yd = widen(y), xd = widen(x);
  sd ay = dabs_bits(yd), ax = dabs_bits(xd);
  sd diff = ax - ay;
  sd xs = ay <= -0.0 ? sd(1.0) : xd;
  bool xbig = sd(0.0) <= diff;
  sd num = xbig ? yd : xs;
  sd den = xbig ? xs : yd;
  sd r = num / den;
  bool ypos = 0.0f <= y;
  sd pi_s = ypos ? PI : -PI;
  sd pi2_s = ypos ? PI2 : -PI2;
  sd r2 = r * r;
  sd off = 0.0f <= x ? sd(0.0) : pi_s;
  sd A = (r * A7) * r2 + r * A6;
  sd B = (r * A5) * r2 + r * A4;
  sd r4 = r2 * r2;
  sd C = A * r4 + B;
  sd Cr = C * (r4 * r4);
  sd Dd = (r * A3) * r2 + r * A2;
  sd E = (r * A1) * r2 + r * A0;
  sd Fv = Dd * r4 + E;
  sd sgn = xbig ? 1.0 : -1.0;
  sd p = (Cr + Fv) * sgn;
  return float(narrow(p + (xbig ? off : pi2_s)));
}

float Acos(float x) {
  const sd C0 = D(0x3ff921fb4e6a7138), C1 = D(0xbfcb77f93950ff58), C2 = D(0x3fb6c753b0ea08c1),
           C3 = D(0xbfa9b0724ab68cb8), C4 = D(0x3f9fa21f0a6d7d6d), C5 = D(0xbf917f8cb268630f),
           C6 = D(0x3f7b5218ad7437a2), C7 = D(0xbf54af457f1a7a45);
  const sd PI = D(0x400921fb54442d18);
  sd t = widen(fabs_bits(sf(x)));
  sd om = sd(1.0) - t;
  sd hh = om * 0.5;
  sd tm1 = t - 1.0;
  sd t2 = t * t;
  sd r = sd(1.0) / sqrt_sd(dmax_sse(om, sd(0.0)));
  r = r * 1.5 - (r * r) * (r * hh);
  r = r * 1.5 - (r * r) * (r * hh);
  r = r * 1.5 - (r * r) * (r * hh);
  sd G = (t * C7 + C6) * t2 + (t * C5 + C4);
  sd t4 = t2 * t2;
  sd H = (t * C3 + C2) * t2 + (t * C1 + C0);
  sd p = G * t4 + H;
  bool xpos = 0.0f <= x;
  sd q = p * (xpos ? om : tm1);
  q = q * (sd(0.0) <= tm1 ? sd(0.0) : r);
  return float(narrow(q + (xpos ? sd(0.0) : PI)));
}

namespace detail {

// 1/(2*pi), fraction bits 1..256.
constexpr uint32_t kInv2Pi[8] = {0x28be60db, 0x9391054a, 0x7f09d5f4, 0x7d4d3770,
                                 0x36d8a566, 0x4f10e410, 0x7f9458ea, 0xf7aef158};

uint32_t sincosf_red_word(uint32_t e, int k) {
  int p = (int)e - 149 + 32 * k;  // first fraction bit of the word; bits before bit 1 are 0
  uint32_t r = 0;
  for (int i = 0; i < 32; ++i) {
    int q = p + i - 1;
    if (q >= 0) r |= ((kInv2Pi[q >> 5] >> (31 - (q & 31))) & 1u) << (31 - i);
  }
  return r;
}

namespace {
struct SinCosTable {
  SinCosEntry e[256];
  SinCosTable() {
    const long double pi = 3.14159265358979323846264338327950288L;
    for (uint32_t j = 0; j < 256; ++j) {
      // Quadrant symmetry keeps sin/cos exactly 0 and ±1 at multiples of pi/2; negation as 0 - x keeps
      // the zeros +0 like the binary's table.
      long double t = pi * (long double)(j & 63) / 128.0L, st = sinl(t), ct = cosl(t), s, c;
      switch (j >> 6) {
        case 0: s = st, c = ct; break;
        case 1: s = ct, c = 0.0L - st; break;
        case 2: s = 0.0L - st, c = 0.0L - ct; break;
        default: s = 0.0L - ct, c = st; break;
      }
      // cos_int = sign(c) * 2^round(log2|c|); the tie |c| = 1/sqrt(2) (j = 32, 96, 160, 224) takes the
      // larger power. The margin only decides that tie: other entries are > 0.03 from a half-integer.
      long double ci = 0.0L;
      if (c != 0.0L) ci = copysignl(ldexpl(1.0L, (int)floorl(log2l(fabsl(c)) + 0.5L + 1e-12L)), c);
      float sh = (float)s;
      e[j] = {(float)(c - ci), sh, (float)(s - sh), (float)ci};
    }
  }
};
}  // namespace

const SinCosEntry& sincosf_entry(uint32_t j) {
  static const SinCosTable t;
  return t.e[j];
}

}  // namespace detail

namespace {
// Lane handler 0x506d930 for inf/NaN lanes of the large-argument path: inf*0 (default NaN) or x*x.
sf vsinf_special(sf v) {
  return (__builtin_bit_cast(uint32_t, v.v) & 0x7fffffffu) == 0x7f800000u ? v * sf(0.0f) : v * v;
}

// Large-argument path of 0x5069580 for one finite lane, |v| > 10000: Payne-Hanek reduction of v/(2*pi)
// with 16-bit limb products against 96 bits of 1/(2*pi), then sin(2*pi*j/256 + r) from a 256-entry table.
sf vsinf_large(sf v) {
  uint32_t u = __builtin_bit_cast(uint32_t, v.v);
  uint32_t e = (u & 0x7f800000u) >> 23;
  uint32_t T0 = sincosf_red_word(e, 0), T1 = sincosf_red_word(e, 1), T2 = sincosf_red_word(e, 2);
  uint32_t M = (u & 0x7fffffu) + 0x800000u, Mh = M >> 16, Ml = M & 0xffffu;
  uint32_t T0h = T0 >> 16, T0l = T0 & 0xffffu, T1h = T1 >> 16, T1l = T1 & 0xffffu, T2h = T2 >> 16,
           T2l = T2 & 0xffffu;
  uint32_t a = Mh * T2h + ((T2h * Ml) >> 16);
  uint32_t b = ((Ml * T1l) & 0xffffu) + a;
  uint32_t c = ((T2l * Mh) >> 16) + b;
  uint32_t d = T1l * Mh + ((Ml * T1l) >> 16);
  uint32_t f = ((Ml * T1h) & 0xffffu) + d;
  uint32_t g = (c >> 16) + f;
  uint32_t h = T1h * Mh + ((Ml * T1h) >> 16);
  uint32_t i = ((Ml * T0l) & 0xffffu) + h;
  uint32_t k = (g >> 16) + i;
  uint32_t l = Mh * T0l + ((Ml * T0l) >> 16);
  uint32_t n = ((Ml * T0h) & 0xffffu) + l;
  uint32_t P0 = (((k >> 16) + n) << 16) + (k & 0xffffu);
  uint32_t P1 = (g << 16) + (c & 0xffffu);

  uint32_t S = u & 0x80000000u;
  const sf RND = F(0x47400000);
  sf F1 = F((P0 >> 9) | (0x3f800000u ^ S));
  sf F1r = F1 + RND;
  sf F3 = sf(F(((P1 & 0x3ffffu) << 5) | (0x28800000u ^ S))) - sf(F(0x28800000u ^ S));
  sf F2 = sf(F(((P0 & 0x1ffu) << 14) | (P1 >> 18) | (0x34000000u ^ S))) - sf(F(0x34000000u ^ S));
  sf N = F1r - RND;
  sf fr = F1 - N;
  sf s = fr + F2;
  sf sh = F(__builtin_bit_cast(uint32_t, s.v) & 0xfffff000u);
  sf dm = fr - s;
  sf sl = s - sh;
  sf tail = F3 + (F2 + dm);
  const sf CH = F(0x40c91000), C = F(0x40c90fdb), CL = F(0xb795777a);
  sf p1 = sh * CH;
  sf q = (CH * sl + sh * CL) + (C * tail + CL * sl);
  sf yh = q + p1;
  sf yl = q + (p1 - yh);
  // The original selects v instead of yh/yl when |v| <= 2^-20; never the case here.
  sf r = yh;

  const SinCosEntry& E = sincosf_entry(__builtin_bit_cast(uint32_t, F1r.v) & 0xffu);
  sf e0 = E.cos_rest, e1 = E.sin_hi, e2 = E.sin_lo, e3 = E.cos_int;
  sf r2 = r * r;
  sf cp = sf(F(0x3d2aaa7c)) * r2 + F(0xbf000000);
  sf re3 = r * e3;
  sf A = e1 + re3;
  sf errA = re3 + (e1 - A);
  sf sp = (sf(F(0x3c08885c)) * r2 + F(0xbe2aaaab)) * r2;
  sf re0 = r * e0;
  sf ca = e0 + e3;
  sf B = A + re0;
  sf pc = r2 * cp;
  sf errB = re0 + (A - B);
  sp = sp * r;
  sf cr = ca - r * e1;
  sf err = errA + errB;
  sp = sp * cr;
  return B + (((e2 + yl * cr) + e1 * pc) + (err + sp));
}

// One lane of the vector sinf at 0x5069580 (the __isa_available >= 2 path), |v| <= 10000.
float vsinf_small(float v) {
  sf ax = fabs_bits(sf(v));
  uint32_t sgn = __builtin_bit_cast(uint32_t, v) & 0x80000000u;
  sf t = ax * F(0x3ea2f983) + F(0x4b400000);
  uint32_t parity = __builtin_bit_cast(uint32_t, t.v) << 31;
  sf n = t - F(0x4b400000);
  sf r = (((ax - sf(F(0x40490000)) * n) - sf(F(0x3a7da000)) * n) - sf(F(0x34222000)) * n) - sf(F(0x2cb4611a)) * n;
  sf r2 = r * r;
  sf rs = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, r.v) ^ parity);
  sf p = ((sf(F(0x362edef8)) * r2 + F(0xb94fb7ff)) * r2 + F(0x3c088766)) * r2 + F(0xbe2aaaa6);
  sf y = rs + (r2 * p) * rs;
  return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, y.v) ^ sgn);
}

// Lanes with !(|v| <= 10000) take the large-argument path; lanes with exponent 0xff are then
// overwritten by the handler. Other lanes of the vector do not change a lane's result.
float vsinf_lane(float v) {
  sf ax = fabs_bits(sf(v));
  if (ax <= F(0x461c4000)) return vsinf_small(v);
  if ((__builtin_bit_cast(uint32_t, v) & 0x7f800000u) == 0x7f800000u) return float(vsinf_special(v));
  return float(vsinf_large(v));
}
}  // namespace

float Vsinf(float x) { return vsinf_lane(x); }

void SinCosF(float* s, float* c, float x) {
  sf ax = fabs_bits(sf(x));
  if (!(ax >= F(0x39000000))) {
    *s = x;
    *c = float(sf(1.0f) - (ax * ax) * 0.5f);
    return;
  }
  float cv = float(ax + F(0x3fc90fdb));
  *s = vsinf_lane(x);
  *c = vsinf_lane(cv);
}

// Same rsqrt and polynomial as Acos; t² is squared in float before widening.
float Asin(float x) {
  const sd C0 = D(0x3ff921fb4e6a7138), C1 = D(0xbfcb77f93950ff58), C2 = D(0x3fb6c753b0ea08c1),
           C3 = D(0xbfa9b0724ab68cb8), C4 = D(0x3f9fa21f0a6d7d6d), C5 = D(0xbf917f8cb268630f),
           C6 = D(0x3f7b5218ad7437a2), C7 = D(0xbf54af457f1a7a45);
  const sd PIO2 = D(0x3ff921fb54442d18);
  sf xs = x;
  sd t = widen(fabs_bits(xs));
  sd t2 = widen(xs * xs);
  sd om = sd(1.0) - t;
  sd hh = om * 0.5;
  sd nom = -om;
  sd r = sd(1.0) / sqrt_sd(dmax_sse(om, sd(0.0)));
  r = r * 1.5 - (r * r) * (r * hh);
  r = r * 1.5 - (r * r) * (r * hh);
  r = r * 1.5 - (r * r) * (r * hh);
  sd G = (t * C7 + C6) * t2 + (t * C5 + C4);
  sd t4 = t2 * t2;
  sd H = (t * C3 + C2) * t2 + (t * C1 + C0);
  sd p = G * t4 + H;
  bool xpos = 0.0f <= x;
  sd q = p * (xpos ? om : nom);
  q = q * (sd(0.0) <= nom ? sd(0.0) : r);
  return float(narrow((xpos ? PIO2 : -PIO2) - q));
}

uint8_t YawToByte(const Vec3& dir) {
  const sf v = (sf(Atan2(dir.x, dir.z)) + sf(__builtin_bit_cast(float, 0x40490fdbu))) *
                   sf(__builtin_bit_cast(float, 0x42225689u)) +
               sf(0.5f);
  return uint8_t(simd::cvttss_si32(simd::set_ss(float(v))));
}

Vec3 ByteToYawDir(uint8_t b) {
  const sf a = sf(float(b)) * sf(__builtin_bit_cast(float, 0x3cc9d9b5u)) - sf(__builtin_bit_cast(float, 0x40490fdbu));
  float s, c;
  SinCos(&s, &c, float(a));
  sf x = sf(0.0f) * sf(c) + sf(1.0f) * sf(s);
  sf y = 0.0f;
  sf z = sf(1.0f) * sf(c) - sf(0.0f) * sf(s);
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (m > sf(0.0f)) {
    const sf k = sf(1.0f) / m;
    y = k * y;
    z = k * z;
    x = k * x;
    const sf inv = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    x = inv * x;
    y = inv * y;
    z = inv * z;
  }
  return {float(x), float(y), float(z)};
}

}  // namespace msm2
