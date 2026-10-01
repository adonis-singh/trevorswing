// LedgePathHunter list filler 0xfa1bb0 (per list: candidate filter and entry), side vector 0xfa5e20, LedgeRef
// refresh 0xfa9d80.
#include "msm2/ledge.h"

namespace msm2::ledge {

void SetList3Range(ListConfig& c, float range, float rangeOverride) {
  const sf r = sf(rangeOverride) > sf(0.0f) ? sf(rangeOverride) : sf(range);
  c.dyMin[3] = float(-r);
  c.along[3] = r.v;
  c.perp[3] = r.v;
  c.dyMax[3] = r.v;
}

Sphere ListSphere(const ListConfig& c, int i, const Vec3& P, const Vec3& dir) {
  const sf top = sf(P.y) + c.dyMax[i];
  const sf cy = ((sf(P.y) + c.dyMin[i]) + top) * sf(0.5f);
  const sf hh = top - cy, C = c.along[i], D = c.perp[i];
  if (i != 3) return {{P.x, cy.v, P.z}, float(sqrt_ss(fmax_sse((hh * hh + C * C) + D * D, sf(0.0f))))};
  const sf m = fmax_sse(fmax_sse(hh, C), D) * sf(0.5f);
  return {{float(sf(dir.x) * m + P.x), float(sf(P.y) + sf(dir.y) * m), float(sf(P.z) + sf(dir.z) * m)},
          float(m + sf(3.0f))};
}

ListLimits Limits(const ListConfig& c, int i) {
  return {c.along[i], c.perp[i], c.dyMin[i], c.dyMax[i], c.bounds[i] != 0, c.vertical[i] != 0};
}

Vec3 Side(const Vec3& v) {
  const XZ n = NormXZ_MaxZ0X(v.x, v.z);
  return Norm({float(-n.z), 0.0f, float(n.x)});
}

bool BoundsCheck(const CurveXform* xf, const Vec3& P, const ListLimits& l) {
  const sf pad = fmax_sse(fmax_sse(sf(l.dyMax), sf(l.dyMin)), fmax_sse(sf(l.perp), sf(l.along))) + sf(1.0f);
  Vec3 c{0.0f, FloatFromBits(0xc9800000u), 0.0f};
  sf radius = 0.0f;
  if (xf) {
    const Mat4& m = xf->m;
    const Vec3& o = xf->center;
    c = {float(((sf(o.y) * m.r[1].x + sf(o.x) * m.r[0].x) + sf(o.z) * m.r[2].x) + m.r[3].x),
         float(((sf(o.y) * m.r[1].y + sf(o.x) * m.r[0].y) + sf(o.z) * m.r[2].y) + m.r[3].y),
         float(((sf(o.y) * m.r[1].z + sf(o.x) * m.r[0].z) + sf(o.z) * m.r[2].z) + m.r[3].z)};
    radius = fmax_sse(fmax_sse(fabs_bits(sf(xf->scale.z)), fabs_bits(sf(xf->scale.y))), fabs_bits(sf(xf->scale.x))) *
             xf->radius;
  }
  const sf dy = sf(c.y) - P.y, dx = sf(c.x) - P.x, dz = sf(c.z) - P.z;
  const sf d2 = (dy * dy + dx * dx) + dz * dz;
  const sf r = radius + pad;
  return !(d2 > r * r);
}

bool Accept(const CurveXform& x, const Vec3& P, const ListLimits& l, uint64_t handle, Entry* e) {
  float t, dist;
  Vec3 Q;
  if (l.vertical) {
    Q = ClosestToSegmentWorld(x, {P.x, float(sf(P.y) - sf(100.0f)), P.z}, {P.x, float(sf(P.y) + sf(100.0f)), P.z}, &t,
                              &dist, x.curve.ctype == 2 ? 1 : 4);
  } else if (x.curve.ctype == 2) {
    Q = ClosestPolylineWorld(x, P, &t, &dist);
  } else {
    Q = ClosestSplineWorld(x, P, &t, &dist, 4);
  }
  const Vec3 tl = Tangent(x.curve, t);
  const Mat4& m = x.m;
  sf Tx = (sf(tl.y) * m.r[1].x + sf(tl.x) * m.r[0].x) + sf(tl.z) * m.r[2].x;
  sf Ty = (sf(tl.y) * m.r[1].y + sf(tl.x) * m.r[0].y) + sf(tl.z) * m.r[2].y;
  sf Tz = (sf(tl.y) * m.r[1].z + sf(tl.x) * m.r[0].z) + sf(tl.z) * m.r[2].z;
  if (l.vertical) {
    const XZ n = NormXZ_MaxZ0X(Tx, Tz);
    Tx = n.x;
    Tz = n.z;
    Ty = 0.0f;
  }
  const sf dx = sf(Q.x) - P.x, dy = sf(Q.y) - P.y, dz = sf(Q.z) - P.z;
  const sf len2 = (Ty * Ty + Tx * Tx) + Tz * Tz;
  const sf dot = (dx * Tx + dy * Ty) + dz * Tz;
  const sf s = sf(1e-15f) < fabs_bits(len2) ? dot / len2 : sf(0.0f);
  const Vec3 perp{float(dx - s * Tx), float(-(s * Ty)), float(dz - s * Tz)};
  if (fabs_bits(dot) >= sf(l.along)) return false;
  if (Len_MaxYZX(perp) >= sf(l.perp)) return false;
  const sf ady = fabs_bits(dy);
  if (!(ady > sf(l.dyMin)) || ady >= sf(l.dyMax)) return false;
  const Vec3 T{float(Tx), float(Ty), float(Tz)};
  e->point = Q;
  e->side = Side(T);
  e->tangent = T;
  e->extra = {0.0f, 0.0f, 0.0f};
  e->handle = handle;
  e->t = t;
  e->flag = 0;
  return true;
}

void RefreshEntry(Entry& e, const CurveXform& x, const Vec3& jointOffset) {
  const Vec3 p = PointWorld(x, e.t);
  e.point = {float((sf(p.x) + e.extra.x) + jointOffset.x), float((sf(p.y) + e.extra.y) + jointOffset.y),
             float((sf(p.z) + e.extra.z) + jointOffset.z)};
  const Vec3 tl = Tangent(x.curve, e.t);
  const Mat4& m = x.m;
  Vec3 T = Norm({float((sf(tl.y) * m.r[1].x + sf(tl.x) * m.r[0].x) + sf(tl.z) * m.r[2].x),
                 float((sf(tl.y) * m.r[1].y + sf(tl.x) * m.r[0].y) + sf(tl.z) * m.r[2].y),
                 float((sf(tl.y) * m.r[1].z + sf(tl.x) * m.r[0].z) + sf(tl.z) * m.r[2].z)});
  if (e.flag) T = {float(-sf(T.x)), float(-sf(T.y)), float(-sf(T.z))};
  e.tangent = T;
  e.side = Side(T);
}

void UpdateRef(Entry& e, RefLookup& world) {
  Vec3 o;
  const CurveXform* x = world.resolve(e.handle, &o);
  if (x && x->f5c >> 24 == 4) RefreshEntry(e, *x, o);
}

void SetRef(Entry& e, uint64_t handle, float t, uint8_t flag, const Vec3* extra, RefLookup& world) {
  e.flag = flag;
  e.handle = handle;
  e.t = t;
  e.extra = extra ? *extra : Vec3{0.0f, 0.0f, 0.0f};
  UpdateRef(e, world);
}

void AssignRef(Entry& dst, const Entry& src, RefLookup& world) {
  dst.handle = src.handle;
  dst.flag = src.flag;
  dst.t = src.t;
  dst.extra = src.extra;
  UpdateRef(dst, world);
  dst.f00 &= ~0xffu;
}

int FillList(const ListLimits& l, const Vec3& P, const CurveXform* const* cands, int n, EntityLookup& world,
             Entry* out) {
  int count = 0;
  for (int k = 0; k < n && count < kListCap; ++k) {
    const CurveXform& x = *cands[k];
    if (x.f5c & 0x1000) continue;
    CandidateEntity ent;
    if (!world.find(x.entity, &ent)) continue;
    if (l.bounds && !BoundsCheck(ent.xform, P, l)) continue;
    if (!ent.ledgePath) continue;
    if (Accept(x, P, l, ent.handle, &out[count])) ++count;
  }
  return count;
}

void InitHunter(Hunter& h, const SearchLimits& pole, const SearchLimits& wall) {
  struct Row {
    float along, perp, dyMin, dyMax;
  };
  const Row rows[kLists] = {{pole.distanceSide, pole.distanceForward, pole.heightB, pole.heightA},
                            {wall.distanceSide, wall.distanceForward, wall.heightA, wall.heightB},
                            {16.0f, 16.0f, -10.0f, 34.0f},
                            {50.0f, 50.0f, -50.0f, 50.0f},
                            {4.0f, 4.0f, -2.0f, 32.0f},
                            {4.0f, 4.0f, -4.0f, 4.0f},
                            {8.0f, 8.0f, -8.0f, 8.0f},
                            {8.0f, 8.0f, -8.0f, 8.0f},
                            {16.0f, 16.0f, -10.0f, 10.0f}};
  const uint8_t bounds[kLists] = {0, 0, 1, 1, 1, 1, 1, 1, 1}, vertical[kLists] = {0, 1, 0, 0, 1, 0, 0, 1, 0};
  for (int i = 0; i < kLists; ++i) {
    h.cfg.along[i] = rows[i].along;
    h.cfg.perp[i] = rows[i].perp;
    h.cfg.dyMin[i] = rows[i].dyMin;
    h.cfg.dyMax[i] = rows[i].dyMax;
    h.cfg.bounds[i] = bounds[i];
    h.cfg.vertical[i] = vertical[i];
    h.cfg.type[i] = 4;
    h.count[i] = 0;
  }
  h.cfg.f4c95a = 0;
  h.range = 50.0f;
  h.rangeOverride = -1.0f;
}

void HunterFrame(Hunter& h, const Vec3& P, const Vec3& dir, CandidateQuery& q, EntityLookup& world) {
  SetList3Range(h.cfg, h.range, h.rangeOverride);
  h.cfg.f4c95a = 1;
  static thread_local const CurveXform* cands[kCandidateCap];
  for (int i = 0; i < kLists; ++i) {
    const int n = q.query(ListSphere(h.cfg, i, P, dir), h.cfg.type[i], cands, kCandidateCap);
    h.count[i] = FillList(Limits(h.cfg, i), P, cands, n, world, h.lists[i]);
  }
}

}  // namespace msm2::ledge
