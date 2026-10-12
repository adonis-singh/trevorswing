// LedgePaths at runtime: the curve transform objects the loader builds from the baked LedgePaths asset,
// the curve queries, and the LedgePathHunter that lists nearby paths for pole swing and perch targeting.
// docs/re/ledgepaths.md; baked format in volumes/MSM2_LEDGEPATHS.md.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/math.h"

namespace msm2::ledge {

// Spline part of a curve (curve +0x10). Coefficient block i is 4 Vec3 (a, b, c, d; 0x30 bytes):
// p(u) = a + b u + c u^2 + d u^3 on segment i.
struct Spline {
  const Vec3* coef;    // +0x00 4 * n Vec3
  const Vec3* up;      // +0x08 n Vec3
  const float* seg;    // +0x10 (length, cumulative) pairs
  uint64_t f18;        // +0x18
  uint16_t n;          // +0x20 point count
  uint16_t f22;        // +0x22
  uint16_t loop;       // +0x24 bit 0: looping
  uint16_t k0;         // +0x26 first wrapped segment (0 for n >= 2)
  uint8_t pad28[8];
};
static_assert(sizeof(Spline) == 0x30 && offsetof(Spline, n) == 0x20 && offsetof(Spline, k0) == 0x26);

// Runtime curve (curve transform +0x80), built by 0x3110b20.
struct Curve {
  const Vec3* pts;       // +0x00 npts, local space
  const Vec3* up;        // +0x08
  const Spline* spline;  // +0x10
  uint64_t f18;          // +0x18
  const float* samples;  // +0x20 arc-length samples
  uint32_t f28;          // +0x28
  float length;          // +0x2c straight curves only
  uint16_t nsamples;     // +0x30
  uint16_t npts;         // +0x32
  uint16_t f34;          // +0x34
  uint8_t flags;         // +0x36 bit 0 looping, bit 7 straight (two points, evaluated as a lerp)
  int8_t ctype;          // +0x37 2 linear, 0 cubic, 1
  uint16_t k0;           // +0x38 first wrapped point of a looping path (0)
  uint8_t pad3a[6];
};
static_assert(sizeof(Curve) == 0x40 && offsetof(Curve, npts) == 0x32 && offsetof(Curve, flags) == 0x36 &&
              offsetof(Curve, k0) == 0x38);

// Curve transform (entity +0x00 of a ledge path entity; type byte +0x5f = 4).
struct CurveXform {
  Mat4 m;           // +0x00 world matrix, rows X, Y, Z, translation
  Vec3 center;      // +0x40 local bounds centre
  float radius;     // +0x4c bounding radius
  Vec3 half;        // +0x50 local half extents
  uint32_t f5c;     // +0x5c bits 0-4 matrix class (0x3116f10), bit 12 skip in the hunter, byte +0x5f type
  uint32_t f60;     // +0x60
  uint32_t f64;     // +0x64
  uint32_t entity;  // +0x68 entity handle
  float f6c;        // +0x6c
  Vec3 scale;       // +0x70
  uint32_t f7c;     // +0x7c
  Curve curve;      // +0x80
};
static_assert(sizeof(CurveXform) == 0xc0 && offsetof(CurveXform, f5c) == 0x5c &&
              offsetof(CurveXform, entity) == 0x68 && offsetof(CurveXform, curve) == 0x80);

// ---- loader curve init -------------------------------------------------------------------------------
// 0x3116f10: matrix class (bit 2 negative determinant, bit 4 uniform scale, bits 0-1 the middle row) and the
// row lengths (w column included) as scale.
uint8_t MatrixClass(const Mat4& m, Vec3* scale);
// Shared model/curve transform prefix 0x2cf5bd0: native matrix/bounds/class/scale
// and clock stores. Returns the preserved +64 registry id; when nonzero, caller
// marks registry[id>>6 & 0x3ffff] bit (id & 63). No curve fields are changed.
uint32_t SetHeader(CurveXform&,const Mat4&,const Vec3& centre,float radius,const Vec3& half,float clock);
// 0x2cf5cb0 accepts the class/scale already computed for a model template.
// Dirty-registry ownership is identical to SetHeader.
uint32_t SetHeaderClassified(CurveXform&,const Mat4&,const Vec3& centre,float radius,const Vec3& half,
                             uint8_t matrixClass,const Vec3& scale,float clock);

// A curve transform with the storage its curve points into (not copyable).
struct CurveObject {
  CurveXform x{};
  Spline spline{};
  std::vector<Vec3> pts, up, coef, splineUp;
  std::vector<float> seg, samples;

  CurveObject() = default;
  CurveObject(const CurveObject&) = delete;
  CurveObject& operator=(const CurveObject&) = delete;
};
// Loader curve init 0x29e7c90 on a baked curve record S (LedgePaths entry +0x60, volumes/MSM2_LEDGEPATHS.md):
// 0x3110b20 with the baked coefficients and segment lengths (n >= 2 only), then 0x2cf5bd0. Bits 5-31 of
// x.f5c, x.f60, x.f64, x.entity and x.f7c are the caller's (the pool sets type 4, 0x04000000); x.f6c = clock
// (the global at 0xc10e6f4).
void InitFromBaked(CurveObject& o, const uint8_t* S, float clock);
// Curve::SetFromPoints on a curve transform, 0x29e86d0 -> 0x29e8140 (n points, no up vectors, spline type 0,
// flags 0): identity matrix and the points' bounds (0x2cf5bd0), the points copied, centripetal Catmull-Rom
// coefficients (0x310bf90), Simpson segment lengths (0x310c5e0) and 8 arc-length samples per segment
// (0x310b590). n >= 3: two points make a straight curve, whose length +0x2c this path never sets.
void InitFromPoints(CurveObject& o, const Vec3* pts, int n, float clock);

// ---- curve queries (local space unless noted) ------------------------------------------------------
struct SegU {
  int32_t seg;
  float u;
};
// 0x31102b0: segment index and local parameter of t on a spline.
SegU SplineSegment(const Spline& s, float t);
// 0x310f440: point at t (clamped to [0, 1]).
Vec3 Eval(const Curve& c, float t);
// 0x310de00: derivative at t (straight curves: (p1 - p0) * 0.5; no spline: (0, 0, 1)).
Vec3 Deriv(const Curve& c, float t);
// 0x310f410: Norm(Deriv(c, t)).
Vec3 Tangent(const Curve& c, float t);
// 0x30d4560: closest point on segment a-b to p; *s (may be null) gets the unclamped parameter. Also
// returns the clamped parameter (the original leaves it in xmm0 and callers read it).
Vec3 ClosestOnSegment(const Vec3& a, const Vec3& b, const Vec3& p, float* s, float* sClamped);
// 0x30d4880: closest points between segments a0-a1 and b0-b1 with clamped parameters; false (outputs
// untouched) when the segments are nearly parallel or b is degenerate.
bool ClosestSegmentSegment(Vec3* outA, Vec3* outB, float* sA, float* sB, const Vec3& a0, const Vec3& a1,
                           const Vec3& b0, const Vec3& b1);
// 0x310ce70: closest point on the control polygon to p. *t and *dist may be null.
Vec3 ClosestPolyline(const Curve& c, const Vec3& p, float* t, float* dist);
// 0x310c8d0: closest point on the curve to p: polygon pass, then 8 * max(iters, 1) chords on the best segment.
Vec3 ClosestSpline(const Curve& c, const Vec3& p, float* t, float* dist, int32_t iters);
// 0x310d2d0: closest point on the curve to segment a-b; *dist is to the closest point on a-b.
Vec3 ClosestToSegment(const Curve& c, const Vec3& a, const Vec3& b, float* t, float* dist, int32_t iters);
// World-space wrappers on a curve transform (0x29e7400 linear, 0x29e7250 spline, 0x29e75a0 segment).
Vec3 ClosestPolylineWorld(const CurveXform& x, const Vec3& p, float* t, float* dist);
Vec3 ClosestSplineWorld(const CurveXform& x, const Vec3& p, float* t, float* dist, int32_t iters);
Vec3 ClosestToSegmentWorld(const CurveXform& x, const Vec3& a, const Vec3& b, float* t, float* dist,
                           int32_t iters);
// 0x394bc0: Eval(x.curve, t) through x.m.
Vec3 PointWorld(const CurveXform& x, float t);

// ---- LedgePathHunter -------------------------------------------------------------------------------
constexpr int kLists = 9;
constexpr int kListCap = 256;       // entries per list
constexpr int kCandidateCap = 512;  // candidates per list from the spatial query

// List entry (0x44 bytes), written by 0xfaa110.
#pragma pack(push, 4)
struct Entry {
  uint32_t f00;      // +0x00 not written
  Vec3 point;        // +0x04 closest point on the path (world)
  Vec3 side;         // +0x10 Norm(-tangent.z, 0, tangent.x) after an XZ normalize (0xfa5e20)
  Vec3 tangent;      // +0x1c world tangent (XZ-normalized in vertical-line lists)
  Vec3 extra;        // +0x28 0 from the hunter
  uint64_t handle;   // +0x34 entity handle
  float t;           // +0x3c curve parameter
  uint8_t flag;      // +0x40 0 from the hunter
  uint8_t pad41[3];
};
#pragma pack(pop)
static_assert(sizeof(Entry) == 0x44 && offsetof(Entry, handle) == 0x34 && offsetof(Entry, t) == 0x3c);

// Per-list configuration (hunter +0x4c8b8 ...): arrays of nine.
struct ListConfig {
  float along[kLists];     // +0x4c8b8 |d . T| limit (along the tangent)
  float perp[kLists];      // +0x4c8dc distance limit perpendicular to the tangent (vertical part excluded)
  float dyMin[kLists];     // +0x4c900 vertical offset band (exclusive)
  float dyMax[kLists];     // +0x4c924
  uint8_t bounds[kLists];  // +0x4c948 bounding-sphere precheck
  uint8_t vertical[kLists];  // +0x4c951 closest point to the vertical line through P (+-100 m)
  uint8_t f4c95a;            // +0x4c95a set to 1 by Update when it schedules the filler
  uint8_t type[kLists];      // +0x4c95b transform type queried (4)
};
static_assert(offsetof(ListConfig, bounds) == 0x90 && offsetof(ListConfig, type) == 0xa3);

// LedgePathHunter::Update 0xfa24f0. List 3 gets the symmetric range r: along = perp = dyMax = r, dyMin = -r,
// r = rangeOverride (+0x4c8b4) if > 0, else range (+0x4c8b0).
void SetList3Range(ListConfig& c, float range, float rangeOverride);
struct Sphere {
  Vec3 center;
  float radius;
};
// Query sphere of a list for the spatial query (0x30f01e0 builds the shape from it). P is the hero position
// (matrix row 3); dir is row 2 of the camera matrix when the hunter uses the camera (vf +0x30), else of the
// hero matrix; only list 3 uses it.
Sphere ListSphere(const ListConfig& c, int list, const Vec3& P, const Vec3& dir);

// The limits of one list as the filler 0xfa1bb0 reads them.
struct ListLimits {
  float along, perp, dyMin, dyMax;
  bool bounds, vertical;
};
ListLimits Limits(const ListConfig& c, int list);

// 0xfa5e20: Norm(-n.z, 0, n.x) with n the XZ-normalized v.
Vec3 Side(const Vec3& v);
// Bounding-sphere precheck of the filler (lists with `bounds`): false rejects the candidate. `xf` is the
// candidate entity's transform (entity +0x00), may be null.
bool BoundsCheck(const CurveXform* xf, const Vec3& P, const ListLimits& l);
// Closest point, tangent and the along / perpendicular / vertical-band tests for one candidate whose entity
// has a LedgePath component. true: *e is the list entry (e->f00 untouched).
bool Accept(const CurveXform& cand, const Vec3& P, const ListLimits& l, uint64_t handle, Entry* e);
// LedgeRef refresh 0xfa9d80 (all LedgeRef copies 0xfa51b0..0xfaa0a0 call it): recomputes point, tangent and
// side of `e` at e.t on the curve of `x`, the entity `e.handle` resolves to. point = PointWorld + extra +
// jointOffset; tangent is world, normalized, negated when e.flag. jointOffset is 0xf9bf20 on the entity's
// LedgePath component: its animated joint position minus component +0x68 when component +0x86 bit 1 is set
// and the joint resolves, else 0 (also 0 without a LedgePath component).
void RefreshEntry(Entry& e, const CurveXform& x, const Vec3& jointOffset);

// A LedgeRef handle (entry +0x34) as the LedgeRef operations see it: 0x34d2d20 resolves it to an entity whose
// transform (entity +0x00) is returned, null for none; *jointOffset gets 0xf9bf20 of its LedgePath component
// (see RefreshEntry).
struct RefLookup {
  virtual const CurveXform* resolve(uint64_t handle, Vec3* jointOffset) = 0;
  // A joint of an entity with a skeleton (a rope's far end on it): the joint's model matrix and the entity's object matrix, whose product's translation is the
  // far end (0x2b15dc0 / 0x31151c0); false when the entity has no such joint (the host's LedgePaths have none).
  virtual bool joint(uint64_t, uint32_t, Mat4*, Mat4*) { return false; }
};
// 0xfaa060: RefreshEntry when the handle resolves to a transform with byte +0x5f == 4 (f5c >> 24).
void UpdateRef(Entry& e, RefLookup& world);
// 0xfaa0a0: handle, t, flag, extra (0 when null), then UpdateRef.
void SetRef(Entry& e, uint64_t handle, float t, uint8_t flag, const Vec3* extra, RefLookup& world);
// 0xfa5260 (LedgeRef assignment): handle, flag, t, extra from src, UpdateRef, byte +0x00 = 0. The release of
// dst's old handle (0x34d2b30) is the host's.
void AssignRef(Entry& dst, const Entry& src, RefLookup& world);

// The candidate's entity as the filler sees it: 0x28a8970 resolves the handle at R +0x68, the LedgePath
// component lookup 0x29becd0 (ClassInfo 0xb1f8b70), and the entity handle 0x34d2b10.
struct CandidateEntity {
  const CurveXform* xform;  // entity +0x00
  bool ledgePath;
  uint64_t handle;
};
struct EntityLookup {
  // false: the handle resolves to no entity.
  virtual bool find(uint32_t entityHandle, CandidateEntity* out) = 0;
};
// One list of the filler: candidates in order, skipping transforms with bit 12 of +0x5c, until 256 entries.
// Returns the entry count.
int FillList(const ListLimits& l, const Vec3& P, const CurveXform* const* cands, int n, EntityLookup& world,
             Entry* out);

// A HeroTraversalConfig search block: PoleSwingConfig (+0xd8, list 0) and WallClimbSearchData (+0xc0, list 1).
struct SearchLimits {
  float distanceForward;  // +0x08 -> perp
  float distanceSide;     // +0x0c -> along
  float heightA;          // +0x10: PoleSwingHeightMax -> dyMax; WallClimb HeightMin -> dyMin
  float heightB;          // +0x14: PoleSwingHeightMin -> dyMin; WallClimb HeightMax -> dyMax
};

// LedgePathHunter state a host keeps between frames: hunter +0x4c8b0 .. +0x4c963 and one buffer of lists.
struct Hunter {
  float range;          // +0x4c8b0
  float rangeOverride;  // +0x4c8b4 (used when > 0)
  ListConfig cfg;
  int count[kLists];
  Entry lists[kLists][kListCap];
};
// The constructor 0xf9d880's part of it: lists 0 and 1 from the traversal config, lists 2-8 constant
// (docs/re/ledgepaths.md table), range 50, override -1, every list querying transform type 4.
void InitHunter(Hunter& h, const SearchLimits& poleSwing, const SearchLimits& wallClimb);

// Candidates of one list: the curve transforms of `type` whose bounds touch `s`. MSM2 gets them from the
// spatial query job 0x2cf9be0; a host broadphase returns them in its own order. Returns the count (<= cap).
struct CandidateQuery {
  virtual int query(const Sphere& s, uint8_t type, const CurveXform** out, int cap) = 0;
};
// One LedgePathHunter frame: Update 0xfa24f0 (list 3 range, query spheres), the candidate query per list and
// the filler 0xfa1bb0. P = hero position, dir as in ListSphere.
void HunterFrame(Hunter& h, const Vec3& P, const Vec3& dir, CandidateQuery& q, EntityLookup& world);

}  // namespace msm2::ledge
