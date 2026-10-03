#include "msm2/webline_cone.h"

namespace msm2::webline {
namespace {

float F(uint32_t u) { return __builtin_bit_cast(float, u); }
const sf zero = 0.0f, one = 1.0f, tiny = F(0x26901d7d);
const Mat4 identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
bool Zero(const Vec3& v) { return !(v.x < 0 || v.x > 0 || v.y < 0 || v.y > 0 || v.z < 0 || v.z > 0); }
Vec3 Sub(const Vec3& a, const Vec3& b) {
  return {float(sf(a.x) - b.x), float(sf(a.y) - b.y), float(sf(a.z) - b.z)};
}
Vec3 Neg(const Vec3& v) {
  return {F(__builtin_bit_cast(uint32_t, v.x) ^ 0x80000000u),
          F(__builtin_bit_cast(uint32_t, v.y) ^ 0x80000000u),
          F(__builtin_bit_cast(uint32_t, v.z) ^ 0x80000000u)};
}
Vec3 Along(const Vec3& p, sf s, const Vec3& v) {
  return {float(s * v.x + p.x), float(s * v.y + p.y), float(s * v.z + p.z)};
}
// 0xab3520's inline robust length. The state-3 entity-facing path uses X first instead.
float Length(const Vec3& v, bool xFirst = false) {
  const sf zy = fmax_sse(fabs_bits(v.z), fabs_bits(v.y));
  const sf m = xFirst ? fmax_sse(fabs_bits(v.x), zy) : fmax_sse(zy, fabs_bits(v.x));
  const sf s = one / m, x = s * v.x, y = s * v.y, z = s * v.z;
  const sf xy = xFirst ? x * x + y * y : y * y + x * x;
  const sf len = (xFirst ? m * sqrt_ss(xy + z * z) : sqrt_ss(xy + z * z) * m);
  return float(zero < m ? len : zero);
}
// State 2 normalizes and keeps the length in one pass; its max/sum operands differ from Normalize.
Vec3 SweepDirection(const Vec3& v, sf* length) {
  const sf m = fmax_sse(fabs_bits(v.x), fmax_sse(fabs_bits(v.z), fabs_bits(v.y)));
  if (!(m > zero)) { *length = zero; return v; }
  const sf s = one / m, x = s * v.x, y = s * v.y, z = s * v.z;
  const sf n = sqrt_ss((x * x + y * y) + z * z), k = one / n;
  *length = n * m;
  return {float(k * x), float(k * y), float(k * z)};
}
// Captured point and normal through the inverse entity/joint matrix (0xab39a0 state 3).
Vec3 Point(const Vec3& p, const Mat4& m) {
  return {float((sf(p.y) * m.r[1].x + sf(p.x) * m.r[0].x) + (sf(p.z) * m.r[2].x + m.r[3].x)),
          float((sf(p.y) * m.r[1].y + sf(p.x) * m.r[0].y) + (sf(p.z) * m.r[2].y + m.r[3].y)),
          float((sf(p.y) * m.r[1].z + sf(p.x) * m.r[0].z) + (sf(p.z) * m.r[2].z + m.r[3].z))};
}
Vec3 Vector(const Vec3& p, const Mat4& m) {
  return {float((sf(m.r[0].x) * p.x + sf(m.r[1].x) * p.y) + sf(m.r[2].x) * p.z),
          float((sf(m.r[0].y) * p.x + sf(m.r[1].y) * p.y) + sf(m.r[2].y) * p.z),
          float((sf(m.r[0].z) * p.x + sf(m.r[1].z) * p.y) + sf(m.r[2].z) * p.z)};
}
// State 6's local leg point: (x*r0 + y*r1) + (z*r2 + translation).
Vec3 LegPoint(const Vec3& p, const Mat4& m) {
  return {float((sf(p.x) * m.r[0].x + sf(p.y) * m.r[1].x) + (sf(p.z) * m.r[2].x + m.r[3].x)),
          float((sf(p.x) * m.r[0].y + sf(p.y) * m.r[1].y) + (sf(p.z) * m.r[2].y + m.r[3].y)),
          float((sf(p.x) * m.r[0].z + sf(p.y) * m.r[1].z) + (sf(p.z) * m.r[2].z + m.r[3].z))};
}
Mat4 LegFrame(Mat4 frame, const Vec3& point, float width) {
  frame.r[3] = {point.x, point.y, point.z, 1};
  return EndConeScale(frame, {width, width, 1});
}

}  // namespace

ConeQuery EndConeQuery(const RopeManager& m, const Rope& r, ConeCalls& c) {
  ConeQuery q;
  if (r.f984 == 1 && c.Entity(r.far_entity)) {
    q.entities[q.count++] = r.far_entity;
    q.flag1 = true;
    return q;
  }
  q.mask8 = r.f984 == 2;
  q.entities[q.count++] = c.Owner(m);
  if (c.Entity(r.f834)) q.entities[q.count++] = r.f834;
  q.enabled = !(r.flags & 0x10);
  return q;
}

int32_t EndConeHit(const Rope& r, uint64_t result, ConeCalls& c) {
  if (!result) return -1;
  const int32_t n = c.HitCount(result);
  if (r.f984 != 2) return n > 0 ? 0 : -1;
  for (int32_t i = 0; i < n; i++)
    if (!c.Hit(result, i).excluded) return i;
  return -1;
}

Mat4 EndConeScale(const Mat4& in, const Vec3& scale) {
  Mat4 out = in;
  const float s[3] = {scale.x, scale.y, scale.z};
  for (int i = 0; i < 3; i++) {
    const sf x = in.r[i].x, y = in.r[i].y, z = in.r[i].z;
    const sf d = (x * x + y * y) + z * z, k = sf(s[i]) / sqrt_ss(d);
    out.r[i].x = float(d < tiny ? sf(s[i]) : x * k);
    out.r[i].y = float(d < tiny ? zero : y * k);
    out.r[i].z = float(d < tiny ? zero : z * k);
  }
  return out;
}

void EndConeJointFrame(Mat4* joint, uint16_t descendants, const Mat4& model, const Mat4& world) {
  const Mat4 inverseModel = InverseAffine(model), inverseJoint = InverseAffine(*joint);
  const Mat4 delta = Mul(Mul(inverseJoint, world), inverseModel);
  for (uint32_t i = 0; i <= descendants; i++) joint[i] = Mul(joint[i], delta);
}

void EndConeFrame(const RopeManager& m, Rope& r, ConeCalls& c) {
  const Mat4 tip = Mul(c.Joint(r.splat, ConeTipJoint), c.ModelFrame(r.splat));
  const Vec3 tipPos = Pos(tip), delta = Sub(r.pts[0], tipPos);
  Vec3 dir = Norm(delta);
  if (r.user & 8) {
    dir = {tip.r[2].x, tip.r[2].y, tip.r[2].z};
  } else if (uint32_t(r.count) >= 2 && !(r.user & 0x80)) {
    if (Dist(r.pts[r.count - 2], r.pts[r.count - 1]) > sf(F(0x3ca3d70a)))
      dir = Norm(Sub(r.pts[r.count - 2], r.pts[r.count - 1]));
  }
  const RopeConfig& cfg = c.Config(r.cfg);
  const sf t = fmin_sse(fmax_sse(sf(r.splat_rand) + r.splat_rand, 0), 1);
  const sf size = fmin_sse((sf(cfg.splat_length_max) - cfg.splat_length_min) * t + cfg.splat_length_min,
                         sf(Length(delta)) * sf(0.25f));
  r.splat_size = float(size);
  if (r.f932 && cfg.splat_follow) {
    c.Place(r.splat, BasisFromDirPos(c.FarEnd(r), dir, m.up));
    r.far_end = Along(Pos(c.ModelFrame(r.splat)), size, dir);
  } else {
    const sf dot = (sf(dir.y) * r.cap_normal.y + sf(dir.x) * r.cap_normal.x) + sf(dir.z) * r.cap_normal.z;
    const sf t2 = fmin_sse(fmax_sse((dot - sf(F(0x3e99999a))) * sf(F(0x3fd55556)), 0), 1);
    const Vec3 bent = SlerpDir(r.cap_normal, dir, float(t2 * sf(0.25f) + sf(0.75f)));
    r.far_end = Along(tipPos, size, bent);
  }
  if (!(r.user & 0x80)) {
    const Mat4 base = BasisFromDirPos(r.far_end, dir, m.up);
    c.JointFrame(r.splat, ConeBaseJoint, base);
    c.JointFrame(r.splat, 0x21b6095e, base);
  }
}

void UpdateEndCone(RopeManager& m, Rope& r, ConeCalls& c) {
  if (!r.splat_state || !c.Model(r.splat)) return;
  const RopeConfig& cfg = c.Config(r.cfg);
  if (r.splat_state == 2) {
    const Vec3 far = c.FarEnd(r), delta = Sub(r.pts[0], far);
    Vec3 dir;
    sf length = zero;
    if ((r.flags & 0x10) && !Zero(r.cap_normal)) {
      dir = r.cap_normal;
    } else {
      dir = SweepDirection(delta, &length);
    }
    sf reach = r.f984 == 0 ? sf(F(0x3e99999a)) : sf(2.0f);
    if ((r.user & 2) && (r.f984 & ~2u) == 0) reach = length;
    const Vec3 a = {float(reach * dir.x + far.x), float(reach * dir.y + far.y), float(sf(dir.z) * reach + far.z)};
    const Vec3 b = {float(sf(far.x) - sf(2.0f) * dir.x), float(sf(far.y) - sf(2.0f) * dir.y),
                    float(sf(far.z) - sf(dir.z) * sf(2.0f))};
    if (r.user & 0x40) {
      Vec3 aim = Norm(Sub(r.pts[0], c.FarEnd(r)));
      if (!c.Entity(r.entity) && !Zero(r.cap_normal)) aim = r.cap_normal;
      c.Place(r.splat, BasisFromDirPos(c.FarEnd(r), aim, m.up));
      EndConeFrame(m, r, c);
    }
    r.rays[0] = c.Sweep(EndConeQuery(m, r, c), a, b, F(0x3dcccccd));
    r.splat_state = 3;
  } else if (r.splat_state == 3) {
    if (c.Ready(r.rays[0])) {
      const uint64_t result = c.Result(&r.rays[0]);
      const int32_t index = EndConeHit(r, result, c);
      Mat4 inv = identity;
      if (result && index >= 0) {
        const ConeHit hit = c.Hit(result, index);
        r.captured = 1;
        r.cap_world = hit.point;
        r.cap_joint = hit.joint;
        r.f92c = hit.shape;
        r.f8d8 = hit.reference;
        r.entity = hit.entity;
        if (c.Entity(hit.entity)) {
          if (hit.joint >= 0) {
            r.cap_local = hit.local;
            Mat4 joint;
            if (c.EntityJoint(hit.entity, hit.joint, &joint)) inv = Inverse(joint);
          } else {
            inv = Inverse(c.EntityFrame(hit.entity));
            r.cap_local = Point(r.cap_world, inv);
          }
        }
      } else {
        r.cap_world = c.FarEnd(r);
        r.f92c = 0;
      }
      r.cap_normal = result && !r.f932 ? c.Hit(result, index).normal : Norm(Sub(r.pts[0], c.FarEnd(r)));
      r.cap_nlocal = Vector(r.cap_normal, inv);
    }
    if ((r.user & 4) && c.Entity(r.entity)) c.Retain(m, r.entity);
    if (!(r.flags & 0x10) && !(r.flags2 & 2)) {
      const sf u = sf(float(uint64_t(c.Random() >> 8))) * sf(F(0x33800001));
      r.splat_rand = float(u * (sf(cfg.splat_max) - cfg.splat_min) + cfg.splat_min);
      c.Impact(m, r, BasisFromDirPos(r.cap_world, r.cap_normal, m.up));
    }
    const Vec3 far = c.FarEnd(r);
    Vec3 dir = Norm(Sub(r.pts[0], far));
    if (!c.Entity(r.entity) && !Zero(r.cap_normal)) dir = r.cap_normal;
    if (cfg.splat_entity_forward && c.Entity(r.entity)) dir = Neg(c.EntityForward(r.entity));
    const Mat4 frame = BasisFromDirPos(far, dir, m.up);
    c.Place(r.splat, frame);
    if (r.f932) {
      r.splat_state = (r.flags & 0x10) && !(c.ModelFlags(r.splat) & 0x1e0) ? 6 : 5;
      EndConeFrame(m, r, c);
    } else {
      EndConeFrame(m, r, c);
      Vec3 base = Pos(Mul(c.Joint(r.splat, ConeBaseJoint), c.ModelFrame(r.splat)));
      const Vec3 tip = Pos(Mul(c.Joint(r.splat, ConeTipJoint), c.ModelFrame(r.splat)));
      if (cfg.splat_entity_forward && c.Entity(r.entity)) {
        const sf length = Length(Sub(tip, base), true);
        const Vec3 forward = c.EntityForward(r.entity);
        base = {float(sf(tip.x) - sf(forward.x) * length), float(sf(tip.y) - sf(forward.y) * length),
                float(sf(tip.z) - sf(forward.z) * length)};
      }
      const Vec3 offsets[4] = {m.up, Neg(m.up), {1, 0, 0}, {-1, 0, 0}};
      const ConeQuery query = EndConeQuery(m, r, c);
      const sf reach = r.kind == 3 ? one : sf(3.0f);
      for (int i = 0; i < 4; i++) {
        const sf x = sf(r.splat_rand) * offsets[i].x, y = sf(r.splat_rand) * offsets[i].y, z = sf(r.splat_rand) * offsets[i].z;
        const Vec3 d = {
            float((x * frame.r[0].x + z * frame.r[2].x) + (y * frame.r[1].x + (sf(tip.x) - base.x))),
            float((x * frame.r[0].y + z * frame.r[2].y) + (y * frame.r[1].y + (sf(tip.y) - base.y))),
            float((x * frame.r[0].z + z * frame.r[2].z) + (y * frame.r[1].z + (sf(tip.z) - base.z)))};
        const sf len2 = (sf(d.x) * d.x + sf(d.y) * d.y) + sf(d.z) * d.z, k = reach / sqrt_ss(len2);
        const Vec3 end = {float((len2 < tiny ? reach : sf(d.x) * k) + base.x),
                          float((len2 < tiny ? zero : sf(d.y) * k) + base.y),
                          float((len2 < tiny ? zero : sf(d.z) * k) + base.z)};
        r.rays[i] = c.Ray(query, base, end);
      }
      r.splat_state = 4;
    }
  } else if (r.splat_state == 4) {
    c.Move(r.splat, c.FarEnd(r));
    EndConeFrame(m, r, c);
    const Vec3 tip = Pos(Mul(c.Joint(r.splat, ConeTipJoint), c.ModelFrame(r.splat)));
    for (int i = 0; i < 4; i++) {
      Mat4 leg = Mul(c.Joint(r.splat, ConeLegJoints[i]), c.ModelFrame(r.splat));
      const uint64_t result = c.Result(&r.rays[i]);
      const int32_t index = EndConeHit(r, result, c);
      if (result && index >= 0) {
        const ConeHit hit = c.Hit(result, index);
        if ((r.user & 0x100) && r.far_joint) {
          r.f944[i] = -1;
          r.leg_local[i] = {};
        } else if (c.Entity(hit.entity) && hit.entity == r.entity && hit.joint >= 0) {
          r.f944[i] = hit.joint;
          r.leg_local[i] = hit.local;
        }
        c.JointFrame(r.splat, ConeLegJoints[i], LegFrame(leg, hit.point, cfg.splat_leg_width));
      } else if (!c.Entity(r.entity)) {
        leg.r[3] = {tip.x, tip.y, tip.z, 1};
        c.JointFrame(r.splat, ConeLegJoints[i], leg);
      }
    }
    r.splat_state = 5;
  } else if (r.splat_state == 5) {
    if (!(r.flags & 8)) {
      r.splat_state = 6;
      if (c.ModelFlags(r.splat) & 0x1e0) c.Freeze(r.splat);
    } else {
      c.Move(r.splat, c.FarEnd(r));
      EndConeFrame(m, r, c);
    }
  }
  if (r.splat_state == 6) {
    c.Move(r.splat, c.FarEnd(r));
    if (c.Entity(r.entity) && !r.f932) {
      for (int i = 0; i < 4; i++) {
        Mat4 joint;
        if (r.f944[i] != -1 && c.EntityJoint(r.entity, r.f944[i], &joint))
          c.JointFrame(r.splat, ConeLegJoints[i], LegFrame(identity, LegPoint(r.leg_local[i], joint), cfg.splat_leg_width));
      }
    }
    EndConeFrame(m, r, c);
  }
  c.Submit(r.splat);
}

}  // namespace msm2::webline
