// 0x31126d0: trapezoidal motion profile step (accelerate, cruise at vmax, decelerate to vEnd at x1).
#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

float ProfileStep(float x0_, float x1_, float* vel, float acc_, float dec_, float vmax_, float dt_, float vEnd_,
                  float* outT) {
  sf x0 = x0_, x1 = x1_, acc = acc_, dec = dec_, vmax = vmax_, dt = dt_, vEnd = vEnd_;
  const sf eps = F(0x38d1b717);
  sf ve = 0.0f;
  sf ae = fabs_bits(vEnd);
  if (ae >= eps) {
    sf m = fmin_sse(ae, vmax);
    ve = 0.0f <= vEnd ? m : -m;
  }
  sf v = *vel;
  sf d = x1 - x0;
  auto zero = [&] {
    if (outT) *outT = 0.0f;
    *vel = 0.0f;
    return x1_;
  };
  if (!(fabs_bits(d) >= eps) && !(fabs_bits(v) >= eps)) return zero();

  sf sgn = 0.0f <= d ? 1.0f : -1.0f;
  bool pos = sgn == 1.0f;
  sf vs = pos ? v : -v;
  sf ves = pos ? ve : -ve;
  sf D = pos ? d : -d;

  if (!(vs >= ves)) {
    sf mid = fabs_bits((ves + vs) * 0.5f);
    sf dv = fabs_bits(ves - vs);
    if (dv / acc * mid > D) {
      if (!(D >= eps)) return zero();
      sf tt = D / mid;
      if (!(tt >= eps)) return zero();
      acc = dv / tt;
    }
  } else if (vs > ves) {
    sf mid = fabs_bits((ves + vs) * 0.5f);
    sf dv = fabs_bits(vs - ves);
    if (dv / dec * mid > D) {
      if (!(D >= eps)) return zero();
      sf tt = D / mid;
      if (!(tt >= eps)) return zero();
      dec = dv / tt;
    }
  }

  sf t1 = fmax_sse(vmax - vs, 0.0f) / acc;
  sf hv = vmax * 0.5f;
  sf d1 = (hv + vs * 0.5f) * t1;
  sf t3 = fmax_sse(vmax - ves, 0.0f) / dec;
  sf d3 = (ves * 0.5f + hv) * t3;
  sf T, vpeak, tc, dc = 0.0f;
  if (d3 + d1 > D) {
    sf r2 = 1.0f / ((acc + acc) + (dec + dec));
    sf A = acc * dec * r2;
    sf rs = 1.0f / (acc + dec);
    sf B = (vs * dec + acc * ves) * rs;
    sf C = (((vs + vs) * ves - vs * vs) - ves * ves) * r2 - D;
    sf x, y;
    if (A == 0.0f || A != A) {
      if (B == 0.0f || B != B) {
        x = y = sf(F(0x7f7fffff));
      } else {
        x = y = -(C / B);
      }
    } else {
      sf disc = B * B - A * 4.0f * C;
      if (!(disc >= 0.0f)) {
        x = y = sf(F(0x7f7fffff));
      } else if (disc == 0.0f) {
        x = y = B * F(0xbf000000) / A;
      } else {
        sf sq = sqrt_ss(fmax_sse(disc, 0.0f));
        sf q = B >= 0.0f ? B * F(0xbf000000) - sq * 0.5f : (B - sq) * F(0xbf000000);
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

  sf p, vn;
  if (!(dt > t1)) {
    vn = acc * dt + vs;
    p = (vn * 0.5f + vs * 0.5f) * dt;
  } else if (!(dt > tc + t1)) {
    vn = vpeak;
    p = (dt - t1) * vpeak + d1;
  } else {
    sf td = fmin_sse((dt - tc) - t1, t3);
    vn = vpeak - td * dec;
    p = ((vn + vpeak) * 0.5f) * td + (dc + d1);
  }
  p = fmin_sse(p, D);
  if (outT) *outT = float(T);
  *vel = float(vn * sgn);
  return float(p * sgn + x0);
}

}  // namespace msm2
