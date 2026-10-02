// Hero graph facing request 0x28c8f30 with its root-motion helpers 0x28cbf10 and 0x28ccbe0.
#include "msm2/anim_facing.h"
#include "msm2/moving_surface.h"

namespace msm2::anim {
namespace {

Vec3 Row(const Vec4& r) { return {r.x, r.y, r.z}; }

// 0x28cbf10(graph, out, t1) with t1 = req +0x14 (left in xmm2 by the caller): the layer 0 clip's root rotation
// from its previous time to t1 (the clip's end when t1 is not above 0). False when t1 is before that time: out
// unwritten.
bool RootFrom(float t1, FacingWorld& w, Quat* q) {
  float t0 = 0.0f, end = 1.0f;
  if (const ClipClock* c = w.Clip()) {
    if (!(t1 > 0.0f)) t1 = c->duration;
    t0 = float(sf(c->duration) * c->prevPhase);
    end = t1;
    if (t1 < t0) return false;
  }
  *q = w.ClipRoot(t0, end);
  return true;
}

// The two inlined cross products of the forward F and the target D, (D.z F.y - D.y F.z, ...).
Vec3 Cross(const Vec3& f, const Vec3& d) {
  return {float(sf(d.z) * f.y - sf(d.y) * f.z), float(sf(f.z) * d.x - sf(d.z) * f.x),
          float(sf(d.y) * f.x - sf(f.y) * d.x)};
}

sf Clamp(sf v, sf m) { return fmin_sse(fmax_sse(v, -m), m); }

}  // namespace

bool RequestFacing(const wallrun::FacingRequest& r, Vec3* facing, FacingWorld& w) {
  const Mat4 A = w.ActorMatrix();
  const Vec3 F = Row(A.r[2]), U = Row(A.r[1]);
  const sf maxStep = sf(w.Dt()) * r.max_rate;
  const ClipClock* c = w.Clip();
  const sf t = c ? sf(c->duration) * c->phase : sf(0.0f);
  const float len = c ? c->duration : 0.0f;

  Quat R{};
  bool rootKnown = true;
  if (!(r.f14 >= len) || !w.RootHold())
    rootKnown = RootFrom(r.f14, w, &R);
  else
    R = w.RootToEnd();

  // The target off the actor's up, normalised.
  const sf du = (sf(r.dir.x) * U.x + sf(r.dir.y) * U.y) + sf(r.dir.z) * U.z;
  const sf ex = sf(r.dir.x) - du * U.x, ey = sf(r.dir.y) - du * U.y, ez = sf(r.dir.z) - du * U.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(ez), fabs_bits(ey)), fabs_bits(ex));
  Vec3 D = {float(ex), float(ey), float(ez)};
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf y = inv * ey, z = inv * ez, x = inv * ex;
    const sf il = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    D = {float(il * x), float(il * y), float(il * z)};
  }
  if (r.f1a && !(r.f14 >= len)) {
    const Quat q = w.ClipRoot(r.f14, FloatFromBits(0x7149f2ca));
    D = Rotate(D, {float(-sf(q.x)), float(-sf(q.y)), float(-sf(q.z)), q.w});
  }

  const Quat G = w.FrameRoot();
  Vec3 axisG, axisR;
  float angG, angR;
  QuatToAxisAngle(G, &axisG, &angG);
  QuatToAxisAngle(R, &axisR, &angR);
  const bool rootTurns = fabs_bits(angR) >= FloatFromBits(0x3a83126f);

  if (!(t >= sf(r.f10)) || t >= sf(r.f14)) {
    *facing = Rotate(F, G);
    return rootKnown && rootTurns;
  }

  sf ang = AngleBetweenUnnorm(F, D);
  const Vec3 n = Cross(F, D);
  if (rootTurns) {
    const Mat4 M = w.ActorTransform();
    Vec3 axis = {float((sf(axisG.y) * M.r[1].x + sf(axisG.x) * M.r[0].x) + sf(axisG.z) * M.r[2].x),
                 float((sf(axisG.y) * M.r[1].y + sf(axisG.x) * M.r[0].y) + sf(axisG.z) * M.r[2].y),
                 float((sf(axisG.y) * M.r[1].z + sf(axisG.x) * M.r[0].z) + sf(axisG.z) * M.r[2].z)};
    const sf side = (sf(n.x) * axis.x + sf(n.y) * axis.y) + sf(n.z) * axis.z;
    if (!(side >= FloatFromBits(0xb8d1b717))) {
      if (r.f18)
        axis = -axis;
      else
        ang = FloatFromBits(0x40c90fdb) - ang;
    }
    *facing = Rotate(F, AxisAngle(axis, float(Clamp(ang / angR * angG, maxStep))));
    return true;
  }

  *facing = D;
  if (r.f19) return false;
  const ClipClock* k = w.Clip();
  if (!k) return false;
  const Vec3 nn = Norm(n);
  const sf left = fmin_sse(sf(r.f14) / len, sf(1.0f)) - k->prevPhase;
  const sf ratio = left >= FloatFromBits(0x38d1b717) ? (sf(k->phase) - k->prevPhase) / left : sf(1.0f);
  const sf dot = (sf(nn.y) * U.y + sf(nn.x) * U.x) + sf(nn.z) * U.z;
  const sf sign = sf(0.0f) <= dot ? sf(1.0f) : sf(-1.0f);
  *facing = RotateAxisAngle(F, U, float(Clamp(sign * ang * ratio, maxStep)));
  return false;
}

launch::RootDelta RootToEnd(const launch::RootDelta& clip, const launch::RootDelta& pose,
                            const launch::RootDelta* step) {
  Mat4 C = QuatToMat4(clip.q), P = QuatToMat4(pose.q);
  C.r[3] = {clip.t.x, clip.t.y, clip.t.z, 1.0f};
  P.r[3] = {pose.t.x, pose.t.y, pose.t.z, 1.0f};
  const Mat4 M = Mul(C, InverseRigid(P));
  launch::RootDelta r{MatToQuat(Row(M.r[0]), Row(M.r[1]), Row(M.r[2])), Row(M.r[3])};
  if (step) {
    r.t = {step->t.x + r.t.x, step->t.y + r.t.y, step->t.z + r.t.z};
    r.q = surface::QuatMul(r.q, step->q);
  }
  return r;
}

}  // namespace msm2::anim
