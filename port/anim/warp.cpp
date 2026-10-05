// Hero graph warp request 0x28c7f70 with its split helper 0x28cdf70.
#include "msm2/anim_warp.h"

#include <stdexcept>

#include "msm2/camera.h"

namespace msm2::anim {
namespace {

Vec3 Row(const Vec4& r) { return {r.x, r.y, r.z}; }

// The request's 1e30 "unset" test: ucomiss + jne, so NaN counts as unset.
bool Set(float x) { return x < FloatFromBits(0x7149f2ca) || x > FloatFromBits(0x7149f2ca); }

Vec3 Scale(const Vec3& v, const Vec3& s) {
  return {float(sf(v.x) * s.x), float(sf(v.y) * s.y), float(sf(v.z) * s.z)};
}

// sqrt((y^2 + x^2) + z^2) of v / m times m, m its largest |component| ((z, y), x); 0 unless m > 0.
sf Length(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  const sf inv = sf(1.0f) / m;
  const sf a = inv * x, b = inv * y, c = inv * z;
  const sf l = sqrt_ss((b * b + a * a) + c * c) * m;
  return sf(0.0f) < m ? l : sf(0.0f);
}

// 0x28cdf70(graph, record, out, up) out +0x28 and +0x2c: the record's translation along up and off it.
struct Split {
  sf along, off;
};
Split SplitAlong(const Vec3& t, const Vec3& u) {
  const sf uu = (sf(u.x) * u.x + sf(u.y) * u.y) + sf(u.z) * u.z;
  const sf tu = (sf(u.x) * t.x + sf(u.y) * t.y) + sf(u.z) * t.z;
  const sf k = sf(FloatFromBits(0x26901d7d)) < fabs_bits(uu) ? tu / uu : sf(0.0f);
  return {fabs_bits(tu), Length(sf(t.x) - sf(u.x) * k, sf(t.y) - sf(u.y) * k, sf(t.z) - sf(u.z) * k)};
}

// 0x28cbf10(graph, out, t1) as in facing.cpp, with the translation. False when t1 is before the clip's previous
// time: out unwritten.
bool RemainingFrom(float t1, WarpWorld& w, launch::RootDelta* R) {
  const ClipClock* c = w.Clip();
  if (!c) {
    *R = w.ClipMotion(0.0f, 1.0f);
    return true;
  }
  const float end = t1 > 0.0f ? t1 : c->duration;
  const float t0 = float(sf(c->duration) * c->prevPhase);
  if (t0 > end) return false;
  *R = w.ClipMotion(t0, end);
  return true;
}

Vec3 Cross(const Vec3& f, const Vec3& d) {
  return {float(sf(d.z) * f.y - sf(d.y) * f.z), float(sf(f.z) * d.x - sf(d.z) * f.x),
          float(sf(d.y) * f.x - sf(f.y) * d.x)};
}

sf Clamp(sf v, sf m) { return fmin_sse(fmax_sse(v, -m), m); }

Quat Conj(const Quat& q) { return {float(-sf(q.x)), float(-sf(q.y)), float(-sf(q.z)), q.w}; }

}  // namespace

bool RequestWarp(const WarpRequest& r, Vec3* disp, Vec3* facing, float* speedRatio, WarpWorld& w) {
  const Mat4 X = w.ActorMatrix();
  const Vec3 U = Row(X.r[1]);
  const Vec3 F = Set(r.forward.x) ? r.forward : Row(X.r[2]);
  const Vec3 P = Set(r.from.x) ? r.from : Row(X.r[3]);
  const Vec3 S = r.scaled ? w.ActorScale() : Vec3{1.0f, 1.0f, 1.0f};

  launch::RootDelta G = w.FrameMotion();
  G.t = Scale(G.t, S);
  const Split frame = SplitAlong(G.t, U);
  const ClipClock* c = w.Clip();
  const sf t = c ? sf(c->duration) * c->phase : sf(0.0f);
  const float len = c ? c->duration : 0.0f;
  launch::RootDelta R{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
  const bool rootKnown = r.t1 >= len && w.RootHold() ? (R = w.MotionToEnd(), true) : RemainingFrom(r.t1, w, &R);
  R.t = Scale(R.t, S);
  const Split rem = SplitAlong(R.t, U);

  Vec3 axisG, axisR;
  float angG, angR;
  QuatToAxisAngle(G.q, &axisG, &angG);
  QuatToAxisAngle(R.q, &axisR, &angR);
  const bool rootTurns = fabs_bits(angR) >= FloatFromBits(0x3a83126f);

  if (!(t >= sf(r.t0)) || t >= sf(r.t1)) {
    const Vec3& g = G.t;
    *disp = {float((sf(g.x) * X.r[0].x + sf(g.y) * X.r[1].x) + sf(g.z) * X.r[2].x),
             float((sf(g.x) * X.r[0].y + sf(g.y) * X.r[1].y) + sf(g.z) * X.r[2].y),
             float((sf(g.x) * X.r[0].z + sf(g.y) * X.r[1].z) + sf(g.z) * X.r[2].z)};
    *facing = Rotate(F, G.q);
    if (speedRatio) *speedRatio = 1.0f;
    return rootKnown && rootTurns;
  }
  if (!rootKnown) throw std::logic_error("0x28c7f70: t1 before the clip's previous time in its window (0x28cbf10 writes nothing)");

  // The target direction off the actor's up, normalised.
  const sf du = (sf(U.x) * r.dir.x + sf(r.dir.y) * U.y) + sf(r.dir.z) * U.z;
  const sf ex0 = sf(r.dir.x) - sf(U.x) * du, ey0 = sf(r.dir.y) - du * U.y, ez0 = sf(r.dir.z) - du * U.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(ez0), fabs_bits(ey0)), fabs_bits(ex0));
  Vec3 D = {float(ex0), float(ey0), float(ez0)};
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf y = inv * ey0, z = inv * ez0, x = inv * ex0;
    const sf il = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    D = {float(il * x), float(il * y), float(il * z)};
  }

  Vec3 T = r.pos;
  if (r.afterWindow && !(r.t1 >= len)) {
    const launch::RootDelta Q = w.ClipMotion(r.t1, len);
    const Vec3 q = Scale(Q.t, S);
    const Mat3 X3{{Row(X.r[0]), Row(X.r[1]), Row(X.r[2])}};
    const Mat3 A = camera::MulMat3(X3, QuatToMat(Conj(w.ClipPose())));
    T = {float(sf(r.pos.x) - ((sf(q.y) * A.r[1].x + sf(q.x) * A.r[0].x) + sf(q.z) * A.r[2].x)),
         float(sf(r.pos.y) - ((sf(q.x) * A.r[0].y + sf(q.y) * A.r[1].y) + sf(q.z) * A.r[2].y)),
         float(sf(r.pos.z) - ((sf(q.x) * A.r[0].z + sf(q.y) * A.r[1].z) + sf(q.z) * A.r[2].z))};
    D = Rotate(D, Conj(Q.q));
  }

  // The error to the target, split along up.
  const sf ex = sf(T.x) - P.x, ey = sf(T.y) - P.y, ez = sf(T.z) - P.z;
  const sf uu = (sf(U.x) * U.x + sf(U.y) * U.y) + sf(U.z) * U.z;
  const sf eu = (sf(U.y) * ey + sf(U.x) * ex) + sf(U.z) * ez;
  const sf k = sf(FloatFromBits(0x26901d7d)) < fabs_bits(uu) ? eu / uu : sf(0.0f);
  const sf vx = sf(U.x) * k, vy = sf(U.y) * k, vz = sf(U.z) * k;
  const sf hx = ex - vx, hy = ey - vy, hz = ez - vz;
  const sf lh = Length(hx, hy, hz);
  const sf lv = fabs_bits((vy * U.y + vx * U.x) + vz * U.z);

  const sf dt = w.Dt();
  const sf maxStep = dt * r.maxSpeed, maxTurn = dt * r.maxTurn;
  const sf small = FloatFromBits(0x26901d7d);

  sf hstep = rem.off > sf(0.01f) ? lh / rem.off * frame.off : fmin_sse(dt * r.hRate, lh);
  hstep = fmin_sse(fmax_sse(hstep, sf(0.0f)), maxStep);
  const sf hq = (hx * hx + hy * hy) + hz * hz;
  const sf hs = hstep / sqrt_ss(hq);
  const bool hTiny = hq < small;
  const sf dhx = hTiny ? hstep : hx * hs, dhy = hTiny ? sf(0.0f) : hs * hy, dhz = hTiny ? sf(0.0f) : hs * hz;

  sf vstep = rem.along > sf(0.01f) ? lv / rem.along * frame.along : fmin_sse(dt * r.vRate, lv);
  vstep = fmin_sse(fmax_sse(vstep, sf(0.0f)), maxStep);
  const sf vq = (vx * vx + vy * vy) + vz * vz;
  const sf vs = vstep / sqrt_ss(vq);
  const bool vTiny = vq < small;
  *disp = {float((vTiny ? vstep : vs * vx) + dhx), float((vTiny ? sf(0.0f) : vs * vy) + dhy),
           float((vTiny ? sf(0.0f) : vs * vz) + dhz)};

  if (speedRatio) {
    const sf me = fmax_sse(fmax_sse(fabs_bits(ey), fabs_bits(ez)), fabs_bits(ex));
    const sf inv = sf(1.0f) / me;
    const sf a = inv * ex, b = inv * ey, cz = inv * ez;
    const sf le = sf(0.0f) < me ? sqrt_ss((b * b + a * a) + cz * cz) * me : sf(0.0f);
    if (le > sf(0.1f)) *speedRatio = float(Length(R.t.x, R.t.y, R.t.z) / le);
  }

  sf ang = AngleBetweenUnnorm(F, D);
  if (rootTurns) {
    const Mat4 M = w.ActorTransform();
    Vec3 axis = {float((sf(axisG.y) * M.r[1].x + sf(axisG.x) * M.r[0].x) + sf(axisG.z) * M.r[2].x),
                 float((sf(axisG.y) * M.r[1].y + sf(axisG.x) * M.r[0].y) + sf(axisG.z) * M.r[2].y),
                 float((sf(axisG.y) * M.r[1].z + sf(axisG.x) * M.r[0].z) + sf(axisG.z) * M.r[2].z)};
    const Vec3 n = Cross(F, D);
    const sf side = (sf(n.x) * axis.x + sf(n.y) * axis.y) + sf(n.z) * axis.z;
    if (!(side >= FloatFromBits(0xb8d1b717))) {
      if (r.flip)
        axis = -axis;
      else
        ang = FloatFromBits(0x40c90fdb) - ang;
    }
    *facing = Rotate(F, AxisAngle(axis, float(Clamp(ang / angR * angG, maxTurn))));
    return true;
  }

  *facing = D;
  if (r.keepDir) return false;
  const ClipClock* kc = w.Clip();
  if (!kc) return false;
  const Vec3 nn = Norm(Cross(F, D));
  const sf left = fmin_sse(sf(r.t1) / len, sf(1.0f)) - kc->prevPhase;
  const sf ratio = left >= FloatFromBits(0x38d1b717) ? (sf(kc->phase) - kc->prevPhase) / left : sf(1.0f);
  const sf dot = (sf(nn.x) * U.x + sf(nn.y) * U.y) + sf(nn.z) * U.z;
  const sf sign = sf(0.0f) <= dot ? sf(1.0f) : sf(-1.0f);
  *facing = RotateAxisAngle(F, U, float(Clamp(sign * ang * ratio, maxTurn)));
  return false;
}

}  // namespace msm2::anim
