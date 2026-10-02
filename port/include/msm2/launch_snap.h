// Ledge snap of alternate-builder perch records 0x1457b40 and the LedgeRef walkers under it: the length
// available along connected ledges 0xfa9000 / 0xfa90f0 (0xfa91e0, linear curves 0xfa8700), the mover
// 0xfa54e0, the next connected ledge 0xfa74d0 with its dynamic search 0xfa7fc0, the connected ledges 0xfa5f60
// (0xfa6410, 0xf9de30), the walking reach test 0xfa9840 and
// LedgePathHunter::GetBestLedgePathFromAllPaths 0xf9e500. docs/re/pointlaunch.md (ledge snap).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/ledge.h"

namespace msm2::launch {

// The LedgePath component (ClassInfo 0xb1f8b70) fields the walkers read and write.
struct LedgeWalkComp {
  uint8_t pad00[0x48];
  int32_t Visit;  // +0x48 the walk counter (.data 0xb215cd4) of the last walk that crossed this path
  uint8_t pad4c[0x2c];
  uint64_t Flags;  // +0x78 0xf9b220 tests bit n; .data 0xb1f8b60 (0x2f1) masks the query flags
  uint8_t pad80[6];
  uint8_t Flags2;  // +0x86 bit 5: static connections (bits 2 and 3 disable them at the curve's end and start)
  uint8_t Kind;    // +0x87
};
static_assert(offsetof(LedgeWalkComp, Visit) == 0x48 && offsetof(LedgeWalkComp, Flags) == 0x78 &&
              offsetof(LedgeWalkComp, Flags2) == 0x86);

struct SnapWorld : ledge::RefLookup {
  // resolve(handle, &jointOffset) (RefLookup): the transform of the handle's entity, null when it resolves to
  // none (0x34d2d20). The LedgePath component of that entity, null without one (0x29becd0 / 0x29bd860).
  virtual LedgeWalkComp* Component(uint64_t handle) = 0;
  // GetBestLedgePathFromAllPaths' spatial query: the transforms of type 4 whose bounds touch s (0x30f01e0,
  // 0x2cf93b0 with 0x80 results), in the host broadphase's order.
  virtual int Candidates(const ledge::Sphere& s, const ledge::CurveXform** out, int cap) = 0;
  // The handle (0x34d2b10) of the entity 0x28a8970 resolves x.entity to, 0 for none.
  virtual uint64_t Entity(const ledge::CurveXform& x) = 0;
  int32_t* walk = nullptr;  // .data 0xb215cd4
};

// 0xfa8700(x, t, reverse, maxAngle, &len): length of the linear curve from t to its end (to its start when
// reverse), stopping after the first corner sharper than maxAngle; true when it stopped at a corner.
bool LinearRemaining(const ledge::CurveXform& x, float t, bool reverse, float maxAngle, float* len);

// 0xfa7fc0(ref, dir, &q, out, &outDir, dirOverride): the ledge continuing ref past its end (dir 0) or start
// (dir 1), found by GetBestLedgePathFromAllPaths around the end point. out may be ref.
bool NextLedgeDynamic(const ledge::Entry& ref, int dir, uint64_t q, ledge::Entry* out, int32_t* outDir,
                      const Vec3* dirOverride, SnapWorld& w);
// 0xfa74d0(ref, dir, &q, out, &outDir, dirOverride, dynamic, maxAngle). Static connections (component +0x86
// bit 5) are not hosted and throw.
bool NextLedge(const ledge::Entry& ref, int dir, uint64_t q, ledge::Entry* out, int32_t* outDir,
               const Vec3* dirOverride, bool dynamic, float maxAngle, SnapWorld& w);

// 0xfa91e0(ref, dir, &q, d, dynamic, &avail, dirOverride, maxAngle, &first): walks from ref along dir across
// connected ledges until d is covered. true: *avail = d; false: *avail = the length found. *first (may be
// null) gets the length on ref's own path.
bool WalkLength(const ledge::Entry& ref, int dir, uint64_t q, float d, bool dynamic, float* avail,
                const Vec3* dirOverride, float maxAngle, float* first, SnapWorld& w);
// 0xfa9000 (dir 0) / 0xfa90f0 (dir 1): WalkLength, except on looping curves (unless anyLoop) where the whole
// d is available.
bool AvailableLength(const ledge::Entry& ref, int dir, uint64_t q, float d, bool dynamic, float* avail,
                     const Vec3* dirOverride, float maxAngle, float* first, bool anyLoop, SnapWorld& w);

// 0xfa54e0(ref, &q, dist, dynamic, dirOverride, maxAngle): moves ref by dist along its ledge and across
// connected ones; returns the distance moved (signed like dist).
float MoveRef(ledge::Entry& ref, uint64_t q, float dist, bool dynamic, const Vec3* dirOverride, float maxAngle,
              SnapWorld& w);

// 0xf9de30 LedgePathHunter (&P, along, perp, dyMin, dyMax, &q, anyFacing, byT, &basis, entities, ts, flags, &count,
// cap, own entity): every path GetBestLedgePathFromAllPaths' filters pass, in candidate order, up to cap, as
// handles; no ranking and no direction override. Returns the count.
int LedgePathsNear(const Vec3& P, float along, float perp, float dyMin, float dyMax, uint64_t q, bool anyFacing,
                   bool byT, const Mat4& basis, uint64_t* handles, float* ts, uint8_t* flags, int cap, uint64_t own,
                   SnapWorld& w);
// 0xfa5f60(ref, dir, &q, out, dirs, &count, cap, dynamic): up to cap ledges connected to ref past its end (dir 0)
// or start (dir 1) with the direction that walks each away from ref; 0 when the component has +0x86 bit 6.
// Static connections throw; the dynamic search 0xfa6410 takes the paths 0xf9de30 finds around the end point.
int ConnectedLedges(const ledge::Entry& ref, int dir, uint64_t q, ledge::Entry* out, int32_t* dirs, int cap,
                    bool dynamic, SnapWorld& w);
// 0xfa9840(ref, &q, handle, radius, dynamic, &dist): handle's entity is reached walking at most radius from ref
// across connected ledges (forward first, 0xfa9900 each way; a looping path ends the walk). *dist (may be null)
// gets the length walked, untouched when ref is on that entity.
bool ReachesWalking(const ledge::Entry& ref, uint64_t q, uint64_t handle, float radius, bool dynamic, float* dist,
                    SnapWorld& w);

// 0x1457b40(ref, d): keeps d of ledge on both sides of ref (moving it inwards when a side is short) and, on
// paths of more than 3 points, inside the run of control points around it that are not doubled. true when
// it moved ref.
bool LedgeSnap(ledge::Entry& ref, float d, SnapWorld& w);

}  // namespace msm2::launch
