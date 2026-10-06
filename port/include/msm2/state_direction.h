// HeroState direction tag: 0x119ed90(proc, dir, frontDiagonals, backDiagonals, cosLimit, basisDir) puts a world
// direction into the actor frame and 0x119e950 sets the hero graph's kDirection tag from it (twelve state
// processors call it; the traversal dodge with (false, false, 0.707, null)).
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

constexpr uint32_t kDirection = 0x4548da6;  // graph variable, set with 0x28ce990([cache+0x50], kDirection, tag)

// 0x119ed90's frame change: (r0 . dir, r1 . dir, r2 . dir) with the rows of the actor transform [[proc+0x10]]
// (0xa019980 without one), or of BasisFromDir(basisDir, +y) when basisDir is given.
Vec3 DirectionLocal(const Vec3& dir, const Mat3& rows);

// 0x119e950: the tag for a direction in the actor frame. (x, z) normalized; North within acos(cosLimit) of +z
// (NorthEast for x < 0, NorthWest otherwise, when frontDiagonals), South within it of -z (SouthEast / SouthWest
// when backDiagonals), else East (x < 0) or West. North when |x| and |z| are both at most 1e-4.
uint32_t DirectionTag(const Vec3& local, bool frontDiagonals, bool backDiagonals, float cosLimit);

// 0x119ef80(proc, dir, cosLimit, basisDir): the tag with only North and South. North when the direction in the
// actor frame (rows as for 0x119ed90) is within acos(cosLimit) of +z or both its |x| and |z| are at most 1e-4.
uint32_t DirectionTagNorthSouth(const Vec3& dir, const Mat3& rows, float cosLimit);

// 0x12fb650(&out0, &facing, &basis, &dir, actor, &requestDir, kind, target): a dodge's directions toward a target
// entity, by dodge kind (DodgeTypeOfJump). Snap(v) (0x12fb230) is the row of BasisFromDir(requestDir, +y) closest
// to v: +-r2 when |r2 . v| > cos 45 deg, else +-r0. Kinds 3, 0xa: facing = dir = -requestDir, basis = forward.
// Kinds 2, 5, 6, 0xb: facing = basis = Snap of the (x, 0, z) direction to the target (without a target the
// forward's; forward when it is 0), dir = requestDir. Others: facing = forward, basis = Snap(forward), dir =
// requestDir. out0 is basis. forward, position: the actor transform's rows 2 and 3; targetPos: the target's row 3
// (0x378800), null without a target.
struct DodgeFacing {
  Vec3 facing, basis, dir;
};
DodgeFacing FaceTarget(const Vec3& forward, const Vec3& position, const Vec3& requestDir, uint32_t kind,
                       const Vec3* targetPos);

}  // namespace msm2::state
