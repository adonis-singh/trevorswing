#include <cstring>

#include "msm2/launch_gather.h"
#include "msm2/math.h"

namespace msm2::launch {

namespace {

constexpr float kDeg = FloatFromBits(0x42652ee0);
constexpr float kMinSpan = FloatFromBits(0x38d1b717);  // 1e-4
constexpr int kModeFloats = 21;                         // +0x08..+0x5b
constexpr float kForcedScore = FloatFromBits(0x461c4000);  // 10000

float* ModeFloats(PerchMode& m) { return &m.AngleUpMin; }
const float* ModeFloats(const PerchMode& m) { return &m.AngleUpMin; }

}  // namespace

void SelectMode(PerchMode& out, const PerchModeSet& s, const Vec3& facing, bool traversing) {
  const float pitch = NegElev(facing) * kDeg;
  const float a = fabs_bits(pitch);
  const PerchMode* src = &s.Standard;
  if (traversing && !(a > s.TraversePitchMax)) {
    const float lo = s.TraversePitchMin;
    if (!(a >= lo)) {
      src = &s.Traverse;
    } else {
      const float span = s.TraversePitchMax - lo;
      float w;
      if (fabs_bits(span) > kMinSpan)
        w = fmin_sse(fmax_sse((pitch - lo) / span, 0.0f), 1.0f);
      else if (!(pitch >= lo))
        w = 0.0f;
      else
        w = lo < pitch ? 1.0f : 0.5f;
      const float *A = ModeFloats(s.Standard), *B = ModeFloats(s.Traverse);
      float* o = ModeFloats(out);
      for (int k = 0; k < kModeFloats; k++) o[k] = (A[k] - B[k]) * w + B[k];
      return;
    }
  }
  std::memcpy(ModeFloats(out), ModeFloats(*src), kModeFloats * sizeof(float));
}

void Gather(PerchTargeting& t, const TargetingView& v, const PerchModeSet& set, bool traverseGlobal,
            GatherQueries& q) {
  if (v.NoGather || (v.NoGatherA && v.NoGatherB)) {
    t.Target.Selected = 0;
    return;
  }
  const uint64_t standing = q.Standing();
  int32_t n = 0;
  const ledge::Entry* list = q.List(&n);
  PerchMode mode{};
  SelectMode(mode, set, v.Facing, v.Traversing || traverseGlobal);

  CandidateCtx c{};
  c.LockEntity = q.ResolveId(t.LockId);
  c.TargetEntity = t.Target.Selected ? q.ResolveId(t.Target.Id) : 0;
  c.TargetSegment = t.Target.Selected ? t.Target.Segment : 0xffffffffu;
  c.Mode = reinterpret_cast<uint64_t>(&mode);
  const bool alt = t.AltBuilder != 0;
  for (int32_t i = 0; i < n; i++) {
    const uint64_t entity = q.Resolve(list[i].handle);
    const uint64_t comp = entity ? q.LedgePath(entity) : 0;
    c.Entity = entity;
    c.Comp = comp;
    const uint64_t curve = entity ? q.Curve(entity) : 0;
    c.Path = curve;
    c.Closed = curve ? q.CurveData(curve).curve.flags & 1 : 0;
    c.PointCount = curve ? q.CurveData(curve).curve.npts : 0;
    if (!comp || !curve || int32_t(c.PointCount) < 2) continue;
    const LedgePathComponent& lp = q.Component(comp);
    if (lp.Kind == 0 || entity == standing || t.ExcludeId == q.EntityId(entity)) continue;
    if (t.OnlyFlag22 && !(lp.Flags >> 22 & 1)) continue;
    if (lp.Kind == 4) {
      q.SetLedge(c.Ledge, entity, 0.5f);
      c.Segment = 0;
      q.Build(t, c, alt);
      continue;
    }
    const int32_t segs = c.Closed ? int32_t(c.PointCount) : int32_t(c.PointCount) - 1;
    for (int32_t s = 0; s < segs; s++) {
      c.Segment = uint32_t(s);
      if (q.Filter(t, c)) q.Build(t, c, alt);
    }
  }

  const uint64_t forced = q.ResolveId(t.ForcedId);
  if (forced) {
    const uint64_t comp = q.LedgePath(forced);
    if (comp) {
      const LedgePathComponent& lp = q.Component(comp);
      PerchRecord r;
      std::memset(&r, 0, sizeof r);
      ledge::Entry e{};
      q.SetLedge(e, forced, 0.5f);
      std::memcpy(reinterpret_cast<uint8_t*>(&r) + offsetof(PerchRecord, LedgeData), &e, sizeof e);
      r.Id = q.EntityId(forced);
      r.Segment = 0;
      r.Target = r.Adjusted = r.Normal = r.Dir = e.point;
      r.Dist = r.Facing = 1.0f;
      r.Type = 2;
      r.Kind = lp.Kind;
      r.PathFlags[0] = lp.Flags;
      r.PathFlags[1] = lp.Flags2;
      r.Score = r.BuildScore = kForcedScore;
      r.Selected = 1;
      q.Insert(t, r);
    }
  }
  q.PostFilter(t);
}

}  // namespace msm2::launch
