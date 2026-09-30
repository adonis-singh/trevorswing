// Easing curves 0x3114710..0x3114e7e: a shape parameter s picks sine (s < 1), quadratic (1..2), cubic (2..3),
// quartic (3..4) and quintic (4..5) curves, blending linearly between neighbours.
#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

namespace {
const float PIO2 = F(0x3fc90fdb), PI = F(0x40490fdb);

// 0x3114b70: cubic in-out.
float EaseInOut3(float t) {
  if (!(t >= 0.5f)) return (t * t) * (t * 4.0f);
  float a = t + t - 2.0f;
  float c = (t - 1.0f) + t - 1.0f;
  float b = a * t;
  float d = b - c;
  return (b * a - (d + d)) + 1.0f;
}

// 0x3114ca0: quartic in-out.
float EaseInOut4(float t) {
  if (!(t >= 0.5f)) return ((t * t) * t) * (t * 8.0f);
  float u = t - 1.0f;
  return 1.0f - ((u * u) * u) * (u * 8.0f);
}

// Quadratic in-out, inline in 0x3114710.
float EaseInOut2(float t) {
  float two = t + t;
  if (!(t >= 0.5f)) return two * t;
  return (4.0f - two) * t - 1.0f;
}
}  // namespace

float EaseOut(float t, float s) {
  if (!(s >= 1.0f)) {
    float w = fmin_sse(fmax_sse(s, 0.0f), 1.0f);
    return (Sin(t * PIO2) - t) * w + t;
  }
  if (!(s >= 2.0f)) {
    float w = fmin_sse(fmax_sse(s - 1.0f, 0.0f), 1.0f);
    float sn = Sin(t * PIO2);
    return ((2.0f - t) * t - sn) * w + sn;
  }
  float u = t - 1.0f;
  if (!(s >= 3.0f)) {
    float q = (2.0f - t) * t;
    float L = Ramp(s, 2.0f, 3.0f);
    return L * (((u * u) * u + 1.0f) - q) + q;
  }
  float u3 = (u * u) * u;
  float omt = 1.0f - t;
  if (!(s >= 4.0f)) {
    float c = u3 + 1.0f;
    float L = Ramp(s, 3.0f, 4.0f);
    return L * ((omt * u3 + 1.0f) - c) + c;
  }
  float c = omt * u3 + 1.0f;
  float L = Ramp(s, 4.0f, 5.0f);
  return L * (((u3 * u) * u + 1.0f) - c) + c;
}

float EaseInOut(float t, float s) {
  if (!(s >= 1.0f)) {
    float w = fmin_sse(fmax_sse(s, 0.0f), 1.0f);
    return ((1.0f - Cos(t * PI)) * 0.5f - t) * w + t;
  }
  if (!(s >= 2.0f)) {
    float w = fmin_sse(fmax_sse(s - 1.0f, 0.0f), 1.0f);
    float h = (1.0f - Cos(t * PI)) * 0.5f;
    return (EaseInOut2(t) - h) * w + h;
  }
  if (!(s >= 3.0f)) {
    float L = Ramp(s, 2.0f, 3.0f);
    float q = EaseInOut2(t);
    return (EaseInOut3(t) - q) * L + q;
  }
  float q4 = EaseInOut4(t);
  if (!(s >= 4.0f)) {
    float q3 = EaseInOut3(t);
    return Ramp(s, 3.0f, 4.0f) * (q4 - q3) + q3;
  }
  float L = Ramp(s, 4.0f, 5.0f);
  float q5;
  if (!(t >= 0.5f)) {
    q5 = ((t * t) * t) * ((t * 16.0f) * t);
  } else {
    float a = t + t - 2.0f;
    float b = a * t;
    float d = b - ((t - 1.0f) + t - 1.0f);
    float b2 = b * a;
    float b3 = b2 * a;
    float e = b2 - (d + d);
    float f = b3 - (e + e);
    q5 = (b3 * a - (f + f)) + 1.0f;
  }
  return (q5 - q4) * L + q4;
}

float Ease(float t, float a, float b) {
  float in;
  if (!(a >= 1.0f)) {
    float w = fmin_sse(fmax_sse(a, 0.0f), 1.0f);
    float s = Sin((t - 1.0f) * PIO2);
    in = ((s + 1.0f) - t) * w + t;
  } else {
    float t2 = t * t;
    if (!(a >= 2.0f)) {
      float w = fmin_sse(fmax_sse(a - 1.0f, 0.0f), 1.0f);
      float c = Sin((t - 1.0f) * PIO2) + 1.0f;
      in = (t2 - c) * w + c;
    } else if (!(a >= 3.0f)) {
      float L = Ramp(a, 2.0f, 3.0f);
      in = L * (t2 * t - t2) + t2;
    } else {
      float t3 = t2 * t, t4 = t3 * t;
      if (!(a >= 4.0f)) {
        float L = Ramp(a, 3.0f, 4.0f);
        in = L * (t4 - t3) + t3;
      } else {
        float L = Ramp(a, 4.0f, 5.0f);
        in = L * (t4 * t - t4) + t4;
      }
    }
  }
  float out = EaseOut(t, b);
  float io = EaseInOut(t, (a + b) * 0.5f);
  float k = io;
  if (fmax_sse(a, b) > F(0x38d1b717)) {
    if (!(a >= b) && !(a >= 1.0f)) {
      k = io + (1.0f - sqrt_ss(a / fmin_sse(b, 1.0f))) * (1.0f - io);
    } else if (!(b >= a) && !(b >= 1.0f)) {
      k = io * sqrt_ss(b / fmin_sse(a, 1.0f));
    }
  }
  return (out - in) * k + in;
}

}  // namespace msm2
