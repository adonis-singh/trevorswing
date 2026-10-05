# claude-crawl: wall crawl body, perch jumps and exits, crawl IK, crawl GTA evidence

Owner: claude-crawl (Claude), worktree data/worktrees/claude-crawl, branch claude-crawl. Scratch data/scratch/claude-crawl.

## 10-05 Crawl body: MSM2 casts a cylinder, not a capsule (replaces claude-clip's coplanar welding rule)

- The crawl body's casts go through the crawl cast API (0x2c008f0 sync -> 0x2bf0df0, 0x2c00890 async -> 0x2bee810 ->
  0x2bed220), not the capsule casts. Both build an hknpCylinderShape with 0x4a6def0(buffer, a - a, b - a, radius, 16,
  0.015) where 0x2bf0670 / 0x2bee680 build an hknpCapsuleShape (0x4a6bf20); the cast itself (0x2beeb30) is shared.
  The axis runs along the mover's up (the face normal) from 0.3 to 0.8 m off the face (shapes {0.3, 0.8, 0.75}), so
  the shape is a flat disc of radius 0.75 parallel to the face: it never reaches the face's plane, so a seam between
  coplanar pieces is never touched, and geometry rising off the face (a pilaster) stops it. That is MSM2's 0 hits in
  501 recorded crawl Move frames. The corner pull's 0.75 * 0.9 / cos(22.5 deg) (0x15317d0) is the 16-gon's inradius.
- The 0x200 the crawl body's vf14 0x1531170 ORs into the request mask is not a filter that drops anything: the mask
  is the query filter info's low 11 bits (0x2bf69e0) and InsomniacCollisionFilter's test 0x2bd83c0 collides when
  surface flags & mask != 0, so it widens the query to crawlable surfaces (every GTA map hit has 0x200).
- Port: hknpCylinderShape 0x4a6d320 with hkMath sin / cos 0x4784e90 / 0x4784c20 (port/coll/cylinder.cpp,
  msm2/cylinder.h). Exe oracle cylinder_oracle (tests/coll; the ctor's tail 0x4a6af40 / 0x4a65660 stubbed, the TLS
  stack allocator faked): 200,000 random shapes (2n vertices, convex radius; n 0..69, radius, length, convex radius
  random) and 2 x 202,079 angles, 1,004,158 checks, 0 mismatches; a constant changed by 1 ulp gives 1,364, the
  radius inset by 0.01 % 19,775.
- Host: CollisionWorld::convex (engine collision): capsule()'s GJK conservative advancement over a convex point set
  grown by a radius (the segment case keeps the capsule's support rule, so capsule casts are unchanged);
  World::convexCasts (EngineWorld, GtaWorld), coll_answer.h `cylinders` (the exe's shape at a, its vertices + a).
  HostBody's crawl casts answer with it under the request's limit (0x40); crawlWelded and its per-contact filter are
  gone. The standalone service answers 0x2bf0df0 / 0x2bee810 with the same (was a stop).
- wallcrawl_host: the box world casts the cylinder with CollisionWorld::castConvexPrim per box. 62/62: pilaster level
  Idle short of it (min x 11.753), 45 degrees up held 0.752 m off its side and climbing; the coplanar seam crossed
  level (then Corner round the side edge) and at 45 degrees (then over the roof). With the crawl casts as plain
  capsules (no welding) both seam checks fail (stuck at x 8.69, 0.69 m before the seam).
