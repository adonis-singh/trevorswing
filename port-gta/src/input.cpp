#include "gta/input.h"

#include <cmath>

namespace gta {

namespace {

// minss a, b: a < b ? a : b (b when either is NaN).
float minss(float a, float b) { return a < b ? a : b; }

// -1, 0 or 1 by sign of v, then times v * v (0xd692d0's signed square of a limit).
float signed_square(float v) {
  float s = v < 0.0f ? -1.0f : (v == 0.0f ? 0.0f : 1.0f);
  return v * v * s;
}

}  // namespace

float IoValue_GetNorm(const IoValue& v, const ReadOptions& o) {
  float dz = o.deadzone;
  uint32_t f = o.flags;
  float x = 0.0f;
  if ((v.flags3a & 3) == 1 || (f & 8) || ((v.flags3c & 2) && (f & 0x10))) x = v.value * v.scale;
  float r = x;
  if (dz > 0.0f && !(f & 1)) {
    bool listed = v.source <= 0x19 && ((0x380007eu >> v.source) & 1);
    if (!listed || (f & 2)) {
      if (x > dz) {
        r = (x - dz) / (1.0f - dz);
      } else if (-dz > x) {
        r = (x + dz) / (1.0f - dz);
      } else {
        r = 0.0f;
      }
    }
  }
  float hi = minss(1.0f, r);
  return r < -1.0f ? -1.0f : hi;
}

void SetMoveBlendRatio(const MbrLimits& lim, float out[2], float y, float x, bool keep_y) {
  if (!lim.vector) {
    out[0] = 0.0f;
    if (keep_y) return;
    out[1] = y < lim.min ? lim.min : minss(lim.max, y);
    return;
  }
  out[0] = x;
  out[1] = y;
  float len2 = x * x + y * y;
  float vx = x, vy = y;
  if (len2 > signed_square(lim.max)) {
    float inv = 0.0f;
    if (len2 != 0.0f) {
      inv = 1.0f / std::sqrt(len2);
      vx = out[0];
      vy = out[1];
    }
    vx = vx * inv;
    vy = vy * inv;
    out[0] = vx;
    out[1] = vy;
    vx = lim.max * vx;
    vy = lim.max * vy;
    out[0] = vx;
    out[1] = vy;
  }
  if (signed_square(lim.min) > len2) {
    float m2 = vx * vx + vy * vy;
    float inv = 0.0f;
    if (m2 != 0.0f) {
      inv = 1.0f / std::sqrt(m2);
      vx = out[0];
      vy = out[1];
    }
    vx = vx * inv;
    vy = vy * inv;
    out[0] = lim.min * vx;
    out[1] = lim.min * vy;
  }
}

}  // namespace gta
