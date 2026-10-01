#include <cstring>

#include "msm2/launch_gather.h"
#include "msm2/math.h"

namespace msm2::launch {

namespace {

constexpr uint32_t kPriority = 1u << 20;

bool Priority(const PerchRecord& r) { return r.PathFlags[0] & kPriority; }

float Dot(const Vec3& a, const Vec3& b) { return (a.x * b.x + a.y * b.y) + a.z * b.z; }

RankView MakeView(const PerchRecord& r, const TargetingView& v) {
  const float x = r.Target.x - v.AltOrigin.x, y = r.Target.y - v.AltOrigin.y, z = r.Target.z - v.AltOrigin.z;
  RankView o;
  o.PlaneA = Dot({x, y, z}, v.PlaneA);
  o.Facing = Dot({x, y, z}, v.Facing);
  o.Dy = y;
  o.Dir = {x, y, z};
  const float m = fmax_sse(fmax_sse(fabs_bits(y), fabs_bits(z)), fabs_bits(x));
  if (m > 0.0f) {
    const float s = 1.0f / m;
    const float ys = y * s, zs = z * s, xs = x * s;
    const float k = 1.0f / float(sqrt_ss((ys * ys + xs * xs) + zs * zs));
    o.Dir = {k * xs, k * ys, k * zs};
  }
  return o;
}

// 0x10c4db0
void HeightReorder(PerchTargeting& t, RankView* rv, const TargetingView& v) {
  const float lo = v.F1f4 == 0 ? FloatFromBits(0x3fa66666) : FloatFromBits(0x3f8ccccd);
  const float hi = v.F1f4 == 0 ? FloatFromBits(0x40133333) : FloatFromBits(0x3f8ccccd);
  uint32_t i = 0;
  while (i < t.Count - 1) {
    const uint32_t n = t.Count;
    const PerchRecord& a = t.Records[i];
    const float ha = a.Target.y;
    uint32_t j = i + 1;
    for (; j < n; j++) {
      const PerchRecord& b = t.Records[j];
      const float hb = b.Target.y;
      if (ha > hb - FloatFromBits(0x3d4ccccd)) continue;
      if (a.Dist > b.Dist - 0.25f) continue;
      const float w = Sat((fmin_sse(a.Dist, b.Dist) - 10.0f) * FloatFromBits(0x3d4ccccd));
      const float dz = a.Target.z - b.Target.z, dx = a.Target.x - b.Target.x;
      const float m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
      const float s = 1.0f / m;
      const float zs = s * dz, xs = s * dx;
      const float r = float(sqrt_ss(zs * zs + xs * xs)) * m;
      const float len = 0.0f < m ? r : 0.0f;
      if (len > w * 0.5f + 1.0f) continue;
      if (hb - ha > (hi - lo) * w + lo) continue;
      if (fabs_bits(rv[i].PlaneA - rv[j].PlaneA) > w * FloatFromBits(0x3e4ccccc) + FloatFromBits(0x3e99999a))
        continue;
      MoveRecord(t, rv, i, j);
      break;
    }
    if (j == t.Count) i++;
  }
}

// 0x10c47d0
void DirectionReorder(PerchTargeting& t, RankView* rv, const TargetingView& v) {
  const float fov = v.OverrideAngle * FloatFromBits(0x3c360b61);
  const float yawMax = fov * FloatFromBits(0x3d0efa35);
  const float pitchMax = fov * FloatFromBits(0x3db2b8c2);
  uint32_t i = 0;
  while (i < t.Count - 1) {
    uint32_t j = i + 1;
    for (; j < t.Count; j++) {
      const PerchRecord &a = t.Records[i], &b = t.Records[j];
      const float margin = Priority(b) && !Priority(a) ? 4.0f : FloatFromBits(0x3dcccccd);
      if (!(a.Dist - margin >= b.Dist)) continue;
      const RankView &va = rv[i], &vb = rv[j];
      if (!((va.Dir.y * vb.Dir.y + va.Dir.x * vb.Dir.x) + va.Dir.z * vb.Dir.z >= FloatFromBits(0x3f4ccccd))) continue;
      const float gap = fmax_sse(a.Dist - b.Dist, 0.0f);
      if (!(gap >= 2.0f) && a.Target.y - b.Target.y > Sat(gap - 1.0f) * 1.5f + 0.5f) continue;
      const float ya = Atan2(va.Dir.x, va.Dir.z), yb = Atan2(vb.Dir.x, vb.Dir.z);
      const float pa = NegElev(va.Dir), pb = NegElev(vb.Dir);
      if (fabs_bits(WrapPi(ya - yb)) >= yawMax) continue;
      if (!(fabs_bits(WrapPi(pa - pb)) >= (pa < pb ? yawMax : pitchMax))) {
        MoveRecord(t, rv, i, j);
        break;
      }
    }
    if (j == t.Count) i++;
  }
}

}  // namespace

void MoveRecord(PerchTargeting& t, RankView* rv, uint32_t from, uint32_t to) {
  const PerchRecord rec = t.Records[from];
  const RankView view = rv[from];
  for (uint32_t i = from + 1; i <= to; i++) {
    std::memcpy(&t.Records[i - 1], &t.Records[i], sizeof(PerchRecord));
    rv[i - 1] = rv[i];
  }
  std::memcpy(&t.Records[to], &rec, sizeof(PerchRecord));
  rv[to] = view;
  const float prev = t.Records[to - 1].Score;
  const float next = to < t.Count - 1 ? t.Records[to + 1].Score : prev - FloatFromBits(0x3dcccccd);
  t.Records[to].Score = fmin_sse(fmax_sse(prev - FloatFromBits(0x3ba3d70a), next), prev);
}

void RankDefault(PerchTargeting& t, const TargetingView& v) {
  RankView rv[10];
  for (uint32_t i = 0; i < t.Count; i++) rv[i] = MakeView(t.Records[i], v);
  if (t.Target.Selected) {
    for (uint32_t i = 0; i < t.Count - 1; i++) {
      if (t.Records[i].Id != t.Target.Id) continue;
      const PerchRecord &a = t.Records[i], &b = t.Records[i + 1];
      if (!Priority(a) && Priority(b) &&
          !((a.Score - a.BuildScore) * FloatFromBits(0x3e4ccccd) + a.BuildScore >= b.Score))
        MoveRecord(t, rv, i, i + 1);
      break;
    }
  }
  HeightReorder(t, rv, v);
  DirectionReorder(t, rv, v);
  bool below = false;
  for (int32_t i = int32_t(t.Count) - 1; i >= 0; i--) {
    PerchRecord& r = t.Records[i];
    if (!Priority(r)) {
      below = true;
    } else if (below) {
      r.Selected = 1;
      below = false;
    }
  }
}

void PostFilter(PerchTargeting& t, const TargetingView& v, PostQueries& q) {
  if (t.Count == 0) return;
  if (!t.AltBuilder) {
    RankDefault(t, v);
  } else {
    for (uint32_t i = 0; i < t.Count; i++) {
      PerchRecord& r = *t.Ranked[i];
      if (!r.Selected || r.Kind == 4 || !q.LedgeSnap(r)) continue;
      ledge::Entry e;
      std::memcpy(&e, r.LedgeData, sizeof e);
      r.Target = e.point;
      r.Adjusted = r.Target;
      r.Normal = e.side;
      r.Dir = e.tangent;
    }
  }
  if (v.Ground1e6) {
    const ledge::Entry stand = q.StandingLedge();
    for (uint32_t i = 0; i < t.Count; i++) {
      PerchRecord& r = t.Records[i];
      if (!r.Selected || r.Kind == 4) continue;
      const float len = Dist(stand.point, r.Target);
      const float dot = (stand.tangent.y * r.Dir.y + stand.tangent.x * r.Dir.x) + stand.tangent.z * r.Dir.z;
      const float ad = fabs_bits(dot);
      if (len > (ad + ad) + 3.0f) continue;
      if (q.OnLedge(r, stand.handle)) r.Selected = 0;
    }
  }
  for (uint32_t i = 0; i < t.Count; i++) {
    PerchRecord& r = t.Records[i];
    if (!r.Selected) continue;
    Vec3 s;
    float rad;
    float radius = 0.0f;
    if (q.HeroBounds(&s, &rad))
      radius = fmax_sse(fmax_sse(fabs_bits(s.z), fabs_bits(s.y)), fabs_bits(s.x)) * rad;
    if (!q.SphereOk(r.Target, radius)) r.Selected = 0;
  }
}

}  // namespace msm2::launch
