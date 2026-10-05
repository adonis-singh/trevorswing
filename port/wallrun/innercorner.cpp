// TransitionWallRunInnerCorner 0x1128a70 and the swing camera reset 0xf74430 it calls.
#include "msm2/wallrun_innercorner.h"

namespace msm2::wallrun {

namespace {

// (x, z) scaled by 1 / max(|x|, max(|z|, 0)), then by 1 / sqrt(x x + z z), when that max is above 0 (0x1128bd5 /
// 0x1128c6a).
void Norm2(sf& x, sf& z) {
  const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), sf(0.0f)));
  if (!(m > sf(0.0f))) return;
  const sf k = sf(1.0f) / m;
  const sf zs = z * k, xs = k * x;
  const sf r = sf(1.0f) / sqrt_ss(xs * xs + zs * zs);
  z = zs * r;
  x = xs * r;
}

}  // namespace

bool TransitionWallRunInnerCorner(const InnerCornerInput& in, const Vec3& N, const Vec3& V, float runDist,
                                  InnerCornerCalls& c) {
  Vec3 point{}, n2{};
  uint32_t handle = 0;
  if (!c.LaneFan(&point, &n2, &handle)) return false;
  const double now = c.Now();
  if (!(now >= in.until)) {
    const sf d = (sf(n2.y) * sf(in.lastNormal.y) + sf(n2.x) * sf(in.lastNormal.x)) + sf(n2.z) * sf(in.lastNormal.z);
    if (d > sf(0.85f)) return false;
  }
  const sf nn = (sf(n2.y) * sf(N.y) + sf(n2.x) * sf(N.x)) + sf(n2.z) * sf(N.z);
  if (fabs_bits(nn) > sf(0.69f)) return false;

  // Along the wall toward the corner: the wall tangent (N.z, 0, -N.x), the way to the fan's point projected on it.
  const sf dz = sf(point.z) - sf(in.pos.z), dx = sf(point.x) - sf(in.pos.x);
  sf tx = N.z, tz = -sf(N.x);
  Norm2(tx, tz);
  const sf s1 = tx * dx + tz * dz;
  const sf len = tz * tz + tx * tx;
  const sf k = sf(1e-15f) < fabs_bits(len) ? s1 / len : sf(0.0f);
  sf px = tx * k, pz = tz * k;
  Norm2(px, pz);
  const Vec3& C = in.f76c;
  const sf dc = (px * sf(C.x) + sf(0.0f) * sf(C.y)) + pz * sf(C.z);
  const sf dv = (px * sf(V.x) + sf(0.0f) * sf(V.y)) + pz * sf(V.z);
  const sf cn = (sf(C.x) * sf(N.x) + sf(C.y) * sf(N.y)) + sf(C.z) * sf(N.z);
  const sf lim = (fmin_sse(fmax_sse((cn - sf(-0.9f)) * sf(FloatFromBits(0x3fd55556)), sf(0.0f)), sf(1.0f)) + sf(1.0f)) *
                 sf(0.75f);
  if (fabs_bits(s1) > lim) return false;
  if (!(dv >= sf(-0.05f))) return false;

  bool sharp;
  if (sf(V.y) > sf(0.75f)) {
    if (!(dc >= sf(0.8f))) return false;
    sharp = true;
  } else {
    if (!(fmax_sse(cn, dc) >= sf(-0.1f))) return false;
    if (sf(runDist) >= sf(12.0f)) {
      sharp = !(cn >= sf(-0.5f));
    } else {
      // Is the corner open 16 m out along the normal (or 2 m short of what the first ray meets past 10 m)?
      bool open = false;
      c.RayBegin();
      const Vec3 p0{in.pos.x, float(sf(in.pos.y) + sf(1.0f)), in.pos.z};
      const Vec3 p1{float(sf(16.0f) * sf(N.x) + sf(in.pos.x)),
                    float((sf(16.0f) * sf(N.y) + sf(in.pos.y)) + sf(1.0f)),
                    float(sf(16.0f) * sf(N.z) + sf(in.pos.z))};
      Vec3 hp;
      sf t = 16.0f;
      bool far = true;
      if (c.Ray(p0, p1, &hp)) {
        t = ((sf(hp.x) - sf(p0.x)) * sf(N.x) + (sf(hp.y) - sf(p0.y)) * sf(N.y)) + (sf(hp.z) - sf(p0.z)) * sf(N.z);
        far = t > sf(10.0f);
      }
      if (far) {
        const sf t2 = t - sf(2.0f);
        const Vec3 q{float(t2 * sf(N.x) + sf(p0.x)), float(sf(p0.y) + t2 * sf(N.y)), float(sf(p0.z) + t2 * sf(N.z))};
        const Vec3 r{float(sf(q.x) - sf(4.0f) * sf(n2.x)), float(sf(q.y) - sf(4.0f) * sf(n2.y)),
                     float(sf(q.z) - sf(4.0f) * sf(n2.z))};
        open = !c.Ray(q, r, nullptr);
      }
      c.RayEnd();
      sharp = (open ? sf(-0.5f) : sf(0.65f)) > cn;
    }
  }

  sf angle = c.WallRunAngle();
  if (sharp) {
    const sf side = sf(n2.x) * sf(N.z) - sf(n2.z) * sf(N.x);
    angle = side > sf(0.0f) ? fmin_sse(fmax_sse(angle, sf(FloatFromBits(0x3f004189))), sf(1.0f))
                            : fmin_sse(fmax_sse(angle, sf(0.0f)), sf(FloatFromBits(0x3eff7cee)));
  }
  // The direction of travel turned from the old wall onto the new one, flattened onto it.
  const Quat qt = QuatFromTo(-N, -n2);
  const Vec3 u = Rotate(V, qt);
  const sf kk = (sf(u.y) * sf(n2.y) + sf(u.x) * sf(n2.x)) + sf(u.z) * sf(n2.z);
  Vec3 up = Norm({float(sf(u.x) - kk * sf(n2.x)), float(sf(u.y) - kk * sf(n2.y)), float(sf(u.z) - kk * sf(n2.z))});
  uint32_t anim = 0xed140f5d;
  if (sharp) {
    up = {0.0f, 1.0f, 0.0f};
    anim = 0x4321ca74;
    c.CameraCornerReset();
  }
  c.SetLast(N, now + 0.6);
  return c.Request({point, n2, handle, up, anim, float(angle)});
}

void SwingCamCornerReset(camera::SwingCam& m) {
  m.air_from = m.air_dir;
  m.base_from = m.base;
  m.air_t = 0.0f;
  m.base_w = 0.0f;
  m.base_w_vel = 0.0f;
}

}  // namespace msm2::wallrun
