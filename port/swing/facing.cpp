#include "facing.h"

#include "common.h"

namespace msm2 {

namespace {

// Inline horizontal normalisation: m = max(max(|z|, 0), |x|); if 0 < m: (x, z) *= 1/m, then *= 1/sqrt(z² + x²).
Vec3 NormXZ(float x, float z) {
  float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
  if (m > 0.0f) {
    float s = 1.0f / m;
    x = s * x;
    z = s * z;
    float k = 1.0f / __builtin_sqrtf(z * z + x * x);
    x = k * x;
    z = k * z;
  }
  return {x, 0.0f, z};
}

bool ArcAtLimit(float arc) { return !(arc >= 0.5f) || arc > 179.5f; }

}  // namespace

Vec3 Swing_Facing(SwingDriver& d, SwingFacingWorld& w, float dt, uint8_t* flag) {
  Vec3 out = Norm(Vec3{d.vel.x, 0.0f, d.vel.z});
  *flag = 0;
  const Vec3 fwd{d.actor_xf.r[2].x, d.actor_xf.r[2].y, d.actor_xf.r[2].z};
  switch ((int8_t)d.facing_mode) {
    case 1: {
      Vec3 dir = out;
      if (ArcAtLimit(d.arc)) {
        Vec3 a = Swing_WorldAttachA(d);
        dir = NormXZ(a.x - d.actor_xf.r[3].x, a.z - d.actor_xf.r[3].z);
      }
      *flag = w.FaceRequest(&out, dir);
      return out;
    }
    case 2:
      out = Rotate(fwd, w.CharacterRotation());
      *flag = 1;
      return out;
    case 3:
      return fwd;
    case 0:
    case 4:
      if (Len2(d.vel) >= 1.0f) {
        if (ArcAtLimit(d.arc)) {
          float dot = (out.y * fwd.y + out.x * fwd.x) + out.z * fwd.z;
          if (!(dot >= -0.707f)) out = {-out.x, -out.y, -out.z};
        }
      } else {
        out = NormXZ(fwd.x, fwd.z);
      }
      break;
    default:
      return out;
  }
  d.facing_off = SpringStep(d.facing_off, d.facing_in * 0.15f, &d.facing_vel, -1.0f, -16.0f, 12.0f, dt);
  return Rotate(out, AxisAngle(Vec3{0.0f, 1.0f, 0.0f}, d.facing_off * 0.017453292f));
}

}  // namespace msm2
