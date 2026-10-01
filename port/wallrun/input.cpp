// Wall run input 0x1429030.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

namespace {

Vec3 horizontal(const Vec3& v) { return Norm({v.x, 0.0f, v.z}); }

}  // namespace

void Input(WallRunMove& d, float dt, WallRunWorld& w) {
  bool held = w.ActionHeld(0x74465ea1);
  if (w.AssistActive()) held = w.AssistHeld();
  bool act = w.ActionHeld(0x5f911068);
  d.action_latch = d.action_latch && act;
  sf rel = held ? sf(0.0f) : sf(dt) + sf(d.release_time);
  d.release_time = float(rel);
  d.released = rel > sf(0.01f);
  d.stick_dir = w.StickWorld(&d.stick_mag, &d.stick_angle);
  sf q = w.InputQuery();
  sf m = fmax_sse(sf(d.stick_mag), q);
  if (held && m > sf(0.001f))
    d.timer238 = 0.0f;
  else if (sf(d.timer238) > sf(0.0001f))
    m = 1.0f;
  d.stick_mag = float(m);
  if (w.HasVolume() && sf(0.0001f) >= sf(d.timer238) && w.VolumeLimitsAngle()) {
    sf v = fmin_sse(fmax_sse(sf(w.VolumeStickFloor()), sf(0.0f)), sf(1.0f));
    if (v > sf(d.stick_mag)) d.stick_mag = float(v);
  }
  m = d.stick_mag;
  d.nostick_time = m >= sf(0.001f) ? 0.0f : float(sf(dt) + sf(d.nostick_time));
  if (d.anim.value == 4 || d.f42c) {
    d.backoff_time = 0.0f;
    d.backoff_ramp = 0.0f;
    d.steer_blocked = 0;
    return;
  }
  d.backoff_ramp = float(sf(dt) + sf(d.backoff_ramp));
  bool rev = false;
  float rt = 0.0f;
  if (d.reverse) {
    if (!(m >= sf(0.0001f))) {
      d.reverse = 0;
    } else {
      Vec3 v = sf(0.9f) >= sf(d.vel_dir.y) ? horizontal(d.vel_dir)
                                           : Vec3{-d.normal.x, -d.normal.y, -d.normal.z};
      sf dd = (sf(v.y) * sf(d.stick_dir.y) + sf(v.x) * sf(d.stick_dir.x)) + sf(v.z) * sf(d.stick_dir.z);
      rev = !(dd >= sf(-0.5f));
      d.reverse = rev;
      if (rev) rt = float(fmax_sse(sf(d.reverse_time) - sf(dt), sf(0.0f)));
    }
  }
  d.reverse_time = rt;
  if (!(sf(0.65f) > sf(d.vel_dir.y)) || rev || !(m > sf(0.1f))) {
    d.backoff_time = 0.0f;
    d.steer_blocked = 0;
    return;
  }
  Mat4 cam = w.CameraMatrix();
  Vec3 cf = horizontal({cam.r[2].x, cam.r[2].y, cam.r[2].z});
  const Vec3& n = d.normal;
  const Vec3& st = d.stick_dir;
  sf a = (sf(n.x) * sf(cf.x) + sf(n.y) * sf(cf.y)) + sf(n.z) * sf(cf.z);
  sf r = fmin_sse(sf(Ramp(float(a), -0.85f, -0.62f)), sf(Ramp(d.backoff_ramp, 0.2f, 0.5f)));
  sf b = (sf(st.x) * sf(n.x) + sf(st.y) * sf(n.y)) + sf(st.z) * sf(n.z);
  sf lim = b < sf(0.0f) ? sf(-0.57f) : sf(-0.75f);
  sf thr = r * (lim - sf(-0.8f)) - sf(0.8f);
  Vec3 v = horizontal(d.vel_dir);
  sf s = (sf(v.x) * sf(st.x) + sf(v.y) * sf(st.y)) + sf(v.z) * sf(st.z);
  CacheMarkup mk = w.BackOffMarkup();
  if ((!mk.found || mk.back_off) && (!(s >= thr) || d.steer_blocked)) {
    sf t = sf(dt) + sf(d.backoff_time);
    d.backoff_time = float(t);
    d.w274 = {-v.x, -v.y, -v.z};
    if (t > sf(0.1f)) {
      if (RequestAnim(d, 0x2cd84374, 0.0f, false, w)) {
        d.anim_hash = 0x2cd84374;
        d.f214 = 1;
        d.f215 = 1;
        d.f1f6 = 1;
        SetStateValue(d.anim, 4, w);
      }
    } else {
      Vec3 v2 = horizontal(d.vel_dir);
      d.stick_dir = v2;
      Mat4 c = w.CameraMatrix();
      Mat3 inv = Inverse(Mat3{{{c.r[0].x, c.r[0].y, c.r[0].z}, {c.r[1].x, c.r[1].y, c.r[1].z},
                               {c.r[2].x, c.r[2].y, c.r[2].z}}});
      sf x = (sf(v2.y) * sf(inv.r[1].x) + sf(v2.x) * sf(inv.r[0].x)) + sf(v2.z) * sf(inv.r[2].x);
      sf z = (sf(v2.y) * sf(inv.r[1].z) + sf(v2.x) * sf(inv.r[0].z)) + sf(v2.z) * sf(inv.r[2].z);
      d.stick_angle = Atan2(float(x), float(z));
    }
  }
  d.steer_blocked = 0;
}

}  // namespace msm2::wallrun
