// FollowCameraMover per-frame step pieces: stick config refresh (vf 0xa0 0x3343200).
#include <cstdio>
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

uint64_t curve_id(const uint8_t* ref) {
  uint64_t id;
  std::memcpy(&id, ref + 0xc, 8);
  return id;
}

}  // namespace

void FollowCameraMover_RefreshStickConfig(FollowCameraMover& mv, const CameraStickConfig& cfg) {
  CameraStickConfig& c = mv.stick_cfg;
  if (curve_id(cfg.HorizontalSpeedCurve) != curve_id(c.HorizontalSpeedCurve) ||
      curve_id(cfg.VerticalSpeedCurve) != curve_id(c.VerticalSpeedCurve) ||
      curve_id(cfg.DiagonalSpeedCurve) != curve_id(c.DiagonalSpeedCurve)) {
    std::fprintf(stderr, "FollowCameraMover_RefreshStickConfig: curve change (0x390b7e0) not ported\n");
    std::abort();
  }
  float h = mv.h_scale;
  float v = (F(0x3f800000) - h) * F(0x3e800000) + h;
  float s = mv.speed_scale;
  float s3 = fmax_sse(s, F(0x3dcccccd));
  c.MaxHorizontalSpeed = (s * cfg.MaxHorizontalSpeed) * h;
  c.MaxVerticalSpeed = (s * cfg.MaxVerticalSpeed) * v;
  c.MaxHorizontalAccelSpeed = (s * cfg.MaxHorizontalAccelSpeed) * h;
  c.MaxVerticalAccelSpeed = (s * cfg.MaxVerticalAccelSpeed) * v;
  c.AccelTime = cfg.AccelTime / s3;
  c.CardinalBias = cfg.CardinalBias;
  c.RelativeToFOV = cfg.RelativeToFOV;
  c.TurnAccel = s3 * cfg.TurnAccel;
  c.TurnDecel = cfg.TurnDecel;
  c.TurnAccelAccel = s3 * cfg.TurnAccelAccel;
  c.TurnAccelMin = s3 * cfg.TurnAccelMin;
}

}  // namespace msm2::camera
