// Engine trigonometry (0x3126590..0x3127160): double-precision polynomials, rounded to float.
#include <cstdio>
#include <cstdlib>

#include "msm2/math.h"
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

namespace {
// One lane of the vector sinf at 0x5069580 (the __isa_available >= 2 path), |v| <= 10000.
float vsinf_lane(float v) {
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
}  // namespace

void SinCosF(float* s, float* c, float x) {
  sf ax = fabs_bits(sf(x));
  if (!(ax >= F(0x39000000))) {
    *s = x;
    *c = float(sf(1.0f) - (ax * ax) * 0.5f);
    return;
  }
  float cv = float(ax + F(0x3fc90fdb));
  if (!(cv <= F(0x461c4000))) {
    std::fprintf(stderr, "SinCosF: |x| + pi/2 > 10000 takes the unported large-argument path (x=%a)\n", x);
    std::abort();
  }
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

}  // namespace msm2
