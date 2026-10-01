// WallCrawlSurfaceProbe: batch update 0xf5bdf0, record pick 0xf5c940, bend 0xf5c060, line intersection 0x30d52c0.
#include "msm2/wallcrawl_surfaceprobe.h"

namespace msm2::wallcrawl {
namespace {

struct V3 {
  sf x, y, z;
  Vec3 v() const { return {float(x), float(y), float(z)}; }
};
V3 S(const Vec3& v) { return {v.x, v.y, v.z}; }

sf MaxAbs(const V3& v) { return fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(v.y)), fabs_bits(v.x)); }

// The inline normalize: m = max |component|; if m > 0, scale by 1/m (inv * c), then by 1/sqrt((y^2 + x^2) + z^2).
V3 Unit(const V3& v) {
  const sf m = MaxAbs(v);
  if (!(m > sf(0.0f))) return v;
  const sf inv = sf(1.0f) / m;
  const sf y = inv * v.y, z = inv * v.z, x = inv * v.x;
  const sf il = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
  return {il * x, il * y, il * z};
}
// The same with the components scaled as c * inv.
V3 UnitR(const V3& v) {
  const sf m = MaxAbs(v);
  if (!(m > sf(0.0f))) return v;
  const sf inv = sf(1.0f) / m;
  const sf y = v.y * inv, z = v.z * inv, x = v.x * inv;
  const sf il = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
  return {il * x, il * y, il * z};
}

// 0x99c187c (.data, 0.75): the distance of the bend points from the edge.
constexpr float kReach = 0.75f;

V3 Behind(const wallcorner::Record& r) {
  const sf g = kReach;
  return {sf(r.point.x) - sf(r.dir.x) * g, sf(r.point.y) - sf(r.dir.y) * g, sf(r.point.z) - g * sf(r.dir.z)};
}
V3 Ahead(const wallcorner::Record& r) {
  const sf g = kReach;
  return {sf(r.fwd.x) * g + sf(r.point.x), sf(r.fwd.y) * g + sf(r.point.y), g * sf(r.fwd.z) + sf(r.point.z)};
}

// 0xf5c940.
void Pick(SurfaceProbe& p, SurfaceProbeWorld& w) {
  p.useFirst = 0;
  p.edgeOn = 0;
  p.concave = 0;
  const wallcorner::Record& r0 = w.Record(0);
  const wallcorner::Record& r4 = w.Record(4);
  const Vec3 up = w.HunterUp();
  const bool c0 = r0.valid && r0.sameSide, c4 = r4.valid && r4.sameSide;
  const bool o0 = r0.valid && !r0.sameSide, o4 = r4.valid && !r4.sameSide;
  if ((c0 && c4) || (o0 && o4)) {
    p.edgeOn = 1;
    p.useFirst = !(r0.dist > r4.dist);
  } else if (c0 || (o0 && !c4)) {
    p.useFirst = 1;
    p.edgeOn = 1;
  } else if (c4 || o4) {
    p.edgeOn = 1;
  }
  if (!p.edgeOn) return;
  const wallcorner::Record& r = w.Record(p.useFirst ? 0 : 4);
  p.concave = r.sameSide != 0;
  if (p.useFirst) {
    p.a = Behind(r).v();
    p.aNormal = up;
    p.b = Ahead(r).v();
    p.bNormal = r.normal;
  } else {
    p.a = Ahead(r).v();
    p.aNormal = r.normal;
    p.b = Behind(r).v();
    p.bNormal = up;
  }
  p.aDir = Norm({float(sf(p.edge.x) - p.a.x), float(sf(p.edge.y) - p.a.y), float(sf(p.edge.z) - p.a.z)});
  p.edge = r.point;
}

// 0xf5c060.
void Bend(SurfaceProbe& p, SurfaceProbeWorld& w) {
  if (!p.on || !p.edgeOn) return;
  const Mat4* m = w.ActorTransform();
  // Without a transform the engine reads a static (-1048576, -1048576, -1048576).
  const V3 P = m ? V3{m->r[3].x, m->r[3].y, m->r[3].z} : V3{-1048576.0f, -1048576.0f, -1048576.0f};
  const V3 A = S(p.a), B = S(p.b), nA = S(p.aNormal);
  const V3 pa{P.x - A.x, P.y - A.y, P.z - A.z};
  const V3 pb{P.x - B.x, P.y - B.y, P.z - B.z};
  const sf dA = (pa.y * pa.y + pa.x * pa.x) + pa.z * pa.z;
  const sf dB = (pb.y * pb.y + pb.x * pb.x) + pb.z * pb.z;
  if (!(dA > dB)) {
    // Nearer the first point: only once past it along aDir (in the first surface's plane).
    const sf d = (pa.y * nA.y + pa.x * nA.x) + pa.z * nA.z;
    const sf e = ((pa.y - d * nA.y) * p.aDir.y + (pa.x - d * nA.x) * p.aDir.x) + (pa.z - d * nA.z) * p.aDir.z;
    if (!(e >= sf(0.0f))) {
      p.edgeOn = 0;
      return;
    }
  }
  // u: from a to b in the first surface's plane; c = nA x u, the edge axis.
  const V3 ab{B.x - A.x, B.y - A.y, B.z - A.z};
  const sf d = (nA.y * ab.y + nA.x * ab.x) + nA.z * ab.z;
  const V3 u = Unit({ab.x - nA.x * d, ab.y - nA.y * d, ab.z - nA.z * d});
  const V3 c = Unit({nA.y * u.z - nA.z * u.y, nA.z * u.x - nA.x * u.z, nA.x * u.y - nA.y * u.x});
  // q: from the previous edge point to b, off the edge axis.
  V3 q{B.x - sf(p.edge.x), B.y - sf(p.edge.y), B.z - sf(p.edge.z)};
  const sf dq = (q.y * c.y + q.x * c.x) + q.z * c.z;
  q = UnitR({q.x - c.x * dq, q.y - c.y * dq, q.z - c.z * dq});
  const Vec3 R = RotateAxisAngle(q.v(), c.v(), FloatFromBits(0xbfc90fdb));
  LineIntersect(&p.pivot, p.a, p.aNormal, p.b, R);

  const V3 X = S(p.pivot);
  const V3 xa{X.x - A.x, X.y - A.y, X.z - A.z};
  const sf mx = MaxAbs(xa);
  const sf inv = sf(1.0f) / mx;
  const sf ry = xa.y * inv, rz = xa.z * inv, rx = inv * xa.x;
  const sf rr = sqrt_ss((ry * ry + rx * rx) + rz * rz) * mx;
  const sf radius = sf(0.0f) < mx ? rr : sf(0.0f);
  V3 v{X.x - P.x, X.y - P.y, X.z - P.z};
  const sf dv = (v.y * c.y + v.x * c.x) + v.z * c.z;
  const V3 W = UnitR({v.x - dv * c.x, v.y - dv * c.y, v.z - dv * c.z});
  const V3 E = Unit({B.x - sf(p.edge.x), B.y - sf(p.edge.y), B.z - sf(p.edge.z)});

  const sf total = AngleBetween(p.aNormal, R);
  const Vec3 toHero = p.concave ? W.v() : Vec3{float(-W.x), float(-W.y), float(-W.z)};
  const sf f = Ramp(AngleBetweenUnnorm(p.aNormal, toHero), 0.0f, float(total));
  p.pos = {float(X.x - W.x * radius), float(X.y - W.y * radius), float(X.z - W.z * radius)};
  p.normal = SlerpDir(p.aNormal, p.bNormal, float(f));
  p.dir = SlerpDir(p.aDir, E.v(), float(f));
  const sf g = f > sf(0.5f) ? sf(1.0f) - sf(Ramp(float(f), 0.5f, 1.0f)) : sf(Ramp(float(f), 0.0f, 0.5f));
  p.target = float(g * total);
  if (p.concave) p.target = float(-sf(p.target));
  if (fabs_bits(f - sf(1.0f)) > sf(FloatFromBits(0x38d1b717))) return;
  p.edgeOn = 0;
}

}  // namespace

bool LineIntersect(Vec3* out, const Vec3& p0, const Vec3& d0, const Vec3& p1, const Vec3& d1) {
  const sf eps = FloatFromBits(0x38d1b717);
  const sf cx = sf(d1.z) * d0.y - sf(d1.y) * d0.z, cy = sf(d1.x) * d0.z - sf(d0.x) * d1.z,
           cz = sf(d0.x) * d1.y - sf(d1.x) * d0.y;
  if (!(fabs_bits(cx) > eps) && !(fabs_bits(cy) > eps) && !(fabs_bits(cz) > eps)) return false;
  const sf wx = sf(p1.x) - p0.x, wy = sf(p1.y) - p0.y, wz = sf(p1.z) - p0.z;
  if (fabs_bits((wy * cy + wx * cx) + wz * cz) > eps) return false;
  const sf t = (wx * d0.x + wy * d0.y) + wz * d0.z;
  const sf vx = (sf(d0.x) * t + p0.x) - p1.x, vy = (sf(d0.y) * t + p0.y) - p1.y, vz = (sf(d0.z) * t + p0.z) - p1.z;
  const sf u = ((vy * vy + vx * vx) + vz * vz) / ((vy * d1.y + vx * d1.x) + vz * d1.z);
  *out = {float(sf(d1.x) * u + p1.x), float(sf(d1.y) * u + p1.y), float(sf(d1.z) * u + p1.z)};
  return true;
}

void SurfaceProbeFrame(SurfaceProbe& p, float dt, SurfaceProbeWorld& w) {
  if ((p.flags & 2) || !(p.flags & 1)) return;
  const sf step = sf(dt) * p.timeScale;
  Pick(p, w);
  Bend(p, w);
  const sf deg = FloatFromBits(0x42652ee0);
  const sf target = p.on && p.edgeOn ? sf(p.target) : sf(0.0f);
  const sf a = SpringStep(float(deg * p.angle), float(target * deg), &p.vel, -4.5f, -40.0f, 2040.0f, float(step));
  p.angle = float(a * FloatFromBits(0x3c8efa35));
  const sf bend = fmin_sse(fmax_sse((sf(p.angle) - FloatFromBits(0xbfc90fdb)) * FloatFromBits(0x3ea2f983),
                                    sf(0.0f)),
                           sf(1.0f));
  w.SetBend(float(bend));
}

}  // namespace msm2::wallcrawl
