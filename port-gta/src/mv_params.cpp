#include "gta/mv_params.h"

#include <cstring>

namespace gta {
namespace {

constexpr float kPi = 3.14159274f;        // .rdata 0x247ee6c
constexpr float kThird = 0.333333343f;    // .rdata 0x263152c (0x3eaaaaab)

float maxss(float a, float b) { return a > b ? a : b; }
float minss(float a, float b) { return a < b ? a : b; }
float fabs_max(float v) { return maxss(-v, v); }

// 0.5 - 0.5 * clamp(angle / pi, -1, 1) with the exe's minss / cmpltss order.
float AngleTo01(float angle) {
  float v = angle / kPi;
  float t = minss(1.0f, v);
  float c = v < -1.0f ? -1.0f : t;
  return 0.5f - c * 0.5f;
}

float Abs(float v) {
  uint32_t b;
  std::memcpy(&b, &v, 4);
  b &= 0x7fffffff;
  std::memcpy(&v, &b, 4);
  return v;
}

// task+0x278 approaches 1 (rise) or 0 at 4/s.
float Rise(float x, float dt) {
  if (1.0f > x) {
    x = dt * 4.0f + x;
    return x > 1.0f ? 1.0f : x;
  }
  if (x > 1.0f) {
    x = dt * -4.0f + x;
    return 1.0f > x ? 1.0f : x;
  }
  return x;
}
float Fall(float x, float dt) {
  if (0.0f > x) {
    x = x + dt * 4.0f;
    return x > 0.0f ? 0.0f : x;
  }
  if (x > 0.0f) {
    x = x + dt * -4.0f;
    return 0.0f > x ? 0.0f : x;
  }
  return x;
}

}  // namespace

MovingParamsOut MovingParams(const MovingParamsIn& in) {
  MovingParamsOut out{};
  float dt = in.dt;
  if ((in.ped_1128 & 0x40) && fabs_max(in.heading) > 0.1f) {
    dt = in.dt2;
    out.ped_1143_bit6 = true;
  }
  float t228 = in.task_228;
  bool straight_now = 0.1f > fabs_max(in.task_220);
  if (straight_now) t228 = t228 + dt;
  else t228 = 0.0f;
  out.task_228 = t228;
  if (in.task_2b2 & 0x40) out.straight = in.task_278;
  else if (straight_now && !(0.2f > t228)) out.straight = Rise(in.task_278, in.dt);
  else out.straight = Fall(in.task_278, in.dt);

  out.desired_direction = AngleTo01(in.heading);
  out.direction = AngleTo01(in.task_220);

  float v = in.ped_590;
  float sign = v == 0.0f ? 0.0f : 1.0f;
  if (v < 0.0f) sign = -1.0f;
  out.desired_speed = minss(in.ped_5a4, Abs(v)) * sign * kThird;

  out.has_speed = !(in.task_2b2 & 2);
  if (out.has_speed) out.speed = kThird * in.ped_588;
  return out;
}

ClipRateOut ClipRate(const ClipRateIn& in) {
  float r = in.ped_5e4;
  if (in.has_10a8) r = r * in.d7de60;
  r = r * in.task_24c;
  r = r * in.task_254;
  r = r * in.task_258;
  if (in.has_298) r = r * in.at_298;
  return {r, r * in.task_250};
}

}  // namespace gta
