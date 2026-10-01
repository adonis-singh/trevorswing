#include "msm2/launch_gather.h"
#include "msm2/math.h"

namespace msm2::launch {

namespace {

constexpr float kMinLen = FloatFromBits(0x38d1b717);  // 1e-4
constexpr float kRay = FloatFromBits(0x437a0000);     // 250
constexpr float kParallel = FloatFromBits(0x3f6147ae);  // 0.88
constexpr float kParallelScale = FloatFromBits(0x41480003);

float Dot(const Vec3& a, const Vec3& b) { return (a.x * b.x + a.y * b.y) + a.z * b.z; }

// Facing of the end v projected off the plane with normal n (d = Dot(v, n)).
float ProjectedFacing(const Vec3& v, float d, const Vec3& n, const Vec3& f) {
  const Vec3 u = Norm({v.x - d * n.x, v.y - d * n.y, v.z - d * n.z});
  return (f.x * u.x + f.y * u.y) + f.z * u.z;
}

// Inline XZ normalize: m = max(max(|z|, 0), |x|); unchanged when m is not positive.
void NormXZ(float x, float z, float* ox, float* oz) {
  const float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
  if (!(m > 0.0f)) {
    *ox = x;
    *oz = z;
    return;
  }
  const float inv = 1.0f / m;
  const float a = inv * x, b = inv * z;
  const float k = 1.0f / float(sqrt_ss(b * b + a * a));
  *ox = k * a;
  *oz = k * b;
}

}  // namespace

int32_t CurvePointIndex(const ledge::Curve& c, int32_t i) {
  const int32_t n = c.npts, k = c.k0;
  const int32_t pos = i > 0 ? i : 0;
  if (!(c.flags & 1)) return pos < n - 1 ? pos : n - 1;
  if (k == 0) return (n + i % n) % n;
  if (!(i > k)) return pos;
  return k + (pos - k) % (n - k);
}

Vec3 ControlPointWorld(const ledge::CurveXform& x, int32_t i) {
  const Vec3 p = x.curve.pts[CurvePointIndex(x.curve, i)];
  const Vec4* r = x.m.r;
  return {(p.y * r[1].x + p.x * r[0].x) + (p.z * r[2].x + r[3].x),
          (p.y * r[1].y + p.x * r[0].y) + (p.z * r[2].y + r[3].y),
          (p.y * r[1].z + p.x * r[0].z) + (p.z * r[2].z + r[3].z)};
}

float SegmentParam(const ledge::Curve& c, float x) {
  int32_t n = c.npts;
  if (!(c.flags & 1)) n -= 1;
  return Sat(x / float(n));
}

bool SegmentInView(const PerchTargeting& t, const CandidateCtx& c, const TargetingView& v, const Vec3& a,
                   const Vec3& b) {
  if (c.TargetEntity && c.Entity == c.TargetEntity && c.Segment == c.TargetSegment) return true;
  const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
  const float m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const float inv = 1.0f / m;
  const float x = dx * inv, y = dy * inv, z = dz * inv;
  const float len = float(sqrt_ss((y * y + x * x) + z * z)) * m;
  const float L = 0.0f < m ? len : 0.0f;
  if (!(L >= kMinLen)) return false;

  const Vec3 O = v.AltOrigin;
  const float mx = (b.x + a.x) * 0.5f - O.x, my = (b.y + a.y) * 0.5f - O.y, mz = (a.z + b.z) * 0.5f - O.z;
  const float r = L * 0.5f + t.CullRange;
  if ((my * my + mx * mx) + mz * mz > r * r) return false;

  const Vec3 A = {a.x - O.x, a.y - O.y, a.z - O.z}, B = {b.x - O.x, b.y - O.y, b.z - O.z};
  const Vec3 &pa = v.PlaneA, &pb = v.PlaneB, &f = v.Facing;
  const float dA = Dot(A, pa), dB = Dot(B, pa);
  if ((dA > 0.0f) == (dB > 0.0f)) {
    const float cV = ProjectedFacing(B, Dot(B, pb), pb, f), cU = ProjectedFacing(A, Dot(A, pb), pb, f);
    if (!(fmax_sse(cV, cU) >= t.CullCosHorz)) return false;
  }
  if (!(Dot(A, pb) >= 0.0f) != !(Dot(B, pb) >= 0.0f)) return true;
  const float cV = ProjectedFacing(B, dB, pa, f), cU = ProjectedFacing(A, dA, pa, f);
  return fmax_sse(cV, cU) >= t.CullCosVert;
}

bool SegmentFilter(const PerchTargeting& t, CandidateCtx& c, const TargetingView& v, const ledge::Curve& curve,
                   const LedgePathComponent& comp, SegmentQueries& q) {
  const int32_t seg = int32_t(c.Segment);
  const Vec3 p0 = q.Point(seg);
  const Vec3 p1 = q.Point((seg + 1) % int32_t(c.PointCount));
  if (!SegmentInView(t, c, v, p0, p1)) return false;

  const Vec3 O = v.Origin, F = v.Facing;
  float fx, fz;
  NormXZ(F.x, F.z, &fx, &fz);
  const Vec3 flatO = {O.x, 0.0f, O.z};
  const Vec3 flatEnd = {fx * kRay + O.x, 0.0f, fz * kRay + O.z};
  const Vec3 end = {F.x * kRay + O.x, kRay * F.y + O.y, F.z * kRay + O.z};
  const Vec3 p0f = {p0.x, 0.0f, p0.z}, p1f = {p1.x, 0.0f, p1.z};

  Vec3 flatA{}, flatB{}, nearA{}, nearB{};
  float sFlat = 0.0f, sFlatRay = 0.0f, s3 = 0.0f, s3Ray = 0.0f;
  if (!ledge::ClosestSegmentSegment(&flatA, &flatB, &sFlat, &sFlatRay, p0f, p1f, flatO, flatEnd))
    ledge::ClosestOnSegment(p0f, p1f, flatO, nullptr, &sFlat);
  if (!ledge::ClosestSegmentSegment(&nearA, &nearB, &s3, &s3Ray, p0, p1, O, end))
    nearA = ledge::ClosestOnSegment(p0, p1, O, nullptr, &s3);

  const float ex = p1.x - p0.x, ez = p1.z - p0.z;
  float ux, uz;
  NormXZ(ex, ez, &ux, &uz);
  const Vec3 flat = {ex * sFlat + p0.x, (p1.y - p0.y) * sFlat + p0.y, ez * sFlat + p0.z};
  const float w = fmin_sse(fmax_sse((fabs_bits(fx * ux + fz * uz) - kParallel) * kParallelScale, 0.0f), 1.0f);
  const Vec3 rel = {((nearA.x - flat.x) * w + flat.x) - O.x, ((nearA.y - flat.y) * w + flat.y) - O.y,
                    ((nearA.z - flat.z) * w + flat.z) - O.z};
  if (!(Dot(rel, F) >= 0.0f)) return false;

  q.SetLedge(c.Ledge, SegmentParam(curve, ((s3 - sFlat) * w + sFlat) + float(seg)));
  if (comp.Flags & (1u << 3)) {
    const Vec3 n = c.Ledge.side;
    if (!((rel.x * n.x + rel.y * n.y) + rel.z * n.z >= 0.0f)) {
      c.Ledge.flag = 1;
      q.RefreshLedge(c.Ledge);
    }
  }
  return true;
}

}  // namespace msm2::launch
