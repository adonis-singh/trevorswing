// MoveProcessorGroundWallCrawl surface probes: vf0 0x152d710, IssueProbes 0x152db90, collect 0x152e1b0 and
// the cylinder normal 0x152e590.
#include "msm2/wallcrawl_surface.h"

#include <cstring>

#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

bool Finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// Shape point to world: (p.y*m1 + p.x*m0) + (p.z*m2 + m3) for x and y; z sums p.x*m0 first for `b`
// (the second point at 0x152e862) and p.y*m1 first for `a`.
Vec3 CurveWorldA(const Vec3& p, const Mat4& m) {
  return {float((sf(p.y) * m.r[1].x + sf(p.x) * m.r[0].x) + (sf(p.z) * m.r[2].x + m.r[3].x)),
          float((sf(p.y) * m.r[1].y + sf(p.x) * m.r[0].y) + (sf(p.z) * m.r[2].y + m.r[3].y)),
          float((sf(p.y) * m.r[1].z + sf(p.x) * m.r[0].z) + (sf(p.z) * m.r[2].z + m.r[3].z))};
}
Vec3 CurveWorldB(const Vec3& p, const Mat4& m) {
  return {float((sf(p.y) * m.r[1].x + sf(p.x) * m.r[0].x) + (sf(p.z) * m.r[2].x + m.r[3].x)),
          float((sf(p.y) * m.r[1].y + sf(p.x) * m.r[0].y) + (sf(p.z) * m.r[2].y + m.r[3].y)),
          float((sf(p.x) * m.r[0].z + sf(p.y) * m.r[1].z) + (sf(p.z) * m.r[2].z + m.r[3].z))};
}

}  // namespace

void SurfaceReset(SurfaceProc& p) {
  p.off = 0;
  p.flip = 0;
  p.cylinder = 0;
  std::memset(p.hits, 0, sizeof p.hits);
}

void SurfaceIssue(SurfaceProc& p, const Vec3& pos, SurfaceWorld& w) {
  if (!w.MoverActive() || (w.MoverFlags() & 4)) return;
  w.RayBegin();
  p.up = w.MoverUp();
  p.fwd = w.MoverForward();
  const sf half = F(0x3f000000);
  p.center = {float(half * p.up.x + pos.x), float(half * p.up.y + pos.y), float(half * p.up.z + pos.z)};
  Mat4 B = BasisFromDirPos(w.ActorPosition(), p.fwd, p.up);
  const Vec3 c = p.center, n = p.up;
  const float height[3] = {F(0x3ecccccd), 0.0f, F(0xbecccccd)};
  float ang[8];
  for (int i = 0; i < 8; i++) ang[i] = float(sf(F(0x3f266666)) - sf(float(i)) * F(0x3e3e2be3));
  for (int row = 0; row < 3; row++) {
    float rowOff = (row & 1) == 0 ? F(0xbd4ccccd) : F(0x3d4ccccd);
    for (int i = 0; i < 8; i++) {
      float colOff = (i & 1) == 0 ? F(0xbd4ccccd) : F(0x3d4ccccd);
      sf a = sf(rowOff) + ang[i];
      sf b = sf(height[row]) + colOff;
      Vec3 P{float((a * B.r[2].x + c.x) + b * B.r[0].x), float((a * B.r[2].y + c.y) + b * B.r[0].y),
             float((a * B.r[2].z + c.z) + b * B.r[0].z)};
      const sf k = F(0x3f400000);
      Vec3 q{float(sf(P.x) - k * n.x), float(sf(P.y) - k * n.y), float(sf(P.z) - k * n.z)};
      sf dx = sf(c.x) - P.x, dy = sf(c.y) - P.y, dz = sf(c.z) - P.z;
      Vec3 r{float(((dx + dx) + q.x) - sf(n.x) * half), float(((dy + dy) + q.y) - sf(n.y) * half),
             float(((dz + dz) + q.z) - sf(n.z) * half)};
      ProbeSlot& s = p.slots[row * 8 + i];
      s.h[0] = w.Ray(c, P);
      s.h[1] = w.Ray(P, q);
      s.h[2] = w.Ray(q, r);
      s.p = P;
    }
  }
  w.RayEnd();
}

void SurfaceCollect(SurfaceProc& p, SurfaceWorld& w) {
  std::memset(p.hits, 0, sizeof p.hits);
  if ((w.MoverFlags() & 4) || p.off || SurfaceCylinder(p, w)) return;
  float maxRad = float(sf(w.MaxAngleDeg()) * F(0x3c8efa35));
  sf cnt = 0.0f, sx = 0.0f, sy = 0.0f, sz = 0.0f;
  for (int k = 0; k < 24; k++) {
    const ProbeSlot& s = p.slots[k];
    const RayHit* a = w.Result(s.h[0]);
    const RayHit* b = w.Result(s.h[1]);
    const RayHit* c = w.Result(s.h[2]);
    const RayHit* r = a ? a : b ? b : c;
    if (!r) continue;
    ProbeHit& h = p.hits[k];
    h.pos = r->pos;
    h.normal = r->normal;
    h.valid = (r->flags >> 9) & 1;
    h.p = s.p;
    if (AngleBetween(r->normal, p.up) > maxRad) h.valid = 0;
    if (h.valid) {
      cnt = cnt + 1.0f;
      sx = sx + r->normal.x, sy = sy + r->normal.y, sz = sz + r->normal.z;
    }
  }
  if (!(cnt > 0.0f)) return;
  sf inv = sf(1.0f) / cnt;
  Vec3 n = Norm({float(inv * sx), float(inv * sy), float(inv * sz)});
  if (!Finite(n)) return;
  Vec3 o = w.MoverNormal();
  const float eps = F(0x3c23d70a);
  if (Abs(float(sf(o.x) - n.x)) > eps || Abs(float(sf(o.y) - n.y)) > eps || Abs(float(sf(o.z) - n.z)) > eps)
    w.SetMoverNormal(n);
}

bool SurfaceCylinder(SurfaceProc& p, SurfaceWorld& w) {
  const void* cyl = w.Cylinder(p.cylinder);
  if (!cyl) return false;
  Vec3 pos = w.MoverPos();
  float t = 0.0f;
  Vec3 C = w.CurveClosest(cyl, pos, &t);
  const float dist[4] = {F(0x3eb33333), F(0x3f28f5c3), 1.0f, 2.0f};
  const float wt[4] = {1.0f, F(0x3f4ccccd), F(0x3f19999a), F(0x3ecccccd)};
  sf ax = 0.0f, ay = 0.0f, az = 0.0f;
  for (int i = 0; i < 4; i++) {
    float t1 = w.CurveAdvance(cyl, t, -dist[i]);
    float t2 = w.CurveAdvance(cyl, t, dist[i]);
    Vec3 A = w.CurvePoint(cyl, t1);
    Mat4 M = w.CurveMatrix(cyl);
    Vec3 B = w.CurvePoint(cyl, t2);
    Vec3 aw = CurveWorldA(A, M), bw = CurveWorldB(B, M);
    Vec3 d = Norm({float(sf(bw.x) - aw.x), float(sf(bw.y) - aw.y), float(sf(bw.z) - aw.z)});
    ax = sf(d.x) * wt[i] + ax;
    ay = sf(wt[i]) * d.y + ay;
    az = sf(wt[i]) * d.z + az;
  }
  Vec3 tan = Norm_MaxYZX({float(ax), float(ay), float(az)});
  Vec3 v{float(sf(pos.x) - C.x), float(sf(pos.y) - C.y), float(sf(pos.z) - C.z)};
  sf k = (sf(v.y) * tan.y + sf(v.x) * tan.x) + sf(v.z) * tan.z;
  Vec3 n = Norm({float(sf(v.x) - k * tan.x), float(sf(v.y) - k * tan.y), float(sf(v.z) - k * tan.z)});
  if (p.flip) n = {-n.x, -n.y, -n.z};
  w.SetMoverNormal(n);
  return true;
}

}  // namespace msm2::wallcrawl
