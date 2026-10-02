// Camera system activation of the follow camera: FollowCameraMover vf12 0x999960 -> LookCameraMover vf12 0x3344360.
#include <stdexcept>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;
namespace {

// The vucomiss-against-zero chain: NaN components count as zero.
bool NonZero(const Vec3& v) {
  auto nz = [](float x) { return x < 0.0f || x > 0.0f; };
  return nz(v.x) || nz(v.y) || nz(v.z);
}

Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

// Forward row 2 of m; within 0.995 of straight down (or NaN) / up, the level forward pitched to pitch_max /
// pitch_min about the level side.
Vec3 ViewDir(const FollowCameraMover& mv, const Mat4& m) {
  const Vec3 fwd = Row(m, 2);
  if (fwd.y >= F(0xbf7eb852) && !(fwd.y > F(0x3f7eb852))) return fwd;
  const bool down = !(fwd.y >= F(0xbf7eb852));
  Vec3 d = Norm({m.r[1].x, 0.0f, m.r[1].z});
  if (!down) d = -d;
  const Vec3 axis = Norm({m.r[0].x, 0.0f, m.r[0].z});
  return Rotate(d, AxisAngle(axis, down ? mv.pitch_max : mv.pitch_min));
}

}  // namespace

void FollowCameraMover_Activate(FollowCameraMover& mv, const MoverActivateGame& g, MoverActivateCalls& calls) {
  const float zero = 0.0f, one = F(0x3f800000);
  const bool keepView = !g.prev || (g.flags & 2);
  const bool aimActor = g.flags & 0x10;
  const bool blendIn = g.blend > zero && !aimActor && !(F(0x38d1b717) >= g.time) && !(g.flags & 1);
  const bool look = NonZero(g.look);

  if (aimActor) mv.aim_dir = Row(g.actor_mat, 2);
  if (!(g.flags & 0x2000)) {
    if (!aimActor) mv.basis = {{{one, zero, zero}, {zero, one, zero}, {zero, zero, one}}};
    if ((g.flags & 0x800) && g.target) mv.basis = {{Row(g.target_mat, 0), Row(g.target_mat, 1), Row(g.target_mat, 2)}};
  }
  const bool aimDir = NonZero(mv.aim_dir);
  bool aimPt = NonZero(mv.aim_pt);

  Vec3 d{zero, zero, one};
  if (look && g.target) {
    const Vec3 p = calls.pivot();
    sf x = sf(g.look.x) - p.x, y = sf(g.look.y) - p.y, z = sf(g.look.z) - p.z;
    const sf m = fmax_sse(fabs_bits(float(x)), fmax_sse(fabs_bits(float(z)), fabs_bits(float(y))));
    if (m > sf(zero)) {
      const sf k = sf(one) / m;
      x = k * x;
      z = z * k;
      y = y * k;
      const sf r = sf(one) / sqrt_ss((x * x + y * y) + z * z);
      z = z * r;
      y = y * r;
      x = x * r;
    }
    d = {float(x), float(y), float(z)};
    aimPt = true;
    mv.aim_pt = g.look;
  } else if (aimDir) {
    d = mv.aim_dir;
    aimPt = false;
    mv.aim_dir = mv.aim_pt = {zero, zero, zero};
  } else if (!keepView) {
    d = ViewDir(mv, (g.flags & 1) ? g.system_mat : g.prev_mat);
  } else if (g.target) {
    const float pitch = float(sf(calls.defaultPitch()) * F(0x3c8efa35));
    d = Rotate(Row(g.target_mat, 2), AxisAngle(Row(g.target_mat, 0), pitch));
  }

  const Vec3 b0 = mv.basis.r[0], b1 = mv.basis.r[1], b2 = mv.basis.r[2];
  const sf lx = (sf(b0.y) * d.y + sf(d.x) * b0.x) + sf(d.z) * b0.z;
  const sf ly = (sf(b1.y) * d.y + sf(d.x) * b1.x) + sf(d.z) * b1.z;
  const sf lz = (sf(b2.y) * d.y + sf(d.x) * b2.x) + sf(d.z) * b2.z;
  if (!blendIn) {
    mv.yaw = Atan2(float(lx), float(lz));
    const sf m = fmax_sse(fabs_bits(float(lx)), fabs_bits(float(lz)));
    const sf k = sf(one) / m;
    const sf a = lz * k, b = lx * k;
    const sf len = m * sqrt_ss(b * b + a * a);
    mv.pitch = float(-sf(Atan2(float(ly), sf(zero) < m ? float(len) : zero)));
  }

  mv.turn_vx = mv.turn_vy = zero;
  mv.turn_acc = zero;
  if (!aimDir && !keepView && g.prev_mover) {
    mv.turn_vx = g.prev_mover->turn_vx;
    mv.turn_vy = g.prev_mover->turn_vy;
  }
  calls.reset(g.prev_own);
  if (aimPt && g.target) throw std::runtime_error("FollowCameraMover_Activate: look-at solve (0x3344b52) not ported");
  if (!blendIn) calls.snap();

  if (!(g.flags & 0x2000) && !aimActor) mv.up = {zero, one, zero};
}

}  // namespace msm2::camera
