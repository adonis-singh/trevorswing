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

## 10-05 Perch jumps, ToWallRun exits, the swing's WallGrasp (sub-worktree claude-crawl-jump, merged ad3b8fbe7)

- Perch TM +0x2d8 vf91 0x1112620 (A: 0xf3ba60 type 0x19, WallPerch_Jump 0x2b589664) and +0x2e0 vf92 0x1112830 (B:
  vy 2/3, speed 2, gravity 20/9, anim 0xeceab7e2), both refused with TM +0x7c0 bit 5, ported (port/state/perch_jump.cpp):
  state_perch_jump_oracle 2 x 500,000 cases, 2M checks, 0 mismatches (3/3 mutations caught).
- AirTuning kind 0x19 (TSAIR016; high_swings.tsair16 = tsair15 + kind 0x19 from testset.1004-0159/swing_hang frame
  2124; airtuning.py skips Motion calls with unreadable driver dumps); air_host on that session 2,804 checks 0
  mismatches, 22 Jump 0x19 frames.
- crawl_perch_host (whole traversal, box world): perch, A -> MSM2's swing_hang request (vy 5, speed 6, gravity 12.5),
  lands 9 m out, hand-back from Idle; B lands 2 m out.
- The swing's grasp: the swing exit step 4 calls TM +0x670 = vf206 0x112c7e0 (normal within 0.3 of vertical, velocity
  at most 20 deg down, flat normal . velocity <= -0.96, fall gated on bit 9, no ModifyWallStick test); ported as
  TransitionSwingWallGrasp, wallcrawl_grasp_oracle mode (2M cases, 333,440 of 0x112c7e0, 0 mismatches), hosted
  (HostWallCrawl::swingGrasp); the collider's wall plant rays run on the mover's contact +0x1a8 as in MSM2. Neither
  test set has a successful swing grasp (1004-0159/swing_walls: 3 calls, all false).
- ToWallRun +0x5f0 TryTopMount 0x11295d0, +0x5f8 TransitionWallRunToLedge 0x1129840, +0x630 TransitionAnimToWallRun
  0x112b2b0 (ported for the wall run) routed to HostWallRun (crawlTopMount / crawlToLedge / crawlAnimToWallRun,
  enterFromCrawl); +0x7a0 0x11319b0 is the combat choreography move (HeroCombatChoreoManager [cache+0x158]) and
  declines. Every ToWallRun clip has its window event at 0.667 s after its blend at 0.366 s, so the state leaves
  before these slots are asked. wallcrawl_host 78/78.
- After the merge crawl_perch_host's box world had no convex casts (the cylinder landed in parallel): boxq::convex in
  tests/common/box_queries.h now serves both box worlds (91b416f76).

## 10-05 Perch hooks for the test set (e3134311c)

- wallcrawl.spec: Perch shared (0x13ef880 OnEnter, 0x13f10c0 frame, 0x13f0f30 pre-update, 0x13f0030 done, 0x13efbc0
  OnExit) and driver (0x13f19f0, 0x13f2080, batches 0x13f27d0 / 0x13f28c0, 0x13f2670) state dumps, TM +0x570 / +0x590,
  the perch jumps 0x1112620 / 0x1112830 (regs, TM +0x7c0, the record at rdx) and the clearance checker 0x13f1700.
  The union merges (msm2.merge_specs). The 01:00 run of 10-06 (claude-testset overnight.sh) resumes testset.new with
  its specs pinned at 8d85c4392 (spec_blobs.json), so these record from the next fresh test set, not tonight's.

## 10-05 Crawl IK (sub-worktree claude-crawl-ik, merged 9aea691a9, 93e475a7d, 30da479a9)

- Ported with exe oracles, 0 mismatches: chain on/off 0x325e780 / 0x325e720 / 0x3260310 and the chain-target component
  update 0x3260a80, IKManager vf12 0x325dc70 (ik_targets_oracle 100k + 100k), WallCrawlCustomIKTargets probes
  0x1020ce0 (+0x1020060), fit 0x1020230, vf10 0x101f650, vf11 0x101fc80, restore 0x101f410, ctor 0x101fde0, setters
  0x10201a0 / 0x10201b0 / 0x1020210, batch 0x101fd00 (wallcrawl_ik_oracle 400,000). RotationFromTo 0x3127740 and
  0x3112660 in math; FitSlope 0x3504580 moved to math. The snap 0x10201b0 takes request +0x50 in xmm1 (CustomIkSnap
  dropped it). docs/re/ik.md "Wall crawl targets".
- Hosted in HostWallCrawl (CrawlIk; Move / Idle): after each crawl frame's batches the targets batch, the component
  update, the manager weights and stores, the solve on the entity pose, the restore; initial component and manager
  state from dev/abilities-ik2 / dev/abilities-ik5. The IK no-ops are gone. wallcrawl_host 87/87 on main.
- The crawl IK moves each limb by the wall's height under it relative to the hero plane (plus a body tilt and lift).
  Box world, flat face: all four chains stored in all 198 Idle / Move frames, every fully weighted end joint on its
  target (< 0.1 mm), the hands where the clip put them (left hand locator 0.051 m in front, -0.019..0.134; right 0.016,
  -0.145..0.094); a 2 cm strip under the left hand lifts it by 0.8 cm on average, up to 1.8 cm.
- So Trevor's 1-7 cm finger penetration on GTA's flat glass (crawl-20261005-175449 bones 72-93) is the retarget's clip
  height, which MSM2's IK keeps; removing it is a retarget contact constraint (claude-pose's area), not MSM2 logic. And
  GTA plays the baked clips: the plugin has no post-compose bone write, so the solved pose reaches tse_game's entity
  pose and not the ped.
- Not hosted: perch IK 0x13db1c0 (WallCrawlPerchCustomIKTargets, perch-to-crawl 0xb21dc00), Corner's foot IK at the
  roof (0x13dd4f0 / 0x13dece0 / 0x13df640: legs only, needs the ground fit 0x325f3f0 and pelvis state 0x3260850); the
  pass runs in crawl frames only (MSM2 runs it every frame, so entries blending out at a crawl exit keep their weights).

## 10-05 GTA on main 029d7cc3b (everything above)

- Session data/gta/sessions/crawl-20261005-190018, renders --diagnostic; mp4s, sheets, t1004_crawl_frames.png and
  peter_wallcrawl_perch.txt in data/scratch/claude-crawl/out/. Same outcome as 17:54: t1004 states within 2 rows over 310
  rows, the crawl climbs the glass beside the protrusion and stays outside it (rows 208-300: only finger bones 1-3 cm
  into its face; bones 6 / 16 sit 1.6 m from the root and are not body joints), Idle, the jump off at 310; the grasp's
  arrival 166-170 up to 0.39 m into the protrusion. Feel lint penetration passes; root step 153, camera 195, foot
  slide 304 and pose snap 305 fail. Current config: no crawl.
