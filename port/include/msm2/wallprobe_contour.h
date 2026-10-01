// Ledge contour searches of the WallContourProbe (phase 5, batch 0xf4f4f0 -> 0xf55ff0): three LedgePathHunter
// queries for a ledge above the wall in front of the hero, each followed by the ledge collision requests that
// collect_contour (0xf55640) reads the next frame. The wall run reads contour 1's result for its ledge exits
// (TransitionWallRunJump, TransitionWallRunTopCrest). docs/re/wall-probe.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/ledge.h"
#include "msm2/wallprobe.h"

namespace msm2::wallprobe {

#pragma pack(push, 1)
// LedgePathHunter query (0xa4 bytes). Offsets below are from P = basis row 3 to the candidate's ledge point;
// "forward" is along the candidate's flat side direction D, "lateral" across it in the horizontal plane.
struct LedgeQuery {
  Mat4 basis;             // +0x00 rows: side, up, forward (the query direction), P
  uint64_t include;       // +0x40 mask on the LedgePath flags (component +0x78)
  uint64_t exclude;       // +0x48
  int32_t includeMode;    // +0x50 0 any bit, 1 all bits, 2 equal (other: nothing passes)
  int32_t excludeMode;    // +0x54 0 any bit, 1 all bits, 2 equal (other: nothing is excluded)
  uint64_t skipEntity;    // +0x58 entity left out
  uint8_t keepT;          // +0x60 ledges in front: no snap of t, only the side limit (when side0 != 1e30)
  uint8_t snapBehind;     // +0x61 ledges behind: snap t toward the query ray
  uint8_t flipBit3;       // +0x62 LedgePath flag bit 3 also orients D toward P (bit 2 always does)
  uint8_t flipByForward;  // +0x63 orient D by the query forward instead of by the offset
  uint8_t flat;           // +0x64 rank by horizontal distance (else 3D)
  uint8_t _65[3];         // not written by 0xfa29b0
  float maxAhead;         // +0x68 forward offset limit
  float maxBehind;        // +0x6c -forward offset limit
  float maxLateral;       // +0x70
  float align0, align1;   // +0x74 minimum flat-offset . forward, ramped from align0 to align1 ...
  float fwd0, fwd1;       // +0x7c ... as the forward offset goes from fwd0 to fwd1
  float minFacing;        // +0x84 minimum -D . forward
  float minDy;            // +0x88 height band of the ledge point above P
  float minDyBehind;      // +0x8c used for ledges behind unless -1e30
  float maxDy;            // +0x90
  float side0, side1;     // +0x94 snap: |(snap point - P) . basis row 0| limit, ramped from side0 to side1 ...
  float face0, face1;     // +0x9c ... as -D . forward goes from face0 to face1; side0 == 1e30: no limit
};
static_assert(sizeof(LedgeQuery) == 0xa4 && offsetof(LedgeQuery, keepT) == 0x60 &&
              offsetof(LedgeQuery, maxAhead) == 0x68 && offsetof(LedgeQuery, face1) == 0xa0);

// The query's answer (0x28 bytes).
struct LedgeHit {
  uint64_t entity;  // +0x00 resolved entity
  float t;          // +0x08 curve parameter
  Vec3 point;       // +0x0c
  Vec3 dir;         // +0x18 flat side direction D after orientation (the side itself when flipped)
  uint8_t flag;     // +0x24 LedgeRef flag (tangent reversed)
  uint8_t _25[3];
};
static_assert(sizeof(LedgeHit) == 0x28);
#pragma pack(pop)

// 0xfa29b0: identity basis, includeMode 1, snapBehind 1, maxAhead/maxLateral/maxDy/side0/side1 1e30
// (maxBehind 0), align 0.1/0.1, fwd 0.5/2, minFacing 0.1, minDy/minDyBehind -1e30, face 0.1/0.98.
LedgeQuery default_query();

// Engine side of the contour searches.
struct ContourWorld {
  // The current buffer's entries of LedgePathHunter ([cache+0x270]) list `list` (hunter +0x60, count +0x4c860).
  virtual const ledge::Entry* list(int list, int* n) = 0;
  virtual bool hasHunter() = 0;                               // [cache+0x270] != 0
  virtual uint64_t resolve(uint64_t handle) = 0;              // EntityHandle_Resolve 0x34d2d20; 0: none
  virtual const ledge::CurveXform* xform(uint64_t entity) = 0;  // [entity] with type byte +0x5f == 4, else null
  virtual const uint8_t* ledgePath(uint64_t entity) = 0;      // 0x29becd0(entity + 0x58, LedgePath 0xb1f8b70)
  // 0x29becd0(entity + 0x58, LedgeTargetingGuide 0xb215af0), looked up when LedgePath flag bit 23 is set.
  virtual bool guide(uint64_t entity) = 0;
  virtual void assign(ledge::Entry& dst, const ledge::Entry& src) = 0;  // LedgeRef assignment 0xfa5260
  virtual void refresh(ledge::Entry& e) = 0;                            // LedgeRef UpdateRef 0xfaa060
  virtual void from_hit(ledge::Entry& e, const LedgeHit& h) = 0;        // 0xfa51b0
  // 0xfa9000 (dir 0) / 0xfa90f0 (dir 1)(e, &1, dist, 1, walked, 0, pi, 0, 0): moves e along its path; false
  // when it ran out before dist, *walked the distance covered.
  virtual bool walk(ledge::Entry& e, int dir, float dist, float* walked) = 0;
  virtual void walk_on(ledge::Entry& e, float dist) = 0;  // 0xfa54e0(e, &1, dist, 1, 0, pi)
  virtual uint32_t entity_id(uint64_t handle) = 0;        // 0x34d2e50
  virtual float mover_height() = 0;                       // MoverStandard [cache+0xf8] +0x70
  virtual float wall_top_dy() = 0;                        // the global float at 0x99c1904 (8)
  virtual ~ContourWorld() = default;
};

// 0xf9ede0(hunter, list, q, out, skip, nskip): the best candidate of the list. Candidates are list entries
// whose entity has a LedgePath passing the masks and is not q.skipEntity or skip[0..nskip). Each is tried on
// its segment at t and then on the neighbouring segments (0xfa18c0) until one passes the forward, lateral and
// height limits and the alignment / facing thresholds. The best is the nearest (within 0.5 m of each other:
// the smaller |dy|).
bool query(const LedgeQuery& q, int list, ContourWorld& c, const uint64_t* skip, uint32_t nskip, LedgeHit* out);
// 0xfa18c0: next neighbouring segment (base - 1, base + 1, base - 2, base + 2) of a path; e.t set to the
// closest point of that segment to P. False when none is left.
struct SegmentStep {
  uint32_t base, back, ahead, seg;  // +0x00 .. +0x0c
  Vec3 p0, p1;                      // +0x10 the segment's ends (world)
};
static_assert(sizeof(SegmentStep) == 0x28);
bool next_segment(const ledge::CurveXform& x, SegmentStep& s, ledge::Entry& e, const Vec3& P, ContourWorld& c);

// 0xf50320(p, contour, list, q, multi, unused): queries from the basis at the hero (forward -normal), climbs up
// to 15 more ledges while multi and each is within 0.5 m up (search +0x28 the highest point along D), and when
// the ledge is at most q.maxDy above the hero, walks the ledge ref by mover radius + 0.25 each way and, with
// the ledge side facing the wall (side . forward <= -0.6), issues the requests (issue_ledge_test).
void search_contour(WallContourProbe& p, World& w, ContourWorld& c, Contour& k, int list, LedgeQuery& q, bool multi);
// 0xf52650 WallContourProbe::IssueLedgeTest: three blocker sweeps from the hero up and over to the ledge, side
// sweeps A / B and the height sweep at the ledge, three rays into the wall below it and eight ladder rays
// above it; fills the search record and sets pending.
void issue_ledge_test(WallContourProbe& p, World& w, ContourWorld& c, ContourSearch& s, const ledge::Entry& e,
                      const uint8_t* ledgePath);
// 0xf55ff0 (phase 5): while active, contour 0 (list 1, when up.y >= 0.4), 1 (list 4) and 2 (list 7, retried
// with flag bit 10 and maxAhead 0.5); a missing request clears the result's ok.
void issue_contours(WallContourProbe& p, World& w, ContourWorld& c);

}  // namespace msm2::wallprobe
