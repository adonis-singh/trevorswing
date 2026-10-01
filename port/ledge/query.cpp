// LedgePath segment query 0xfa2970 / 0xfa3250 / 0xfa33f0 / 0xfa2d70 / 0xfa2a90 (docs/re/abilities/free-run.md).
#include "msm2/launch_gather.h"
#include "msm2/ledge_query.h"
#include "msm2/zip_perch.h"

namespace msm2::ledge {
namespace {

float F(uint32_t b) { return __builtin_bit_cast(float, b); }

}  // namespace

SegQuery InitQuery() {
  SegQuery q{};
  q.dir = {0.0f, 0.0f, 1.0f};
  q.alongMax = q.dyMax = q.dyMin = F(0x7149f2ca);
  return q;
}

void SetLine(SegQuery& q, const Vec3& origin, const Vec3& dir) {
  q.origin = origin;
  q.flatOrigin = {origin.x, 0.0f, origin.z};
  q.dir = dir;
  const XZ f = NormXZ_MaxZ0X(sf(dir.x), sf(dir.z));
  q.flatDir = {float(f.x), 0.0f, float(f.z)};
  const sf L = 250.0f;
  q.end = {float(sf(q.dir.x) * L + q.origin.x), float(sf(q.dir.y) * L + q.origin.y),
           float(sf(q.dir.z) * L + q.origin.z)};
  q.flatEnd = {float(sf(q.flatDir.x) * L + q.flatOrigin.x), float(sf(q.flatDir.y) * L + q.flatOrigin.y),
               float(sf(q.flatDir.z) * L + q.flatOrigin.z)};
  const XZ p = NormXZ_MaxZ0X(sf(q.flatDir.z), -sf(q.flatDir.x));
  q.perp = {float(p.x), 0.0f, float(p.z)};
}

void Bind(SegQuery& q, const Entry& e, SegLookup& world) {
  SegPath p;
  if (!world.bind(e.handle, &p)) return;
  p.entry = &e;
  q.path = p;
}

bool Segment(const SegQuery& q, int32_t i, Vec3* p, float* s, float* len, bool ahead, float g9a88, float g9a8c) {
  const CurveXform& x = *q.path.x;
  const Vec3 p0 = launch::ControlPointWorld(x, i);
  const Vec3 p1 = launch::ControlPointWorld(x, int32_t(uint32_t(i + 1) % x.curve.npts));
  const float L = Len(p0 - p1);
  *len = L;
  const bool flat = q.flat & 1;
  if (!(L >= F(0x3a83126f))) {
    const sf h = 0.5f;
    *p = {float((sf(p1.x) - p0.x) * h + p0.x), float((sf(p1.y) - p0.y) * h + p0.y),
          float((sf(p1.z) - p0.z) * h + p0.z)};
    *s = 0.5f;
  } else {
    const XZ d = NormXZ_MaxZ0X(sf(p1.x) - p0.x, sf(p1.z) - p0.z);
    const sf dot = d.z * q.flatDir.z + d.x * q.flatDir.x;
    const sf lo = F(0x3a83126f), hi = F(0x3f7fbe77);
    // The flat parameter starts as the segment length: 0x30d4880 leaves it when the segments are parallel.
    float sFlat = L;
    if (flat) {
      Vec3 a, b;
      float sb;
      ClosestSegmentSegment(&a, &b, &sFlat, &sb, {p0.x, 0.0f, p0.z}, {p1.x, 0.0f, p1.z}, q.flatOrigin, q.flatEnd);
      sFlat = float(fmin_sse(fmax_sse(sf(sFlat), lo), hi));
    }
    Vec3 a{}, b;
    float sa = 0.0f, sb;
    ClosestSegmentSegment(&a, &b, &sa, &sb, p0, p1, q.origin, q.end);
    *p = a;
    const sf s3 = fmin_sse(fmax_sse(sf(sa), lo), hi);
    *s = float(s3);
    if (flat) {
      const sf w = Ramp(float(fabs_bits(dot)), g9a88, g9a8c);
      const sf m = (s3 - sFlat) * w + sFlat;
      *s = float(m);
      *p = {float((sf(p1.x) - p0.x) * m + p0.x), float((sf(p1.y) - p0.y) * m + p0.y),
            float((sf(p1.z) - p0.z) * m + p0.z)};
    }
  }
  if (!ahead) return true;
  const sf dx = sf(p->x) - q.origin.x, dz = sf(p->z) - q.origin.z;
  const sf dy = flat ? sf(0.0f) : sf(p->y) - q.origin.y;
  const Vec3& v = flat ? q.flatDir : q.dir;
  return (sf(v.y) * dy + sf(v.x) * dx) + sf(v.z) * dz >= sf(0.0f);
}

uint32_t Collect(const SegQuery& q, SegCandidate* out, uint32_t max, float g9a88, float g9a8c, RefLookup& world) {
  const CurveXform& x = *q.path.x;
  int32_t segs = x.curve.npts;
  if (!(x.curve.flags & 1)) segs -= 1;
  uint32_t n = 0;
  sf acc = 0.0f;
  for (int32_t i = 0; i < segs; ++i) {
    if (n >= max) return n;
    Vec3 p;
    float s, len;
    const bool ok = Segment(q, i, &p, &s, &len, false, g9a88, g9a8c);
    const sf prev = acc;
    acc = acc + len;
    if (!ok || (!(len >= F(0x3a83126f)) && segs > 1)) continue;
    const sf dx = sf(p.x) - q.origin.x, dy = sf(p.y) - q.origin.y, dz = sf(p.z) - q.origin.z;
    const sf lat = (dy * q.perp.y + dx * q.perp.x) + dz * q.perp.z;
    const sf along = (dy * q.flatDir.y + dx * q.flatDir.x) + dz * q.flatDir.z;
    if (fabs_bits(lat) > q.lateral) continue;
    if (!(dy >= q.dyMin) || dy > q.dyMax) continue;
    if (along > q.alongMax || !(along >= q.alongMin)) continue;
    const float t = zip::CurveAdvance(x.curve, 0.0f, float(sf(len) * s + prev), false, nullptr);
    SegCandidate& c = out[n++];
    c.e = *q.path.entry;
    c.e.t = t;
    UpdateRef(c.e, world);
    c.dist = float(Len_MaxYZX({float(dx), float(dy), float(dz)}));
    c.lateral = float(lat), c.dy = float(dy), c.along = float(along);
    c.compHandle = q.path.compHandle;
  }
  return n;
}

}  // namespace msm2::ledge
