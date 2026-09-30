// FollowCameraMover per-frame step pieces: stick config refresh (vf 0xa0 0x3343200).
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;
namespace {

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

namespace msm2::camera {
using namespace detail;

bool FollowCameraMover_Recenter(const FollowCameraMover& mv) {
  const float zero = 0.0f;
  auto set = [&](float v) { return v < zero || v > zero; };
  if (!set(mv.recenter.x) && !set(mv.recenter.y) && !set(mv.recenter.z)) return false;
  if (!mv.src_cfg) return false;
  std::fprintf(stderr, "FollowCameraMover_Recenter: recenter request (0x3347250) not ported\n");
  std::abort();
}

Mat3 FollowCameraMover_Step(FollowCameraMover& mv, float dt, float fov, const MoverStepGame& g) {
  if (FollowCameraMover_Recenter(mv)) {
    std::fprintf(stderr, "FollowCameraMover_Step: recenter path not ported\n");
    std::abort();
  }
  const float zero = 0.0f, one = F(0x3f800000);
  FollowCameraMover_RefreshStickConfig(mv, g.cfg);
  auto sign = [&](float v, uint8_t keep) -> uint8_t {
    if (!(fabs_bits(v) >= F(0x3cf5c28f))) return keep;
    return v >= zero ? 1 : 0xff;
  };
  mv.sign_y = sign(mv.stick_y, mv.sign_y);
  mv.sign_x = sign(mv.stick_x, mv.sign_x);
  mv.hold = one > mv.stick_mag ? zero : dt + mv.hold;
  float tx, ty;
  if (mv.f39a) {
    tx = mv.stick_x;
    ty = mv.stick_y;
  } else {
    CameraStick_Speed(mv.stick_cfg, g.curves, mv.hold, mv.stick_x, mv.stick_y, &tx, &ty);
  }
  CameraStick_FovScale(g.src_cfg, fov, &tx, &ty);
  const float d2r = F(0x3c8efa35);
  tx = d2r * tx;
  ty = d2r * ty;
  FollowCameraMover_Modifiers(mv, tx, ty, dt, g.mods, g.mod_list, g.n_mods);
  float ax = fabs_bits(mv.stick_x), ay = fabs_bits(mv.stick_y);
  float s = ay + ax;
  float f = s > F(0x38d1b717) ? ax / s : one;
  float a = (one - mv.mix_base) * f + mv.mix_base;
  float b = fmin_sse(fmax_sse((mv.mix_y - F(0x3c0efa35)) * F(0x41b758b3), zero), one);
  float c = fmax_sse((one - b) * f + b, F(0x3e800000));
  float k = (c * a) * mv.mix_w;
  tx = (mv.mix_x - tx) * k + tx;
  ty = (mv.mix_y - ty) * k + ty;
  FollowCameraMover_TurnVel(mv, tx, ty, dt);
  FollowCameraMover_Integrate(mv, dt, g.gyro_setting);
  return FollowCameraMover_Rotation(mv);
}

}  // namespace msm2::camera
