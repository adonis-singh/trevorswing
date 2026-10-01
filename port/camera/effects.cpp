// Camera effects on the camera actor's transform: CameraRollEffect (apply batch 0x9bdfb0, remove 0x9bdd90) and
// CameraPitchEffect (apply 0x9bd580, remove 0x9bd370), per component.
#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {

using detail::F;

namespace {

// Rotated rows of m * r, translation kept from m with w = 1.
Mat4 Rotated(const Mat4& m, const Quat& q) {
  Mat4 out = Mul(m, QuatToMat4(q));
  out.r[3] = {m.r[3].x, m.r[3].y, m.r[3].z, F(0x3f800000)};
  return out;
}

// Conjugate over the squared norm, (w*w + z*z) + (y*y + x*x).
Quat Inverse(const Quat& q) {
  const float x = -q.x, y = -q.y, z = -q.z, w = q.w;
  const float k = F(0x3f800000) / ((w * w + z * z) + (y * y + x * x));
  return {x * k, y * k, z * k, w * k};
}

}  // namespace

void CameraEffectSpring_Step(EffectSpring& s, bool active, float dt) {
  if (!active) {
    s.vel = 0.0f;
    s.value = s.target;
    return;
  }
  s.value = SpringStep(s.value, s.target, &s.vel, s.gain, s.damp, s.speed, dt);
}

void CameraEffect_Set(EffectSpring& s, const float v[4]) {
  s.target = v[0];
  s.gain = v[1];
  s.damp = v[2];
  s.speed = v[3];
}

Mat4 CameraRollEffect_Apply(CameraRollEffect& e, const Mat4& m, float dt, bool active) {
  const float d = dt * e.time_scale;
  CameraEffectSpring_Step(e.roll, active, d);
  CameraEffectSpring_Step(e.roll2, active, d);
  e.q = AxisAngle({m.r[2].x, m.r[2].y, m.r[2].z}, (e.roll.value + e.roll2.value) * F(0x3c8efa35));
  return Rotated(m, e.q);
}

Mat4 CameraRollEffect_Remove(const CameraRollEffect& e, const Mat4& m) { return Rotated(m, Inverse(e.q)); }

Mat4 CameraPitchEffect_Apply(CameraPitchEffect& e, const Mat4& m, float dt, bool active) {
  EffectSpring& s = e.pitch;
  if (!active || !(s.speed >= 0.0f)) {
    s.vel = 0.0f;
    s.value = s.target;
  } else {
    s.value = SpringStep(s.value, s.target, &s.vel, s.gain, s.damp, s.speed, dt * e.time_scale);
  }
  const float fade = F(0x3f800000) - fmin_sse(fmax_sse(fabs_bits(m.r[2].y), 0.0f), F(0x3f800000));
  e.q = AxisAngle({m.r[0].x, m.r[0].y, m.r[0].z}, fade * s.value * F(0x3c8efa35));
  return Rotated(m, e.q);
}

Mat4 CameraPitchEffect_Remove(const CameraPitchEffect& e, const Mat4& m) { return Rotated(m, Inverse(e.q)); }

}  // namespace msm2::camera
