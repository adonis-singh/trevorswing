// 0x31126d0: trapezoidal motion profile step (accelerate, cruise at vmax, decelerate to vEnd at x1).
#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

float ProfileStep(float x0, float x1, float* vel, float acc, float dec, float vmax, float dt, float vEnd,
                  float* outT) {
  const float eps = F(0x38d1b717);
  float ve = 0.0f;
  float ae = fabs_bits(vEnd);
  if (ae >= eps) {
    float m = fmin_sse(ae, vmax);
    ve = 0.0f <= vEnd ? m : fneg_bits(m);
  }
  float v = *vel;
  float d = x1 - x0;
  auto zero = [&] {
    if (outT) *outT = 0.0f;
    *vel = 0.0f;
    return x1;
  };
  if (!(fabs_bits(d) >= eps) && !(fabs_bits(v) >= eps)) return zero();

  float sgn = 0.0f <= d ? 1.0f : -1.0f;
  bool pos = sgn == 1.0f;
  float vs = pos ? v : fneg_bits(v);
  float ves = pos ? ve : fneg_bits(ve);
  float D = pos ? d : fneg_bits(d);

  if (!(vs >= ves)) {
    float mid = fabs_bits((ves + vs) * 0.5f);
    float dv = fabs_bits(ves - vs);
    if (dv / acc * mid > D) {
      if (!(D >= eps)) return zero();
      float tt = D / mid;
      if (!(tt >= eps)) return zero();
      acc = dv / tt;
    }
  } else if (vs > ves) {
    float mid = fabs_bits((ves + vs) * 0.5f);
    float dv = fabs_bits(vs - ves);
    if (dv / dec * mid > D) {
      if (!(D >= eps)) return zero();
      float tt = D / mid;
      if (!(tt >= eps)) return zero();
      dec = dv / tt;
    }
  }

  float t1 = fmax_sse(vmax - vs, 0.0f) / acc;
  float hv = vmax * 0.5f;
  float d1 = (hv + vs * 0.5f) * t1;
  float t3 = fmax_sse(vmax - ves, 0.0f) / dec;
  float d3 = (ves * 0.5f + hv) * t3;
  float T, vpeak, tc, dc = 0.0f;
  if (d3 + d1 > D) {
    float r2 = 1.0f / ((acc + acc) + (dec + dec));
    float A = acc * dec * r2;
    float rs = 1.0f / (acc + dec);
    float B = (vs * dec + acc * ves) * rs;
    float C = (((vs + vs) * ves - vs * vs) - ves * ves) * r2 - D;
    float x, y;
    if (A == 0.0f || A != A) {
      if (B == 0.0f || B != B) {
        x = y = F(0x7f7fffff);
      } else {
        x = y = fneg_bits(C / B);
      }
    } else {
      float disc = B * B - A * 4.0f * C;
      if (!(disc >= 0.0f)) {
        x = y = F(0x7f7fffff);
      } else if (disc == 0.0f) {
        x = y = B * F(0xbf000000) / A;
      } else {
        float sq = sqrt_ss(fmax_sse(disc, 0.0f));
        float q = B >= 0.0f ? B * F(0xbf000000) - sq * 0.5f : (B - sq) * F(0xbf000000);
        y = q / A;
        x = C / q;
      }
    }
    T = fmax_sse(x, y);
    t1 = ((T * dec + ves) - vs) * rs;
    d1 = ((acc * 0.5f) * t1 + vs) * t1;
    tc = 0.0f;
    t3 = T - t1;
    vpeak = t1 * acc + vs;
  } else {
    dc = (D - d1) - d3;
    tc = dc / vmax;
    T = (tc + t1) + t3;
    vpeak = vmax;
  }

  float p, vn;
  if (!(dt > t1)) {
    vn = acc * dt + vs;
    p = (vn * 0.5f + vs * 0.5f) * dt;
  } else if (!(dt > tc + t1)) {
    vn = vpeak;
    p = (dt - t1) * vpeak + d1;
  } else {
    float td = fmin_sse((dt - tc) - t1, t3);
    vn = vpeak - td * dec;
    p = ((vn + vpeak) * 0.5f) * td + (dc + d1);
  }
  p = fmin_sse(p, D);
  if (outT) *outT = T;
  *vel = vn * sgn;
  return p * sgn + x0;
}

}  // namespace msm2
