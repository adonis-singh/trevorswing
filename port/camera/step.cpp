// FollowCameraMover per-frame step pieces: stick config refresh (vf 0xa0 0x3343200).
#include <cmath>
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

void FollowCameraMover_RefreshStickConfig(FollowCameraMover& mv, const CameraStickConfig& cfg,
                                          const uint64_t curve_str[3]) {
  CameraStickConfig& c = mv.stick_cfg;
  uint8_t* dst[3] = {c.HorizontalSpeedCurve, c.VerticalSpeedCurve, c.DiagonalSpeedCurve};
  const uint8_t* src[3] = {cfg.HorizontalSpeedCurve, cfg.VerticalSpeedCurve, cfg.DiagonalSpeedCurve};
  for (int i = 0; i < 3; i++) {
    if (curve_id(src[i]) == curve_id(dst[i])) continue;
    std::memcpy(dst[i], &curve_str[i], 8);
    std::memcpy(dst[i] + 8, src[i] + 8, 0x10);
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

bool FollowCameraMover_Recenter(FollowCameraMover& mv, float dt, const CameraStickConfig* src_cfg) {
  const float zero = 0.0f;
  const Vec3 r = mv.recenter;
  auto set = [&](float v) { return v < zero || v > zero; };
  if (!set(r.x) && !set(r.y) && !set(r.z)) return false;
  if (!src_cfg) return false;
  const float d2r = F(0x3c8efa35);
  const float dec = d2r * src_cfg->ForceLookSettings.SpeedDecel;
  const float vmax = d2r * src_cfg->ForceLookSettings.SpeedMax;
  const float acc = d2r * src_cfg->ForceLookSettings.SpeedAccel;
  const Mat3& b = mv.basis;
  const float lx = (r.y * b.r[0].y + r.x * b.r[0].x) + r.z * b.r[0].z;
  const float ly = (r.y * b.r[1].y + r.x * b.r[1].x) + r.z * b.r[1].z;
  const float lz = (r.y * b.r[2].y + r.x * b.r[2].x) + r.z * b.r[2].z;
  const float yaw_t = Atan2(lx, lz);
  const float m = fmax_sse(fabs_bits(lz), fabs_bits(lx));
  const float s = F(0x3f800000) / m;
  const float a = lx * s, c = lz * s;
  const float h = zero < m ? sqrt_ss(c * c + a * a) * m : zero;
  const float pitch_t = -Atan2(ly, h);
  mv.yaw = AngleProfileStep(mv.yaw, yaw_t, &mv.turn_vx, acc, dec, vmax, dt, zero, nullptr);
  mv.pitch = AngleProfileStep(mv.pitch, pitch_t, &mv.turn_vy, acc, dec, vmax, dt, zero, nullptr);
  auto wrapped = [](float d) {
    const float k = std::floor(d * F(0x3e22f983) + F(0x3f000000));
    return fabs_bits(d - k * F(0x40c90fdb));
  };
  if (!(wrapped(yaw_t - mv.yaw) > F(0x34000000)) && !(wrapped(pitch_t - mv.pitch) > F(0x34000000))) mv.recenter = Vec3{};
  return true;
}

Mat3 FollowCameraMover_Step(FollowCameraMover& mv, float dt, float fov, const MoverStepGame& g) {
  if (FollowCameraMover_Recenter(mv, dt, g.src_cfg)) return FollowCameraMover_Rotation(mv);
  const float zero = 0.0f, one = F(0x3f800000);
  FollowCameraMover_RefreshStickConfig(mv, g.cfg, g.curve_str);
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
