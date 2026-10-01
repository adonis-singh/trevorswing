// HeroTraversalTargeting perch and zip-point candidates: what HTM vf129 0x111d9d0 (the AutoLaunchSling and
// the ledge crest) reads through 0x1148210. docs/re/webzip.md section 3.3.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch_issue.h"
#include "msm2/launch_select.h"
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

// A record's +0x58 .. +0x9c holds the LedgeRef of its ledge point.
ledge::Entry LoadEntry(const launch::PerchRecord& r);
void StoreEntry(launch::PerchRecord& r, const ledge::Entry& e);

// ---- targeting frame context ---------------------------------------------------------------------------
// HeroTraversalTargeting +0x40 .. +0x268 as the context fill 0x11414b0 leaves it (offsets below are targeting
// offsets).
struct PerchCtx {
  uint8_t pad40[0x14];
  Mat4 hero;          // +0x54 hero world matrix (+0x84 position)
  Mat4 cam;           // +0x94 camera matrix (+0xb4 forward row)
  uint8_t padD4[0x54];
  Vec3 eye;           // +0x128 eye position
  uint8_t pad134[4];
  Vec3 camFwd;        // +0x138 camera forward, XZ only
  uint8_t pad144[4];
  Vec3 vel;           // +0x148 hero velocity
  Vec3 velN;          // +0x154 Norm(vel)
  Vec3 velDir;        // +0x160 XZ direction of vel
  Vec3 velSide;       // +0x16c (z, 0, -x) of velDir
  float speed;        // +0x178 |vel|
  float speedXZ;      // +0x17c
  float elev;         // +0x180 velocity elevation, degrees
  Vec3 stick;         // +0x184 stick world direction
  Vec3 stick2;        // +0x190
  Vec3 stick3;        // +0x19c
  uint8_t pad1a8[0xc];
  Vec3 side;          // +0x1b4 perpendiculars of the stick directions
  Vec3 side2;         // +0x1c0
  Vec3 side3;         // +0x1cc
  float stickMag;     // +0x1d8 stick magnitude
  Vec3 attach;        // +0x1dc swing attach point
  uint8_t pad1e8[0xc];
  float swingY;       // +0x1f4 SwingDriver +0x580 floor height
  float gravUp;       // +0x1f8 jump driver 0xb247140 +0x24c gravity (1 without it)
  float gravDown;     // +0x1fc jump driver +0x250 gravity target (1 without it)
  uint8_t pad200[0x3e];
  uint8_t hasZipComp;   // +0x23e component 0xb24b850
  uint8_t hasGravComp;  // +0x23f component 0xb247140
  uint8_t pad240[2];
  uint8_t alt;          // +0x242 [cache+0x250] +0x76f bit 5: the type-2 builder runs
  uint8_t pad243[0xd];
  uint8_t noPerch;      // +0x250 no builder runs
  uint8_t pad251;
  uint8_t noNear;       // +0x252 lock 0x21: the near-ledge gather 0x11429c0 does not run
  uint8_t pad253[9];
  uint32_t skipId;      // +0x25c entity the near-ledge gather skips (packed handle)
  float skipTime;       // +0x260
  uint8_t pad264[4];
};
static_assert(sizeof(PerchCtx) == 0x228 && offsetof(PerchCtx, hero) == 0x54 - 0x40 &&
              offsetof(PerchCtx, eye) == 0x128 - 0x40 && offsetof(PerchCtx, speed) == 0x178 - 0x40 &&
              offsetof(PerchCtx, side) == 0x1b4 - 0x40 && offsetof(PerchCtx, attach) == 0x1dc - 0x40 &&
              offsetof(PerchCtx, swingY) == 0x1f4 - 0x40 && offsetof(PerchCtx, hasZipComp) == 0x23e - 0x40 &&
              offsetof(PerchCtx, alt) == 0x242 - 0x40 && offsetof(PerchCtx, noPerch) == 0x250 - 0x40 &&
              offsetof(PerchCtx, stickMag) == 0x1d8 - 0x40 && offsetof(PerchCtx, noNear) == 0x252 - 0x40 &&
              offsetof(PerchCtx, skipId) == 0x25c - 0x40);

// Targeting +0x9b10 .. +0x1338c: the frame's records and the two ranked pointer lists.
struct PerchPool {
  launch::PerchRecord rec[0x80];  // +0x9b10
  uint32_t count;                 // +0x13310
  uint8_t pad13314[0x14];
  launch::PerchRecord* alt[4];    // +0x13328 type 2 (0x114f6c0), best score first
  uint32_t nAlt;                  // +0x13348
  uint8_t pad1334c[0x2c];
  launch::PerchRecord* near[2];   // +0x13378 type 1 (0x1150be0)
  uint32_t nNear;                 // +0x13388
};
static_assert(offsetof(PerchPool, count) == 0x13310 - 0x9b10 && offsetof(PerchPool, alt) == 0x13328 - 0x9b10 &&
              offsetof(PerchPool, nAlt) == 0x13348 - 0x9b10 && offsetof(PerchPool, near) == 0x13378 - 0x9b10 &&
              offsetof(PerchPool, nNear) == 0x13388 - 0x9b10);

// The candidate entity as 0x114f6c0 reads it.
struct PerchEntity {
  const ledge::CurveXform* xform;  // +0x00 transform (the first 0x80 bytes are read), null for none
  uint16_t index;                  // +0x08
  uint8_t pad0a[2];
  uint32_t serial;                 // +0x0c
};
static_assert(sizeof(PerchEntity) == 0x10);

// 0x39c130: world bounding sphere (centre, radius) of a transform; null: (0, -1048576, 0), 0.
Vec4 Bounds(const ledge::CurveXform* x);
// 0x1141450: ranks r into list (count n, at most max) by Score, best first. True when r went in or moved
// another record.
bool InsertRecord(launch::PerchRecord** list, uint32_t& n, uint32_t max, launch::PerchRecord* r);
// 0x1152e20: with the zip component, whether the hero can still reach p from the current swing.
bool SwingReach(const PerchCtx& c, const Vec3& p);
// 0x1150be0: type-1 record (the ledge point along the stick) into PerchPool::near.
bool BuildNear(const PerchCtx& c, PerchPool& pool, launch::PerchRecord& rec, const ledge::Entry& src,
               PathQueries& q);
// 0x114f6c0: type-2 record (the ledge point along the velocity, seen from the eye) into PerchPool::alt.
bool BuildAlt(const PerchCtx& c, PerchPool& pool, launch::PerchRecord& rec, const ledge::Entry& src,
              const launch::LedgePathComponent& comp, const PerchEntity& ent, PathQueries& q);

struct PerchWorld : PathQueries {
  // 0xf2f5b0 + 0x34d2d20: the entity the hero stands on, null for none.
  virtual const PerchEntity* Standing() = 0;
  // 0x34d2d20 of a hunter entry's handle and its LedgePath component (0x29bd860 / 0x29bea20, ClassInfo
  // 0xb1f8b70). Null entity: the handle resolves to nothing; null *comp: no component.
  virtual const PerchEntity* Entity(uint64_t handle, const launch::LedgePathComponent** comp) = 0;
};
// Targeting +0x13ec0 / +0x14394 / +0x15030: the type-2 perch the selection 0x1148210 returns.
struct PerchPick {
  launch::PerchRecord rec;  // +0x13ec0
  uint32_t count;           // +0x14394
  bool issued;              // +0x15030 sweeps issued, collected by the next selection
};
// 0x1149db0: for every type-2 record, the direct test (paths without a CustomPointLaunch), two sweeps from
// the origin o over the arc point to 1.25 m above the target, and three sweeps along the ledge 1, 2 and 3 m
// below it. The .data debug byte 0xb223da9 is 0.
void IssueAltSweeps(PerchPool& pool, PerchPick& pick, const Vec3& o, launch::IssueQueries& q);
// 0x1148210: the best type-2 record whose sweeps came back clear (CollectSwept 0x14582a0, at most one), or
// null.
const launch::PerchRecord* SelectPerch(PerchPool& pool, PerchPick& pick, launch::SweepQueries& q);

// 0x1142750: both builders over LedgePathHunter list 2 (n entries). The .data debug byte 0xb223daa (read
// here and in 0x114f6c0) is 0.
void GatherPerches(const PerchCtx& c, PerchPool& pool, const ledge::Entry* list, uint32_t n, PerchWorld& w);

}  // namespace msm2::zip
