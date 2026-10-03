// HeroStateZipToWall processor and HeroStateZipToWallLocal driver overrides. docs/re/pointlaunch.md section 6b.
#include <cmath>
#include <cstring>

#include "msm2/launch_wall.h"

namespace msm2::launch {

namespace {

Mat4 M(const float (&a)[4][4]) {
  Mat4 m;
  std::memcpy(&m, a, sizeof m);
  return m;
}

void Put(float (&a)[4][4], const Mat4& m) { std::memcpy(a, &m, sizeof m); }

// v through the rotation rows of W: (v.x*W0 + v.y*W1) + v.z*W2 per column.
Vec3 Rows(const Vec3& v, const float (&W)[4][4]) {
  return {(v.x * W[0][0] + v.y * W[1][0]) + v.z * W[2][0], (v.x * W[0][1] + v.y * W[1][1]) + v.z * W[2][1],
          (v.x * W[0][2] + v.y * W[1][2]) + v.z * W[2][2]};
}

}  // namespace

Mat4 BasisFromUpRef(const Vec3& pos, const Vec3& n, const Vec3& f) {
  const float cx = n.y * f.z - n.z * f.y, cy = n.z * f.x - f.z * n.x, cz = f.y * n.x - n.y * f.x;
  float e[3] = {0.0f, 0.0f, 0.0f};
  e[SmallestAxis(n)] = 1.0f;
  const Vec3 a0 = {n.z * e[1] - n.y * e[2], n.x * e[2] - n.z * e[0], n.y * e[0] - n.x * e[1]};
  const Vec3 b0 = {n.y * a0.z - n.z * a0.y, n.z * a0.x - n.x * a0.z, n.x * a0.y - n.y * a0.x};
  const Vec3 u = Norm(n), a = Norm(a0), b = Norm(b0);
  const float p0 = (a.x * cx + a.y * cy) + a.z * cz, p1 = (b.y * cy + cx * b.x) + b.z * cz;
  float s0 = 1.0f, s1 = 0.0f;
  if (p1 * p1 + p0 * p0 > 0.0f) {
    s0 = p0, s1 = p1;
    const float m = fmax_sse(fabs_bits(p1), fabs_bits(p0));
    if (m > 0.0f) {
      const float k = 1.0f / m, q1 = k * p1, q0 = k * p0;
      const float r = 1.0f / std::sqrt(q1 * q1 + q0 * q0);
      s0 = r * q0, s1 = r * q1;
    }
  }
  const Vec3 r0 = {a.x * s0 + s1 * b.x, a.y * s0 + s1 * b.y, a.z * s0 + s1 * b.z};
  Mat4 o;
  o.r[0] = {r0.x, r0.y, r0.z, 0.0f};
  o.r[1] = {u.x, u.y, u.z, 0.0f};
  o.r[2] = {r0.y * u.z - r0.z * u.y, r0.z * u.x - r0.x * u.z, r0.x * u.y - r0.y * u.x, 0.0f};
  o.r[3] = {pos.x, pos.y, pos.z, 1.0f};
  return o;
}

void WallReset(ZipToWall& w) {
  w.LeaveT = 1e30f;
  w.Done = 0;
  w.Leave = 0;
  w.Surface = 0;
}

Mat4 WallFrame(const ZipToWall& w, WallFrameEngine& e) {
  const ZipToPointLaunch& p = w.P;
  const Mat4 A = M(p.Target), B = PlantedTarget(p);
  const Vec3 pos = {A.r[3].x, A.r[3].y, A.r[3].z};
  const Vec3 d = {A.r[3].x - B.r[3].x, A.r[3].y - B.r[3].y, A.r[3].z - B.r[3].z};
  const Vec3 n = Rows(w.NormalLocal, p.TargetWorld);
  Vec3 f = {0.0f, 1.0f, 0.0f};
  const float eps = 1e-4f;
  const bool hasRef = fabs_bits(w.RefLocal.x) > eps || fabs_bits(w.RefLocal.y) > eps || fabs_bits(w.RefLocal.z) > eps;
  if (hasRef) {
    f = Rows(w.RefLocal, p.TargetWorld);
  } else if (fabs_bits(n.y) > 0.8f) {
    const float dd = (n.x * d.x + n.y * d.y) + n.z * d.z;
    f = Norm({d.x - dd * n.x, d.y - dd * n.y, d.z - dd * n.z});
  }
  if (const ledge::CurveXform* x = e.SurfaceCurve(w.Surface)) {
    float t = 0.0f;
    ledge::ClosestSplineWorld(*x, pos, &t, nullptr, 8);
    const Vec3 a = ledge::Tangent(x->curve, t);
    const Vec3 v = {(a.x * x->m.r[0].x + a.y * x->m.r[1].x) + a.z * x->m.r[2].x,
                    (a.x * x->m.r[0].y + a.y * x->m.r[1].y) + a.z * x->m.r[2].y,
                    (a.x * x->m.r[0].z + a.y * x->m.r[1].z) + a.z * x->m.r[2].z};
    const Vec3& ref = hasRef ? f : d;
    // 0x13b2a70: zero and unordered dots take the sign-flipped tangent too.
    const float dot = (v.y * ref.y + v.x * ref.x) + v.z * ref.z;
    f = dot > 0.0f ? v : Vec3{float(FlipSign(v.x)), float(FlipSign(v.y)), float(FlipSign(v.z))};
  }
  return Mul(BasisFromUpRef(pos, n, f), M(p.TargetInv));
}

void WallWorldRefresh(ZipToWall& w) {
  WorldRefresh(w.P);
  Put(w.FrameWorld, Mul(M(w.Frame), M(w.P.TargetWorld)));
  w.Normal = Rows(w.NormalLocal, w.P.TargetWorld);
}

void WallOnEnter(ZipToWall& w, const ZipToWallTD& td, anim::AnimGraph& g, ProcEngine& pe, EnterEngine& e,
                 WallFrameEngine& fe) {
  ProcOnEnter(w.P, td.Base, g, pe, e);
  w.NormalLocal = td.Normal;
  w.RefLocal = td.Ref;
  w.Surface = e.HandleId(td.Surface);
  Put(w.Frame, WallFrame(w, fe));
  WallWorldRefresh(w);
  w.P.F50b = 0;
  w.P.F50c = 1;
  w.P.F503 = 1;
}

float WallTimeToTarget(const ZipToPointLaunch& p, QueryEngine& e) {
  return Window(p, false, e) ? 0.0f : TimeToTarget(p, e);
}

void WallClipStarted(ZipToWall& w, uint32_t clip, float range) {
  if (clip != w.P.PhasePlanted) return;
  w.LeaveT = range < 0.0f ? 1e30f : range;
}

void WallPhaseChange(ZipToWall& w, float timeInPhase, bool layerDone) {
  w.Done = layerDone || timeInPhase >= w.P.F4d4;
  w.Leave = w.Done || timeInPhase >= w.LeaveT;
}

Vec3 WallNormal(const ZipToWall& w, bool classMatch) {
  if (!classMatch) return {0.0f, 1.0f, 0.0f};
  return Rows(w.NormalLocal, w.P.TargetWorld);
}

void WallMotion(ZipToWall& w, const Mat4& hero, float dt, anim::AnimGraph& g, ProcEngine& e) {
  e.WallNormalSet({w.FrameWorld[2][0], w.FrameWorld[2][1], w.FrameWorld[2][2]});
  e.ApplyHold(WarpToFrame(w.P, hero, dt, M(w.FrameWorld), w.P.F4d0, g, e));
}

void WallDriverReset(ZipToWallLocal& d) {
  d.D.Flags3a8 = (d.D.Flags3a8 & 0xaf) | 0x20;
  d.HandState = -2;
  d.WebLine = 0;
  d.F3e6 = 1;
  d.D.Flags3a6 &= 0xf7;
  d.F3e7 = 0;
}

void WallDriverEnterPre(ZipToWallLocal& d, const ZipToWallTD& td, WallDriverEngine& e) {
  d.Wall = td.Normal;
  d.Entity = e.HandleId(td.Surface);
  d.LineEntity = e.HandleId(td.Line);
  if (e.Resolves(d.LineEntity) || td.LineAlways) d.WebLine = 1;
}

void WallDriverEnterPost(ZipToWallLocal& d, const ZipToWallTD& td, WallDriverEngine& e) {
  d.D.Flags3a5 |= 0x20;
  d.Anim = td.Base.Anim74;
  d.Entered = 1;
  if (!e.Resolves(d.Entity)) return;
  e.HeroAttach();
  d.D.F372 = 0;
}

void WallDriverOnExit(ZipToWallLocal& d, WallDriverEngine& e) { e.HeroDetach(d.D.Flags3a8 & 4); }

bool WallCheckTransitions(ZipToWallLocal& d, const ZipToWall& w, WallDriverEngine& e) {
  if (!w.Done && !w.Leave) return false;
  e.LayerDone();
  const Mat4& T = d.D.TargetWorld;
  const Vec3& v = d.Wall;
  const Vec3 dir = {-((v.y * T.r[1].x + v.x * T.r[0].x) + v.z * T.r[2].x),
                    -((v.x * T.r[0].y + v.y * T.r[1].y) + v.z * T.r[2].y),
                    -((v.x * T.r[0].z + v.y * T.r[1].z) + v.z * T.r[2].z)};
  if (w.Leave && e.WallRun(dir)) return true;
  if (!w.Done) return false;
  if (e.Resolves(d.Entity)) {
    e.CrawlOnEntity(d.Entity, d.Anim);
    return true;
  }
  e.CrawlIdle(d.Anim);
  return true;
}

}  // namespace msm2::launch
