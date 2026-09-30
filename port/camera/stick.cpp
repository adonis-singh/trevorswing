// Camera stick response: CameraCurve evaluation 0x3361540, stick to turn speed 0x33616c0 / 0x3361230 and the
// FOV scaling 0x33611f0. docs/re/swing-camera.md.
#include <immintrin.h>

#include <cstring>

#include "msm2/camera.h"

extern "C" float msm2cam_wine_atan2f(float y, float x);

namespace msm2::camera {
namespace {

float F(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}

float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }

}  // namespace

float CameraCurve_Eval(float x, const CameraCurve& c) {
  float x0 = 0.0f, y0 = 0.0f, x1 = 1.0f, y1 = 1.0f;
  for (uint32_t i = 0; i < c.n; i++) {
    if (!(x > c.pts[i].x)) {
      x1 = c.pts[i].x;
      y1 = c.pts[i].y;
      break;
    }
    x0 = c.pts[i].x;
    y0 = c.pts[i].y;
  }
  float d = x1 - x0;
  float t = 0.0f;
  if (fabs_bits(d) > F(0x38d1b717)) {
    t = fmin_sse(fmax_sse((x - x0) / d, 0.0f), 1.0f);
  } else if (!(x < x0)) {
    t = x0 < x ? 1.0f : 0.5f;
  }
  return (y1 - y0) * t + y0;
}

void CameraStick_Speed(const CameraStickConfig& cfg, const CameraStickCurves& cv, float hold, float x, float y,
                       float* out_x, float* out_y) {
  float ax = fmin_sse(fmax_sse(fabs_bits(x), 0.0f), 1.0f);
  float ay = fmin_sse(fmax_sse(fabs_bits(y), 0.0f), 1.0f);
  if (ax == 0.0f && ay == 0.0f) {
    *out_x = 0.0f;
    *out_y = 0.0f;
  } else {
    float ang = msm2cam_wine_atan2f(ay, ax);
    float ax2 = ax * ax;
    float r = sqrt_ss(fmax_sse(ay * ay + ax2, 0.0f));
    float sel = ay < ax ? ay * ay + 1.0f : ax2 + 1.0f;
    float s = sqrt_ss(fmax_sse(sel, 0.0f));
    float sr = s * r;
    float inv = 1.0f / r;
    float ux = inv * ax;
    float t = fmin_sse(fmax_sse(hold / cfg.AccelTime, 0.0f), 1.0f);
    float uy = inv * ay;
    float mag = fmin_sse(sr, 1.0f);
    float h = cv.horizontal ? CameraCurve_Eval(mag, *cv.horizontal) : mag;
    float hs = h * ((cfg.MaxHorizontalAccelSpeed - cfg.MaxHorizontalSpeed) * t + cfg.MaxHorizontalSpeed);
    float v = cv.vertical ? CameraCurve_Eval(mag, *cv.vertical) : mag;
    float vs = v * ((cfg.MaxVerticalAccelSpeed - cfg.MaxVerticalSpeed) * t + cfg.MaxVerticalSpeed);
    float d = ang * F(0x3f22f98c);
    if (cv.diagonal) d = CameraCurve_Eval(d, *cv.diagonal);
    float speed = (vs - hs) * d + hs;
    float sn, cs;
    SinCos(&sn, &cs, Atan2(uy, ux));
    *out_x = speed * cs;
    *out_y = speed * sn;
  }
  if (x < 0.0f) *out_x = -*out_x;
  if (y < 0.0f) *out_y = -*out_y;
}

void CameraStick_FovScale(const CameraStickConfig* cfg, float fov, float* x, float* y) {
  if (!cfg || !cfg->RelativeToFOV) return;
  float k = (fov * F(0x42652ee0)) / fmax_sse(cfg->BaseFOV, 3.0f);
  *x = k * *x;
  *y = k * *y;
}

}  // namespace msm2::camera
