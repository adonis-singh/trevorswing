// HeroTraversalTargeting perch and zip-point candidates: what HTM vf129 0x111d9d0 (the AutoLaunchSling and
// the ledge crest) reads through 0x1148210. docs/re/webzip.md section 1.4.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch_tm.h"
#include "msm2/ledge.h"
#include "msm2/math.h"

namespace msm2::zip {

// ---- curve arc length (curve +0x20 holds nsamples cumulative arc lengths) ------------------------------
// 0x310ba40: Simpson integral of |p'(u)| over [u0, u1] of spline segment seg, with ((steps + 5) & ~3) - 2
// intervals (packed FMA in the original).
float SplineSegLength(const ledge::Spline& s, int32_t seg, float u0, float u1, int32_t steps);
// 0x310b840: arc length between u0 and u1 (whole-spline parameters in [0, 1]).
float SplineArc(const ledge::Spline& s, float u0, float u1, int32_t steps);
// 0x3109890: arc length between x0 and x1 in segment units (0 .. segments).
float CurveArc(const ledge::Curve& c, float x0, float x1, int32_t steps);
// 0x310eab0: arc length at t (clamped to [0, 1]) from the sample table; cubic curves integrate the last
// sample interval unless exact.
float CurveArcAt(const ledge::Curve& c, float t, bool exact, int32_t steps);
// 0x310edf0: curve parameter at arc length s.
float CurveParamAtArc(const ledge::Curve& c, float s, bool exact);
// 0x3108c00: parameter dist along the curve from t0 (looping curves wrap from k0). *moved (may be null)
// gets the distance actually moved.
float CurveAdvance(const ledge::Curve& c, float t0, float dist, bool exact, float* moved);

// ---- ledge point of a LedgePath --------------------------------------------------------------------------
// 0xfa0670 with mode bits 1 and 8 only (the callers here pass 1 or 9): the point of the path best aligned
// with the ray P + d (each segment's closest point to the ray, blended with its closest point to the ray's
// horizontal projection by how parallel the two are). Writes the curve parameter and the side flag (mode 8
// clear: the side is flipped to face d; set: paths facing away are skipped). False: no segment qualifies.
bool PickLedgePoint(float* t, uint8_t* flag, const ledge::CurveXform& x, const Vec3& P, const Vec3& d,
                    uint32_t mode);

struct PathQueries : ledge::RefLookup {
  // The handle a LedgeRef stores for the entity of x: 0x34d2b10 of 0x28a8970(x.entity), or of null when x
  // has bit 12 of +0x5c.
  virtual uint64_t PathHandle(const ledge::CurveXform& x) = 0;
  // 0xfa1470's lookup of src.handle: the entity's transform when its type byte +0x5f is 4 and it has a
  // LedgePath component (ClassInfo 0xb1f8b70), else null.
  virtual const ledge::CurveXform* Path(uint64_t handle, const launch::LedgePathComponent** comp) = 0;
};

// 0xfa1530: out = the ledge point of path x (kind 4: t = 0.5 with src's flag) through SetRef 0xfaa0a0.
bool LedgeAt(ledge::Entry& out, const ledge::Entry& src, const launch::LedgePathComponent& comp,
             const ledge::CurveXform& x, const Vec3& P, const Vec3& d, uint32_t mode, PathQueries& q);
// 0xfa1470: LedgeAt on the path src.handle resolves to; false without one.
bool LedgeAtRef(ledge::Entry& out, const ledge::Entry& src, const Vec3& P, const Vec3& d, uint32_t mode,
                PathQueries& q);

}  // namespace msm2::zip
