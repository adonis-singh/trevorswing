// HeroPerchTargeting candidate building: the default candidate builder 0x10c3490 and its base score
// 0x1456be0 (docs/re/pointlaunch.md section 6).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch_select.h"
#include "msm2/ledge.h"

namespace msm2::launch {

// ZipToPerchScoringPriorityMode (reflection, 0x60).
struct PerchMode {
  uint8_t pad00[8];
  float AngleUpMin, AngleUpMid, AngleUpMax, AngleUpMidValue, AngleUpMinScore;  // +0x08
  float AngleDownMin, AngleDownMax, AngleDownBias;                              // +0x1c
  float AngleSideMin, AngleSideMax, AngleSideBias;                              // +0x28
  float RangeNear, RangeMidNear, RangeIdeal, RangeMidFar, RangeFar;             // +0x34
  float RangeScoreMid, RangeScoreFar;                                           // +0x48
  float WeightVert, WeightHorz, WeightRange;                                    // +0x50
  uint8_t pad5c[4];
};
static_assert(sizeof(PerchMode) == 0x60 && offsetof(PerchMode, AngleDownMin) == 0x1c &&
              offsetof(PerchMode, RangeNear) == 0x34 && offsetof(PerchMode, WeightRange) == 0x58);

// ZipToPerchScoringPriorityCommonData (reflection, 0x30), targeting +0x60.
struct PerchCommon {
  uint8_t pad00[8];
  float PersistScale, PersistScaleGround;               // +0x08
  float PersistTimeBonusMax, PersistTimeBonusMaxGround;  // +0x10
  float PersistTimeBonusDuration;                        // +0x18
  float PriorityBonusMax, PriorityAngleBias;             // +0x1c
  float CPLPenaltyAngleMin, CPLPenaltyAngleMax, CPLPenaltyMax;  // +0x24
};
static_assert(sizeof(PerchCommon) == 0x30 && offsetof(PerchCommon, CPLPenaltyMax) == 0x2c);

// Per-frame view data, targeting +0xf28 (first 0x200 bytes).
struct TargetingView {
  uint8_t pad00[0x10];
  Vec3 AimDir;  // +0x10
  uint8_t pad1c[0x14];
  Vec3 Eye;  // +0x30 distance origin
  uint8_t pad3c[4];
  Vec3 PlaneA;  // +0x40 segment view test plane normals
  uint8_t pad4c[4];
  Vec3 PlaneB;  // +0x50
  uint8_t pad5c[4];
  Vec3 Facing;  // +0x60 -> record +0x110
  uint8_t pad6c[4];
  Vec3 AltOrigin;  // +0x70 angle origin of the alternate builder
  uint8_t pad7c[4];
  float Basis[9];  // +0x80 columns of the screen basis (side, up, forward)
  uint8_t padA4[0x30];
  Vec3 Origin;  // +0xd4 angle origin
  uint8_t padE0[4];
  Vec3 Forward;  // +0xe4
  uint8_t padF0[0xbc];
  float MinHeight;  // +0x1ac
  uint8_t pad1b0[0x10];
  Vec3 Normal;  // +0x1c0 sweep origin offset direction; with F1e3 and y < 0.7 the sweep up direction
  uint8_t pad1cc[0x15];
  uint8_t F1e1;  // +0x1e1 sweep origin: add 0.25 * Normal
  uint8_t pad1e2;
  uint8_t F1e3, F1e4;  // +0x1e3 either: wider facing limit (-0.5)
  uint8_t pad1e5;
  uint8_t Ground1e6, Ground1e7, Ground1e8;  // +0x1e6 any: ground persist values
  uint8_t pad1e9[6];
  uint8_t NoPriorityBonus;  // +0x1ef alternate builder: no +3 for LedgePath flag 21
  uint8_t pad1f0[0x10];
};
static_assert(sizeof(TargetingView) == 0x200 && offsetof(TargetingView, Basis) == 0x80 &&
              offsetof(TargetingView, AltOrigin) == 0x70 && offsetof(TargetingView, NoPriorityBonus) == 0x1ef &&
              offsetof(TargetingView, Origin) == 0xd4 && offsetof(TargetingView, MinHeight) == 0x1ac &&
              offsetof(TargetingView, Ground1e6) == 0x1e6);

// Candidate context the gather passes to the builders (gather stack +0x30).
struct CandidateCtx {
  uint64_t Mode;     // +0x00 PerchMode*
  ledge::Entry Ledge;  // +0x08 copied to record +0x58
  uint32_t Segment;  // +0x4c -> record +0xa8
  uint64_t Entity;   // +0x50
  uint64_t Comp;     // +0x58 LedgePathComponent*
  uint64_t Path;     // +0x60
  uint32_t PointCount;
  uint8_t pad6c[4];
  uint64_t LockEntity;     // +0x70 entity of targeting +0xf90
  uint64_t TargetEntity;   // +0x78 entity of the current target (0 = none)
  uint32_t TargetSegment;  // +0x80 current target record +0xa8 (-1 = none)
  uint8_t Closed;          // +0x84
  uint8_t pad85[3];
};
static_assert(sizeof(CandidateCtx) == 0x88 && offsetof(CandidateCtx, Segment) == 0x4c &&
              offsetof(CandidateCtx, LockEntity) == 0x70 && offsetof(CandidateCtx, Closed) == 0x84);
inline Vec3 CtxVec(const CandidateCtx& c, size_t off) {
  Vec3 v;
  __builtin_memcpy(&v, reinterpret_cast<const uint8_t*>(&c.Ledge) + off - 8, sizeof v);
  return v;
}
inline constexpr size_t kCtxPos = 0x0c, kCtxNormal = 0x18, kCtxDir = 0x24;

// World queries of the builder, in call order.
struct BuildQueries {
  virtual bool CustomBlocked(uint64_t entity) = 0;  // kind 5: LedgePathCylinderCrawl 0xb1f8d50 with +0xb0 bit 1
  // Alternate builder: PerchTargetingOverride component 0xb1f47b0 (false = none), OverrideHorizontalAngle
  // +0x48 and OverrideVerticalAngle +0x4c.
  virtual bool TargetingOverride(uint64_t entity, float* horz, float* vert) = 0;
  virtual uint64_t CustomLaunch(uint64_t entity) = 0;  // CustomPointLaunch component 0xb1f88f0, 0 = none
  virtual bool CustomLaunchPoint(Vec3& p, uint64_t cpl) = 0;  // 0x10c5ec0(targeting, &p, cpl)
  virtual void LedgeAdjust(Vec3& adjusted, Vec3& p, Vec3& dir) = 0;  // kind 5: 0x10bf080
  virtual bool Blocked(const Vec3& p) = 0;                            // kind 5: 0x146ad80(&p, 0)
  virtual bool CustomLaunchForward(uint64_t cpl, Vec3* fwd) = 0;      // 0xf98190: false = none; row 2
  virtual void Insert(const PerchRecord& r) = 0;                      // 0x10becc0(t, &r, t.Records, &t.Count, 10)
};

// 0x10becc0: inserts cand into recs (count entries, ranked by Score, highest first; a candidate passes
// entries with a strictly lower score). Appends while count < max. Returns whether cand was appended or
// moved an entry. The original copies records through LedgeRef assignment 0xfa5260, which does not copy
// ledge bytes +0x01..+0x27 (record +0x59..+0x7f; recomputed from the entity for entity type 4), +0x41..+0x43
// (record +0x99..+0x9b) nor the record padding +0xb9..+0xbb, +0x12a..+0x12f: those bytes of moved entries
// are stack contents there.
bool InsertRanked(PerchRecord* recs, uint32_t& count, const PerchRecord& cand, uint32_t max);

// 0x1456be0: base score of a record from the direction v (view basis cam) and r.Dist; 0 without a mode.
float PerchBaseScore(const PerchRecord& r, const Vec3& v, const float* cam, const PerchMode* m);

// 0x10c3490: builds the candidate of c and inserts it when it passes the view, range and world tests.
// mode is c.Mode; entityId the id of c.Entity.
void BuildCandidate(PerchTargeting& t, CandidateCtx& c, const TargetingView& v, const PerchCommon& common,
                    const PerchMode* mode, const LedgePathComponent& comp, uint32_t entityId, BuildQueries& q);

// 0x1456b40: score of the alternate builder from r.Facing (acosf) and r.Dist (distance along view +0x60).
float PerchAltScore(const PerchRecord& r, bool priority);

// 0x10c2ca0: the builder used while targeting +0xfb8 is set. Squared ranges, the PerchTargetingOverride
// angles, no lock, persist or CustomPointLaunch exit-angle terms.
void BuildCandidateAlt(PerchTargeting& t, const CandidateCtx& c, const TargetingView& v,
                       const LedgePathComponent& comp, uint32_t entityId, BuildQueries& q);

// 0x795640: control point i (0 <= i < npts) of the curve in world space.
Vec3 ControlPointWorld(const ledge::CurveXform& x, int32_t i);
// 0x3109860: curve parameter of x = segment + local parameter, Sat(x / segments).
float SegmentParam(const ledge::Curve& c, float x);

// 0x10bf3e0: view test of the segment a-b (world): true for the current target; else a sphere around the
// view origin +0x70 and the angles of the ends against view +0x60 off planes +0x50 and +0x40.
bool SegmentInView(const PerchTargeting& t, const CandidateCtx& c, const TargetingView& v, const Vec3& a,
                   const Vec3& b);

struct SegmentQueries {
  virtual Vec3 Point(int32_t i) = 0;  // 0x795640(c.Path, &p, i): ControlPointWorld
  // 0xfaa0a0(&e, handle of c.Entity, t, 0, null): handle, t, flag 0, extra 0, then the refresh 0xfa9d80.
  virtual void SetLedge(ledge::Entry& e, float t) = 0;
  virtual void RefreshLedge(ledge::Entry& e) = 0;  // 0xfaa060: the refresh 0xfa9d80
};

// 0x10c0970: whether segment c.Segment of the path passes the view tests. On true c.Ledge is the point of
// the segment nearest the view rays (flag set when LedgePath flag 3 and the point is behind the side).
bool SegmentFilter(const PerchTargeting& t, CandidateCtx& c, const TargetingView& v, const ledge::Curve& curve,
                   const LedgePathComponent& comp, SegmentQueries& q);

}  // namespace msm2::launch
