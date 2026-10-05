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

## 10-05 GTA: the crawl next to the dt1_09_0 protrusion (cylinder body, before IK)

- Session data/gta/sessions/crawl-20261005-175449 (claude-crawl 7eaa0899a): peter_wallcrawl_perch (current config, the
  present-mapped reference, heading 278.5) and peter_wallcrawl_perch_t1004 (data/scratch/claude-crawl/cfg: the same
  perch with the sbs_spot pick for testset.1004-0159, heading 286.6: the config the 10:07 run sbs-perch-c3 crawled into
  the protrusion with). Renders --diagnostic in the session dir and data/scratch/claude-crawl/out/.
- The facade (map rays, scratch fan.txt): glass face A normal (-0.94, 0.34); a stone protrusion 0.93 m out of it for
  y >= -705.0, its side face (normal (-0.34, -0.94)) at y -705.0.
- t1004: states within 2 rows of Peter over 310 rows (grasp 167 / 168, crawl Enter, Move, Idle 255.., the jump off at
  310 / 310). Trevor grasps the protrusion's face, crawls round onto the glass beside it and climbs along its side;
  0 bones inside the protrusion from row 208 to 300 (pil2.py: the c3 run had 101-278 of 282 bones inside it at rows
  240-256). Root held 0.75 m from the side face's plane while climbing (the cylinder's radius). Rows 166-170 (the
  grasp's arrival, before the crawl body) put 150-174 bones up to 0.39 m into the protrusion's face for 3 frames.
  The crawl hand's finger bones (72-93) sit 1-7 cm behind face A (no crawl IK yet).
- Current config: no crawl, as in clip-20261005-154001: swing jump 221, fall 262 along the face, landing 344, GTA 379.
