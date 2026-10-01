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

}  // namespace msm2::state
