// The hero camera's target: HeroCameraManager 0x1064220 with its source 0x1064e60 / 0x1063c60 / 0x105d2e0, and
// the source setter 0x1061090. Arithmetic in sf keeps the original's operand order (NaN propagation).
#include <cmath>

#include "camutil.h"
#include "msm2/camera_target.h"

namespace msm2::camera {
using detail::F;

namespace {

using S = sf;

float mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
float mn(float a, float b) { return a < b ? a : b; }  // vminss a, b
bool nonzero(float v) { return v < 0.0f || v > 0.0f; }  // vucomiss against 0, jne
bool finite(float v) { return (__builtin_bit_cast(uint32_t, v) & 0x7f800000u) != 0x7f800000u; }
Vec3 xyz(const Vec4& r) { return {r.x, r.y, r.z}; }

// v moved along `up` so that it is level with p along up: v + up * ((p - v).up / up.up), v when up.up <= 1e-15.
Vec3 Level(const Vec3& v, const Vec4& up, const Vec3& p, float vy) {
  const float l2 = float(S(up.y) * up.y + S(up.x) * up.x + S(up.z) * up.z);
  const float d = float((S(p.x) - v.x) * up.x + (S(p.y) - vy) * up.y + (S(p.z) - v.z) * up.z);
  const float s = F(0x26901d7d) < std::fabs(l2) ? float(S(d) / l2) : 0.0f;
  return {float(S(up.x) * s + v.x), float(S(up.y) * s + vy), float(S(up.z) * s + v.z)};
}
}  // namespace

Vec3 CameraTarget_Point(int mode, const Vec3& p, bool clamp_c, bool clamp_ground, bool skip_c, bool skip_ground,
                        const CameraTargetInputs& in) {
  const Mat4& m = in.actor;
  const Vec4 &r0 = m.r[0], &r1 = m.r[1], &r2 = m.r[2], &r3 = m.r[3];
  const float lift = F(0x40200000);  // .data 0x99e7660, read only
  const float lowC = float(S(r3.y) + in.height_c - lift), lowGround = float(S(r3.y) - std::fabs(in.height_ground));
  Vec3 o = xyz(r3);
  switch (mode) {
    case 0:
      o = Level(xyz(r3), r1, in.smooth_target, r3.y);
      break;
    case 1: {
      const float y = o.y;
      if (!skip_c) o.y = mn(lowC, o.y);
      if (!skip_ground) o.y = mn(mx(lowGround, o.y), y);
      break;
    }
    case 2: {
      const Vec3& l = in.anim;
      o = {float(S(l.x) * r0.x + S(l.y) * r1.x + S(l.z) * r2.x + r3.x),
           float(S(l.x) * r0.y + S(l.y) * r1.y + S(l.z) * r2.y + r3.y),
           float(S(l.x) * r0.z + S(l.y) * r1.z + S(l.z) * r2.z + r3.z)};
      break;
    }
    case 3:
    case 4: {
      const float y = p.y;
      o = p;
      if (mode == 4) o = Level(p, r1, in.smooth_target, y);
      if (clamp_c) o.y = mn(lowC, o.y);
      if (clamp_ground) o.y = mn(mx(lowGround, o.y), y);
      break;
    }
    case 5:
      o = p;
      break;
    default:
      break;
  }
  if (in.valid_b && in.lift) o.y = mx(float(S(in.point_b_y) + F(0x3e800000) - in.cam_height), o.y);
  return o;
}

void CameraTargetSource_Update(CameraTargetSource& s, const Vec3& up, float dt, const CameraTargetInputs& in,
                               CameraTargetWorld& w) {
  const float tiny = F(0x38d1b717), one = F(0x3f800000);
  if (dt > tiny && uint32_t(s.mode - 3) <= 1 && (s.flags & 1)) {
    s.a = w.riderPoint(s.a);
    s.b = w.riderPoint(s.b);
  }
  const uint8_t f = s.flags;
  const Vec3 a = CameraTarget_Point(s.mode, s.a, f >> 1 & 1, f >> 2 & 1, f >> 5 & 1, f >> 7, in);
  Vec3 b = CameraTarget_Point(s.mode_b, s.b, f >> 3 & 1, f >> 4 & 1, f >> 6 & 1, s.flags2 & 1, in);
  if (s.flags2 & 4) {
    if (!(s.duration < s.time || s.duration > s.time)) {
      s.b_off = b - a;
      if (s.b_kind == 2) {
        const float l2 = float(S(up.x) * up.x + S(up.y) * up.y + S(up.z) * up.z);
        const float d = float(S(up.x) * s.b_off.x + S(up.y) * s.b_off.y + S(up.z) * s.b_off.z);
        const float k = F(0x26901d7d) < std::fabs(l2) ? float(S(d) / l2) : 0.0f;
        s.b_off = {float(S(up.x) * k), float(S(up.y) * k), float(S(up.z) * k)};
      }
    }
    b = a + s.b_off;
    s.b = b;
  }
  if (s.time > dt || !(dt >= 0.0f)) {
    s.time = float(S(s.time) - dt);
  } else {
    s.time = 0.0f;
    s.duration = 0.0f;
    s.flags2 &= 0xfb;
    s.b_kind = 0;
  }
  const float d = s.duration;
  if (d > tiny) {
    const float t = s.time;
    float k = mn(mx(float((S(t) - d) / -S(d)), 0.0f), one);
    if (t == 0.0f) k = one;
    const S e = (S(one) - Cos(float(S(k) * F(0x40490fdb)))) * F(0x3f000000);
    s.out = {float((S(a.x) - b.x) * e + b.x), float((S(a.y) - b.y) * e + b.y), float((S(a.z) - b.z) * e + b.z)};
  } else {
    s.out = a;
  }
}

void CameraTargetSource_Begin(HeroCameraTarget& t, const CameraTargetInputs& in) {
  CameraTargetSource& s = t.src;
  const CameraTargetSource& p = t.prev;
  if (p.mode != s.mode || (s.flags2 & 2)) {
    int32_t kind;
    if ((s.flags2 & 2) && s.b_kind_req != 0)
      kind = s.b_kind_req;
    else if (s.b_kind == 1 || uint32_t(p.mode - 2) <= 2)
      kind = 1;
    else
      kind = uint32_t(s.mode - 2) <= 2 ? 1 : 2;
    s.b_kind = kind;
    float x;
    if (s.duration > 0.0f) {
      if (s.duration_req >= 0.0f) {
        x = s.duration_req;
        s.time = x;
      } else {
        x = s.time;
      }
    } else {
      x = mx(s.duration_req, 0.0f);
      s.time = x;
    }
    const uint8_t pf = p.flags;
    s.mode_b = 5;
    s.duration_req = F(0xbf800000);
    s.duration = x;
    s.b = p.out;
    s.b_kind_req = 0;
    s.flags = uint8_t((s.flags & ~0x58) | (pf << 2 & 0x18) | (pf << 1 & 0x40));
    s.flags2 = uint8_t(((s.flags2 | 4) & 0xfc) | (pf >> 7));
  }
  if (s.mode != 0 && uint32_t(s.release - 3) <= 1 && !(0.0f > in.contact_time)) {
    s.flags &= 0x5f;
    s.mode = 0;
    s.release = 2;
  }
}

void HeroCameraTarget_Update(HeroCameraTarget& t, HeroCameraTargetYaw& y, CameraTargetManual& c, float dt,
                             const CameraTargetInputs& in, CameraTargetWorld& w) {
  const float one = F(0x3f800000), tiny = F(0x38d1b717);
  CameraTargetSource_Begin(t, in);
  CameraTargetSource_Update(t.src, xyz(c.mat.r[1]), dt, in, w);
  if (t.delay > dt || !(dt >= 0.0f)) {
    t.delay = float(S(t.delay) - dt);
  } else {
    t.delay = 0.0f;
    t.w = ProfileStep(t.w, one, &t.w_vel, t.w_acc, t.w_dec, t.w_vmax, dt, 0.0f, nullptr);
  }
  t.from = w.cameraSurfacePoint(t.from);

  auto big = [&](float v) { return std::fabs(v) > tiny; };
  if (big(t.off.x) || big(t.off.y) || big(t.off.z) || big(t.off_to.x) || big(t.off_to.y) || big(t.off_to.z)) {
    if (!t.off_local && t.off_platform) {
      t.off_to = Rotate(t.off_to, in.surface_rot);
      t.off = Rotate(t.off_to, in.surface_rot);
    }
    t.off = ExpLerpV(t.off, t.off_to, F(0xc0a00000), dt);
  }

  c.mat = in.actor;
  c.up = xyz(c.mat.r[1]);
  const float k = t.w;
  const Vec3 l{float((S(t.src.out.x) - t.from.x) * k + t.from.x), float((S(t.src.out.y) - t.from.y) * k + t.from.y),
               float((S(t.src.out.z) - t.from.z) * k + t.from.z)};
  Vec3 o = t.off;
  if (t.off_local) {
    const Vec4 &r0 = c.mat.r[0], &r1 = c.mat.r[1], &r2 = c.mat.r[2];
    const Vec3& v = t.off;
    o = {float(S(v.y) * r1.x + S(v.x) * r0.x + S(v.z) * r2.x), float(S(v.x) * r0.y + S(v.y) * r1.y + S(v.z) * r2.y),
         float(S(v.x) * r0.z + S(v.y) * r1.z + S(v.z) * r2.z)};
  }
  c.mat.r[3] = {float(S(o.x) + l.x), float(S(o.y) + l.y), float(S(l.z) + o.z), one};
  c.surface_vel = in.surface_vel_ovr_on ? in.surface_vel_ovr : in.surface_vel;
  c.surface = in.surface;

  Vec3& q = t.push;
  if (nonzero(q.x) || nonzero(q.y) || nonzero(q.z)) {
    if (in.contact) {
      const Vec3& n = in.contact16c;
      const S d = S(n.x) * q.x + S(q.y) * n.y + S(q.z) * n.z;
      q = {float(S(q.x) - S(n.x) * d), float(S(q.y) - d * n.y), float(S(q.z) - S(n.z) * d)};
    }
    c.surface_vel = {float(S(dt) * q.x + c.surface_vel.x), float(S(dt) * q.y + c.surface_vel.y),
                     float(S(dt) * q.z + c.surface_vel.z)};
  }
  q = {};

  w.joint(c.mat);
  Vec3 v{};
  if (dt >= F(0x3a83126f)) {
    const S inv = S(one) / dt;
    v = {float((S(c.mat.r[3].x) - in.last_pos.x - c.surface_vel.x) * inv),
         float((S(c.mat.r[3].y) - in.last_pos.y - c.surface_vel.y) * inv),
         float((S(c.mat.r[3].z) - in.last_pos.z - c.surface_vel.z) * inv)};
  }
  c.vel = t.vel_ovr_on ? t.vel_ovr : v;

  if (in.no_turn) {
    c.turn = {0.0f, 0.0f, 0.0f, one};
  } else if (in.turn_ovr_on) {
    c.turn = in.turn_ovr;
  } else {
    c.turn = in.surface_rot;
    if (!in.no_yaw) {
      Vec3 axis;
      float ang;
      QuatToAxisAngle(in.surface_turn, &axis, &ang);
      const float a = detail::WrapAngle(float(S(0.0f <= axis.y ? one : F(0xbf800000)) * ang + y.yaw));
      y.yaw = a;
      if (y.on || std::fabs(a) > F(0x3db2b8c2)) {
        y.on = 1;
        const float r = SpringStep(a, 0.0f, &y.vel, F(0xbfe66666), F(0xc1000000), F(0x3fc90fdb), dt);
        const Quat qy = AxisAngle({0.0f, one, 0.0f}, float(S(y.yaw) - r));
        const Quat cq = c.turn;
        c.turn = {float(S(qy.w) * cq.x + S(qy.x) * cq.w - S(qy.y) * cq.z + S(qy.z) * cq.y),
                  float(S(qy.w) * cq.y + S(qy.x) * cq.z + S(qy.y) * cq.w - S(qy.z) * cq.x),
                  float(S(qy.w) * cq.z - S(qy.x) * cq.y + S(qy.y) * cq.x + S(qy.z) * cq.w),
                  float(S(qy.w) * cq.w - S(qy.x) * cq.x - S(qy.y) * cq.y - S(qy.z) * cq.z)};
        y.yaw = r;
        y.on = std::fabs(r) > F(0x3c0efa35);
      } else {
        y.on = 0;
      }
    }
  }
  c.f48[0] = in.f48[0];
  c.f48[1] = in.f48[1];
  t.prev = t.src;
}

void HeroCameraTarget_At(HeroCameraTarget& t, CameraTargetManual& c, int slot, const Vec3& p, uint32_t flags,
                         const CameraTargetInputs& in, CameraTargetWorld& w) {
  if (!finite(p.x) || !finite(p.y) || !finite(p.z) || slot != 0) return;
  t.src.a = p;
  t.src.flags = uint8_t((t.src.flags & ~7) | (~flags & 1) | (flags >> 3 & 1) << 1 | (flags >> 4 & 1) << 2);
  if (!(flags & 2)) CameraTargetSource_Update(t.src, xyz(c.mat.r[1]), 0.0f, in, w);
  if (flags & 4) {
    c.mat.r[3] = {p.x, p.y, p.z, F(0x3f800000)};
    c.vel = {};
  }
  if (flags & 0x20) w.blenderSnap();
}

Vec3 HeroCameraTarget_Offset(const HeroCameraTarget& t, const Mat4& m) {
  if (!t.off_local) return t.off;
  const Vec3& o = t.off;
  return {float((S(o.x) * m.r[0].x + S(o.y) * m.r[1].x) + S(o.z) * m.r[2].x),
          float((S(o.x) * m.r[0].y + S(o.y) * m.r[1].y) + S(o.z) * m.r[2].y),
          float((S(o.x) * m.r[0].z + S(o.y) * m.r[1].z) + S(o.z) * m.r[2].z)};
}

}  // namespace msm2::camera
