// Easing curves 0x3114710..0x3114e7e: a shape parameter s picks sine (s < 1), quadratic (1..2), cubic (2..3),
// quartic (3..4) and quintic (4..5) curves, blending linearly between neighbours.
#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

namespace {
sf sin_s(sf x) { return Sin(float(x)); }
sf cos_s(sf x) { return Cos(float(x)); }
sf ramp_s(sf x, sf a, sf b) { return Ramp(float(x), float(a), float(b)); }
}  // namespace

namespace {
const sf PIO2 = F(0x3fc90fdb), PI = F(0x40490fdb);

// 0x3114b70: cubic in-out.
sf EaseInOut3(sf t) {
  if (!(t >= 0.5f)) return (t * t) * (t * 4.0f);
  sf a = t + t - 2.0f;
  sf c = (t - 1.0f) + t - 1.0f;
  sf b = a * t;
  sf d = b - c;
  return (b * a - (d + d)) + 1.0f;
}

// 0x3114ca0: quartic in-out.
sf EaseInOut4(sf t) {
  if (!(t >= 0.5f)) return ((t * t) * t) * (t * 8.0f);
  sf u = t - 1.0f;
  return 1.0f - ((u * u) * u) * (u * 8.0f);
}

// Quadratic in-out, inline in 0x3114710.
sf EaseInOut2(sf t) {
  sf two = t + t;
  if (!(t >= 0.5f)) return two * t;
  return (4.0f - two) * t - 1.0f;
}
}  // namespace

sf ease_out(sf t, sf s) {
  if (!(s >= 1.0f)) {
    sf w = fmin_sse(fmax_sse(s, sf(0.0f)), sf(1.0f));
    return (sin_s(t * PIO2) - t) * w + t;
  }
  if (!(s >= 2.0f)) {
    sf w = fmin_sse(fmax_sse(s - 1.0f, sf(0.0f)), sf(1.0f));
    sf sn = sin_s(t * PIO2);
    return ((2.0f - t) * t - sn) * w + sn;
  }
  sf u = t - 1.0f;
  if (!(s >= 3.0f)) {
    sf q = (2.0f - t) * t;
    sf L = ramp_s(s, 2.0f, 3.0f);
    return L * (((u * u) * u + 1.0f) - q) + q;
  }
  sf u3 = (u * u) * u;
  sf omt = 1.0f - t;
  if (!(s >= 4.0f)) {
    sf c = u3 + 1.0f;
    sf L = ramp_s(s, 3.0f, 4.0f);
    return L * ((omt * u3 + 1.0f) - c) + c;
  }
  sf c = omt * u3 + 1.0f;
  sf L = ramp_s(s, 4.0f, 5.0f);
  return L * (((u3 * u) * u + 1.0f) - c) + c;
}

sf ease_in_out(sf t, sf s) {
  if (!(s >= 1.0f)) {
    sf w = fmin_sse(fmax_sse(s, sf(0.0f)), sf(1.0f));
    return ((1.0f - cos_s(t * PI)) * 0.5f - t) * w + t;
  }
  if (!(s >= 2.0f)) {
    sf w = fmin_sse(fmax_sse(s - 1.0f, sf(0.0f)), sf(1.0f));
    sf h = (1.0f - cos_s(t * PI)) * 0.5f;
    return (EaseInOut2(t) - h) * w + h;
  }
  if (!(s >= 3.0f)) {
    sf L = ramp_s(s, 2.0f, 3.0f);
    sf q = EaseInOut2(t);
    return (EaseInOut3(t) - q) * L + q;
  }
  sf q4 = EaseInOut4(t);
  if (!(s >= 4.0f)) {
    sf q3 = EaseInOut3(t);
    return ramp_s(s, 3.0f, 4.0f) * (q4 - q3) + q3;
  }
  sf L = ramp_s(s, 4.0f, 5.0f);
  sf q5;
  if (!(t >= 0.5f)) {
    q5 = ((t * t) * t) * ((t * 16.0f) * t);
  } else {
    sf a = t + t - 2.0f;
    sf b = a * t;
    sf d = b - ((t - 1.0f) + t - 1.0f);
    sf b2 = b * a;
    sf b3 = b2 * a;
    sf e = b2 - (d + d);
    sf f = b3 - (e + e);
    q5 = (b3 * a - (f + f)) + 1.0f;
  }
  return (q5 - q4) * L + q4;
}

sf ease(sf t, sf a, sf b) {
  sf in;
  if (!(a >= 1.0f)) {
    sf w = fmin_sse(fmax_sse(a, sf(0.0f)), sf(1.0f));
    sf s = sin_s((t - 1.0f) * PIO2);
    in = ((s + 1.0f) - t) * w + t;
  } else {
    sf t2 = t * t;
    if (!(a >= 2.0f)) {
      sf w = fmin_sse(fmax_sse(a - 1.0f, sf(0.0f)), sf(1.0f));
      sf c = sin_s((t - 1.0f) * PIO2) + 1.0f;
      in = (t2 - c) * w + c;
    } else if (!(a >= 3.0f)) {
      sf L = ramp_s(a, 2.0f, 3.0f);
      in = L * (t2 * t - t2) + t2;
    } else {
      sf t3 = t2 * t, t4 = t3 * t;
      if (!(a >= 4.0f)) {
        sf L = ramp_s(a, 3.0f, 4.0f);
        in = L * (t4 - t3) + t3;
      } else {
        sf L = ramp_s(a, 4.0f, 5.0f);
        in = L * (t4 * t - t4) + t4;
      }
    }
  }
  sf out = ease_out(t, b);
  sf io = ease_in_out(t, (a + b) * 0.5f);
  sf k = io;
  if (fmax_sse(a, b) > F(0x38d1b717)) {
    if (!(a >= b) && !(a >= 1.0f)) {
      k = io + (1.0f - sqrt_ss(a / fmin_sse(b, sf(1.0f)))) * (1.0f - io);
    } else if (!(b >= a) && !(b >= 1.0f)) {
      k = io * sqrt_ss(b / fmin_sse(a, sf(1.0f)));
    }
  }
  return (out - in) * k + in;
}


float EaseOut(float t, float s) { return float(ease_out(t, s)); }
float EaseInOut(float t, float s) { return float(ease_in_out(t, s)); }
float Ease(float t, float a, float b) { return float(ease(t, a, b)); }

}  // namespace msm2
