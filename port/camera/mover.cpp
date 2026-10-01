// FollowCameraMover stick input (0x3345800) and HeroCameraManager vf20 (0x10595b0). docs/re/swing-camera.md.
#include <stdexcept>
#include <immintrin.h>

#include <cstdlib>
#include <cstring>

#include "msm2/camera.h"

namespace msm2::camera {
namespace {

float F(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}

float floor_ss(float x) { return _mm_cvtss_f32(_mm_round_ss(_mm_setzero_ps(), _mm_set_ss(x), 1)); }
float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }

// 0x3489b70(angle, exp, n, offset): pulls the angle toward the nearest of n sectors centred on offset +
// k*2pi/n, by powf(distance from the sector edge, exp).
float SnapAngle(float a, float exp, uint32_t n, float off) {
  const float inv2pi = F(0x3e22f983), half = F(0x3f000000), twopi = F(0x40c90fdb);
  float seg = twopi / (float)n;
  float hseg = seg * half;
  float a4 = (hseg + a) - off;
  float w = a4 - floor_ss(a4 * inv2pi + half) * twopi;
  float w2 = 0.0f <= w ? w : w + twopi;
  float q = floor_ss(w2 / seg);
  float c = q * seg + off;
  c = c - floor_ss(c * inv2pi + half) * twopi;
  float t = fabs_bits(w2 - (q + half) * seg) / hseg;
  t = fmin_sse(fmax_sse(t, 0.0f), 1.0f);
  float d = a - c;
  float p = crt_powf(t, exp);
  float r = p * (d - floor_ss(d * inv2pi + half) * twopi) + c;
  return r - floor_ss(r * inv2pi + half) * twopi;
}

}  // namespace

void FollowCameraMover_Input(FollowCameraMover& mv, const CameraStickInput& in) {
  if (!in.device) {
    mv.stick_x = 0.0f;
    mv.stick_y = 0.0f;
    return;
  }
  mv.f39a = in.unclamped;
  mv.stick_x = in.gate ? in.act_x : 0.0f;
  mv.stick_y = in.gate ? -in.act_y : 0.0f;
  if (mv.invert_on) {
    if (mv.f39a) throw std::runtime_error("FollowCameraMover_Input: invert path 0x3489aa0 not ported");
    if (in.invert_y) mv.stick_y = -mv.stick_y;
    if (in.invert_x) mv.stick_x = -mv.stick_x;
  }
  float x = mv.stick_x, y = mv.stick_y;
  mv.stick_angle = Atan2(x, y);
  float mag = sqrt_ss(fmax_sse(x * x + y * y, 0.0f));
  mv.stick_mag = in.unclamped ? mag : fmin_sse(mag, 1.0f);
  if (mv.f399 && F(0x3d8f5c29) > mv.stick_mag) throw std::runtime_error("FollowCameraMover_Input: stick vf 0x88 not ported");
  if (in.snap) {
    mv.stick_angle = SnapAngle(mv.stick_angle, mv.stick_cfg.CardinalBias, 4, 0.0f);
    SinCos(&mv.stick_x, &mv.stick_y, mv.stick_angle);
    mv.stick_y = mv.stick_mag * mv.stick_y;
    mv.stick_x = mv.stick_mag * mv.stick_x;
  }
  if (!(F(0x3dcccccd) >= mv.stick_mag)) mv.moved = 1;
  mv.ring_idx = (mv.ring_idx + 1) % 4;
  mv.ring_angle[mv.ring_idx] = mv.stick_angle;
  mv.ring_mag[mv.ring_idx] = mv.stick_mag;
}

}  // namespace msm2::camera
