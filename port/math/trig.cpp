// Engine trigonometry (0x3126590..0x3127160): double-precision polynomials, rounded to float.
#include <cstdio>
#include <cstdlib>

#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

namespace {
// Shared sine polynomial in quarter turns: P(y) ~ sin(pi/2*y), 0xa019a90..0xa019ab0.
const double S1 = D(0x3ff921fb520817f7), S3 = D(0xbfe4abbc16acf9cd), S5 = D(0x3fb4668af65619a5),
             S7 = D(0xbf7324cc645b6d0e), S9 = D(0x3f23daf748a890af);
const double INV2PI = D(0x3fc45f306dc9c883);

// Order used by Sin/Cos (0x3127090, 0x3126af0).
inline double poly_a(double y) {
  double y2 = y * y;
  double A = (y * S7) * y2 + y * S5;
  double B = (y * S3) * y2 + y * S1;
  double y4 = y2 * y2;
  double r = A * y4 + B;
  return r + (y * S9) * (y4 * y4);
}
}  // namespace

float Cos(float x) {
  double u = (double)x * INV2PI;
  double t = (u - floor_sd(u)) * 4.0;
  double a = t - 3.0, b = 2.0 - t, c = 1.0 - t;
  double y = 0.0 <= b ? c : a;
  return (float)poly_a(y);
}

float Sin(float x) {
  double u = (double)x * INV2PI - 0.25;
  double t = (u - floor_sd(u)) * 4.0;
  double a = t - 3.0, b = 2.0 - t, c = 1.0 - t;
  double y = 0.0 <= b ? c : a;
  return (float)poly_a(y);
}

void SinCos(float* s, float* c, float x) {
  double u = (double)x * INV2PI;
  double t = (u - floor_sd(u)) * 4.0;
  double t3 = t - 3.0, t4 = t - 4.0, om = 1.0 - t, tw = 2.0 - t;
  double ys0 = 0.0 <= om ? t : tw;
  double ys = 0.0 <= t3 ? t4 : ys0;
  double yc = 0.0 <= tw ? om : t3;

  double yc2 = yc * yc;
  double ys2 = ys * ys;
  double ys4 = ys2 * ys2;
  double A = (ys * S7) * ys2 + ys * S5;
  double r = A * ys4;
  double B = (ys * S3) * ys2 + ys * S1;
  r = r + B;
  double yc4 = yc2 * yc2;
  *s = (float)(r + (ys * S9) * (ys4 * ys4));

  double Ac = (yc * S7) * yc2 + yc * S5;
  double rc = Ac * yc4;
  double Bc = (yc * S3) * yc2 + yc * S1;
  rc = rc + Bc;
  *c = (float)(rc + (yc4 * yc4) * (yc * S9));
}

float Atan2(float y, float x) {
  const double PI = D(0x400921fb54442d18), PI2 = D(0x3ff921fb54442d18);
  const double A0 = D(0x3feffffe99da7961), A1 = D(0xbfd554c37c49b02b), A2 = D(0x3fc98814b6ba498f),
               A3 = D(0xbfc1cd8c5acdc925), A4 = D(0x3fb8aefbe8169fed), A5 = D(0xbfaca03878a529dc),
               A6 = D(0x3f9662ca3afc494a), A7 = D(0xbf709afce86ada61);
  double yd = (double)y, xd = (double)x;
  double ay = dabs_bits(yd), ax = dabs_bits(xd);
  double diff = ax - ay;
  double xs = ay <= -0.0 ? 1.0 : xd;
  bool xbig = 0.0 <= diff;
  double num = xbig ? yd : xs;
  double den = xbig ? xs : yd;
  double r = num / den;
  bool ypos = 0.0f <= y;
  double pi_s = ypos ? PI : dneg_bits(PI);
  double pi2_s = ypos ? PI2 : dneg_bits(PI2);
  double r2 = r * r;
  double off = 0.0f <= x ? 0.0 : pi_s;
  double A = (r * A7) * r2 + r * A6;
  double B = (r * A5) * r2 + r * A4;
  double r4 = r2 * r2;
  double C = A * r4 + B;
  double Cr = C * (r4 * r4);
  double Dd = (r * A3) * r2 + r * A2;
  double E = (r * A1) * r2 + r * A0;
  double Fv = Dd * r4 + E;
  double sgn = xbig ? 1.0 : -1.0;
  double p = (Cr + Fv) * sgn;
  return (float)(p + (xbig ? off : pi2_s));
}

float Acos(float x) {
  const double C0 = D(0x3ff921fb4e6a7138), C1 = D(0xbfcb77f93950ff58), C2 = D(0x3fb6c753b0ea08c1),
               C3 = D(0xbfa9b0724ab68cb8), C4 = D(0x3f9fa21f0a6d7d6d), C5 = D(0xbf917f8cb268630f),
               C6 = D(0x3f7b5218ad7437a2), C7 = D(0xbf54af457f1a7a45);
  const double PI = D(0x400921fb54442d18);
  double t = (double)fabs_bits(x);
  double om = 1.0 - t;
  double hh = om * 0.5;
  double tm1 = t - 1.0;
  double t2 = t * t;
  double r = 1.0 / sqrt_sd(dmax_sse(om, 0.0));
  r = r * 1.5 - (r * r) * (r * hh);
  r = r * 1.5 - (r * r) * (r * hh);
  r = r * 1.5 - (r * r) * (r * hh);
  double G = (t * C7 + C6) * t2 + (t * C5 + C4);
  double t4 = t2 * t2;
  double H = (t * C3 + C2) * t2 + (t * C1 + C0);
  double p = G * t4 + H;
  bool xpos = 0.0f <= x;
  double q = p * (xpos ? om : tm1);
  q = q * (0.0 <= tm1 ? 0.0 : r);
  return (float)(q + (xpos ? 0.0 : PI));
}

namespace {
// One lane of the vector sinf at 0x5069580 (the __isa_available >= 2 path), |v| <= 10000.
float vsinf_lane(float v) {
  float ax = fabs_bits(v);
  uint32_t sgn = __builtin_bit_cast(uint32_t, v) & 0x80000000u;
  float t = ax * F(0x3ea2f983) + F(0x4b400000);
  uint32_t parity = __builtin_bit_cast(uint32_t, t) << 31;
  float n = t - F(0x4b400000);
  float r = (((ax - F(0x40490000) * n) - F(0x3a7da000) * n) - F(0x34222000) * n) - F(0x2cb4611a) * n;
  float r2 = r * r;
  float rs = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, r) ^ parity);
  float p = ((F(0x362edef8) * r2 + F(0xb94fb7ff)) * r2 + F(0x3c088766)) * r2 + F(0xbe2aaaa6);
  float y = rs + (r2 * p) * rs;
  return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, y) ^ sgn);
}
}  // namespace

void SinCosF(float* s, float* c, float x) {
  float ax = fabs_bits(x);
  if (!(ax >= F(0x39000000))) {
    *s = x;
    *c = 1.0f - (ax * ax) * 0.5f;
    return;
  }
  float cv = ax + F(0x3fc90fdb);
  if (!(cv <= F(0x461c4000))) {
    std::fprintf(stderr, "SinCosF: |x| + pi/2 > 10000 takes the unported large-argument path (x=%a)\n", x);
    std::abort();
  }
  *s = vsinf_lane(x);
  *c = vsinf_lane(cv);
}

// Same rsqrt and polynomial as Acos; t² is squared in float before widening.
float Asin(float x) {
  const double C0 = D(0x3ff921fb4e6a7138), C1 = D(0xbfcb77f93950ff58), C2 = D(0x3fb6c753b0ea08c1),
               C3 = D(0xbfa9b0724ab68cb8), C4 = D(0x3f9fa21f0a6d7d6d), C5 = D(0xbf917f8cb268630f),
               C6 = D(0x3f7b5218ad7437a2), C7 = D(0xbf54af457f1a7a45);
  const double PIO2 = D(0x3ff921fb54442d18);
  double t = (double)fabs_bits(x);
  double t2 = (double)(x * x);
  double om = 1.0 - t;
  double hh = om * 0.5;
  double nom = dneg_bits(om);
  double r = 1.0 / sqrt_sd(dmax_sse(om, 0.0));
  r = r * 1.5 - (r * r) * (r * hh);
  r = r * 1.5 - (r * r) * (r * hh);
  r = r * 1.5 - (r * r) * (r * hh);
  double G = (t * C7 + C6) * t2 + (t * C5 + C4);
  double t4 = t2 * t2;
  double H = (t * C3 + C2) * t2 + (t * C1 + C0);
  double p = G * t4 + H;
  bool xpos = 0.0f <= x;
  double q = p * (xpos ? om : nom);
  q = q * (0.0 <= nom ? 0.0 : r);
  return (float)((xpos ? PIO2 : dneg_bits(PIO2)) - q);
}

}  // namespace msm2
