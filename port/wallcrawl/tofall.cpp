// HeroStateWallCrawlToFall (shared, 0x13fe370 / 0x13fea10 / 0x13ff8c0 / 0x13fe890 / 0x13fe5c0 / 0x13fe630) and
// HeroStateWallCrawlToFallLocal (0x13fffa0 / 0x1400170 / 0x1400350).
#include "msm2/wallcrawl_tofall.h"

#include "exit_common.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

// 0x144eba0(a, b): |a.b| below 0.75 when a.b >= 0, else below 0.85 (.data 0x99c185c / 0x99c1864).
bool Misaligned(const Vec3& a, const Vec3& b) {
  float d = D(a.y, b.y, a.x, b.x, a.z, b.z);
  float lim = 0.0f <= d ? F(0x3f400000) : F(0x3f59999a);
  return lim > Abs(d);
}

// Inline normalize at 0x13fef76: k = 1/sqrt((x'^2 + y'^2) + z'^2), (x'*k, y'*k, z'*k).
Vec3 NormInline(const Vec3& v) {
  float m = fmax_sse(fmax_sse(Abs(v.z), Abs(v.y)), Abs(v.x));
  if (!(m > 0.0f)) return v;
  sf s = sf(1.0f) / m;
  sf z = sf(v.z) * s, y = sf(v.y) * s, x = sf(v.x) * s;
  sf k = sf(1.0f) / sqrt_ss((x * x + y * y) + z * z);
  return {float(x * k), float(y * k), float(z * k)};
}

// 0x13fea10: clip, target pose, and the rotation and end-point offset the clip's root motion leaves out.
void Setup(ToFallShared& s, ToFallWorld& w) {
  Mat4 A = w.ActorTransform();
  s.length = F(0x7149f2ca);
  s.anim = Misaligned(V(A.r[1]), {0, 1, 0}) ? 0x1b7ed1bf : 0xaf59eb07;
  const Mat4& I = s.inv;
  if (!w.SelectClip(s.anim)) {
    Mat4 T = BasisYPos(V(A.r[3]), {0, 1, 0}, V(A.r[1]));
    sf k = F(0x3dcccccd);
    T.r[3].x = float(k * T.r[2].x + A.r[3].x);
    T.r[3].y = float(k * T.r[2].y + A.r[3].y);
    T.r[3].z = float(k * T.r[2].z + A.r[3].z);
    s.rotOff = MulMat3(M3(T), Inverse(M3(A)));
    Vec3 d = V(T.r[3]) - V(A.r[3]);
    s.target = Mul(T, s.inv);
    s.start = Mul(A, s.inv);
    s.posOff = {D(d.y, I.r[1].x, d.x, I.r[0].x, d.z, I.r[2].x), D(d.y, I.r[1].y, d.x, I.r[0].y, d.z, I.r[2].y),
                D(d.y, I.r[1].z, d.x, I.r[0].z, d.z, I.r[2].z)};
    s.param = 0.0f;
    s.anim = 0;
    return;
  }

  RootMotion rm;
  Mat4 T;
  if (s.anim == 0xaf59eb07) {
    rm = w.ClipRootMotion();
    Mat4 T1 = BasisYPos(V(A.r[3]), {-0.0f, -1.0f, -0.0f}, V(A.r[2]));
    const Vec3& t = rm.t;
    Vec3 P{float((sf(t.y) * T1.r[1].x + sf(t.x) * T1.r[0].x) + (sf(t.z) * T1.r[2].x + T1.r[3].x)),
           float((sf(t.y) * T1.r[1].y + sf(t.x) * T1.r[0].y) + (sf(t.z) * T1.r[2].y + T1.r[3].y)),
           float((sf(t.y) * T1.r[1].z + sf(t.x) * T1.r[0].z) + (sf(t.z) * T1.r[2].z + T1.r[3].z))};
    T = BasisYPos(P, {0, 1, 0}, V(A.r[2]));
  } else {
    Vec3 a1 = V(A.r[1]), a2 = V(A.r[2]);
    Mat3 B = BasisFromDirY({0, 1, 0}, -a1);
    const Vec3 &b0 = B.r[0], &b1 = B.r[1], &b2 = B.r[2];
    sf k = D(a2.x, b2.x, a2.y, b2.y, a2.z, b2.z);
    Vec3 p = NormInline({float(sf(a2.x) - k * b2.x), float(sf(a2.y) - k * b2.y), float(sf(a2.z) - k * b2.z)});
    float side = float((-sf(b0.y) * p.y - sf(p.x) * b0.x) + -sf(b0.z) * p.z);
    float ang = AngleBetween(-b1, p);
    float sign = 0.0f <= side ? 1.0f : -1.0f;
    if (!(sign >= 0.0f)) ang = float(sf(F(0x40c90fdb)) - ang);
    s.param = Sat(float(sf(ang) * F(0x3e22f983)));
    w.ClipVar(s.param);
    rm = w.ClipRootMotion();

    // Clip end point, pulled back along the flattened up row when it lies behind the actor (by less the
    // more upright the actor), then pushed along it by 0.4 at most.
    const Vec3& t = rm.t;
    sf px = (sf(t.y) * A.r[1].x + sf(t.x) * A.r[0].x) + (sf(t.z) * A.r[2].x + A.r[3].x);
    sf py = (sf(t.y) * A.r[1].y + sf(t.x) * A.r[0].y) + (sf(t.z) * A.r[2].y + A.r[3].y);
    sf pz = (sf(t.y) * A.r[1].z + sf(t.x) * A.r[0].z) + (sf(t.z) * A.r[2].z + A.r[3].z);
    sf fx = A.r[1].x, fz = A.r[1].z;
    sf m = fmax_sse(fabs_bits(fx), fmax_sse(fabs_bits(fz), sf(F(0x80000000))));
    if (m > sf(0.0f)) {
      sf r = sf(1.0f) / m;
      sf zs = r * fz, xs = r * fx;
      sf q = sf(1.0f) / sqrt_ss(xs * xs + zs * zs);
      fz = q * zs, fx = q * xs;
    }
    sf h = sf(1.0f) - Sat((sf(A.r[1].y) - F(0xbf000000)) * F(0x40200000));
    sf push = h * F(0x3ecccccd);
    sf ax = A.r[3].x, ay = A.r[3].y, az = A.r[3].z;
    sf dz = pz - az;
    sf dd = fx * (px - ax) + fz * dz;
    if (!(dd >= sf(0.0f))) {
      sf qz = (dz - dd * fz) + az;
      sf qy = (py - ay) + ay;
      sf qx = ((px - ax) - dd * fx) + ax;
      px = (qx - px) * h + px;
      py = (qy - py) * h + py;
      pz = (qz - pz) * h + pz;
    }
    sf x2 = fx * push + px, z2 = fz * push + pz;
    float y = 0.0f;
    if (w.FloorProbe({float(x2), float(ay - F(0x3e800000)), float(z2)}, {float(x2), float(ay - F(0x40800000)), float(z2)},
                     &y))
      py = fmax_sse(sf(y), py);
    T = Rows(B, {float(x2), float(py), float(z2)});
  }

  Mat3 M1 = MulMat3(QuatToMat(rm.q), M3(A));
  const Vec3& t = rm.t;
  Vec3 end{float(((sf(t.x) * A.r[0].x + sf(t.y) * A.r[1].x) + sf(t.z) * A.r[2].x) + A.r[3].x),
           float(((sf(t.y) * A.r[1].y + sf(t.x) * A.r[0].y) + sf(t.z) * A.r[2].y) + A.r[3].y),
           float(((sf(t.x) * A.r[0].z + sf(t.y) * A.r[1].z) + sf(t.z) * A.r[2].z) + A.r[3].z)};
  s.rotOff = MulMat3(M3(T), Inverse(M1));
  Vec3 d = V(T.r[3]) - end;
  s.target = Mul(T, s.inv);
  s.start = Mul(A, s.inv);
  s.posOff = {D(d.y, I.r[1].x, d.x, I.r[0].x, d.z, I.r[2].x), D(d.x, I.r[0].y, d.y, I.r[1].y, d.z, I.r[2].y),
              D(d.x, I.r[0].z, d.y, I.r[1].z, d.z, I.r[2].z)};
  float r = w.ClipEvent(0x3bff28c9);
  s.length = r < 0.0f ? F(0x7149f2ca) : r;
  w.ClipRelease();
}

}  // namespace

void ToFallOnEnter(ToFallShared& s, uint32_t entity, ToFallWorld& w) {
  ExitOnEnter(s, entity, w, [&] { Setup(s, w); });
}

void ToFallMotion(ToFallShared& s, ToFallWorld& w) {
  const Vec3& p = s.posOff;
  const Mat4& E = s.ent;
  Vec3 o{D(p.x, E.r[0].x, p.y, E.r[1].x, p.z, E.r[2].x), D(p.x, E.r[0].y, p.y, E.r[1].y, p.z, E.r[2].y),
         D(p.x, E.r[0].z, p.y, E.r[1].z, p.z, E.r[2].z)};
  ExitMotion(s, w, [&o](const Mat4& W, const Vec3& m, float k) {
    return Vec3{float(((sf(k) * o.x + W.r[3].x) + sf(m.z) * W.r[2].x) + (sf(m.x) * W.r[0].x + sf(m.y) * W.r[1].x)),
                float(((sf(k) * o.y + W.r[3].y) + sf(m.z) * W.r[2].y) + (sf(m.y) * W.r[1].y + sf(m.x) * W.r[0].y)),
                float(((sf(o.z) * k + W.r[3].z) + sf(m.z) * W.r[2].z) + (sf(m.x) * W.r[0].z + sf(m.y) * W.r[1].z))};
  });
}

void ToFallRefresh(ToFallShared& s, ToFallWorld& w) { ExitRefresh(s, w); }

bool ToFallDone(const ToFallShared& s, ToFallWorld& w) {
  float t = w.AnimTime();
  return !(w.GraphA0() && !w.GraphA8() && !(t >= s.length) && s.anim != 0);
}

void ToFallOnExit(ToFallShared& s, ToFallWorld& w) { ExitOnExit(s, w); }

void ToFallLocalOnEnter(ToFallLocal& d, ToFallWorld& w) { ExitLocalOnEnter(d, w); }

bool ToFallLocalCheckTransitions(const ToFallShared& s, ToFallWorld& w) {
  if (!ToFallDone(s, w)) return false;
  state::FallRequest r = state::DefaultFallRequest();
  Mat4 W = Mul(s.start, s.ent);
  const Vec4& u = W.r[1];
  XZ d = NormXZ_MaxZ0X(-sf(u.x), -sf(u.z));
  sf q = F(0x3e800000);
  r.f74 = {float(sf(u.x) * q), float(q * u.y), float(sf(u.z) * q)};
  r.dir = {float(d.x), 0.0f, float(d.z)};
  float vy = fmin_sse(fmax_sse(w.MoverAverageVelocity(F(0x3dcccccd)).y, F(0xc0000000)), 0.0f);
  return w.TransitionFall({0.0f, vy, 0.0f}, r);
}

void ToFallLocalOnExit(ToFallWorld& w) { ExitLocalOnExit(w); }

}  // namespace msm2::wallcrawl
