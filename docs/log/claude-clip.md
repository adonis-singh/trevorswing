# claude-clip

Workstream: user feedback I and L of docs/feedback/2026-10-05-batch-perch.md (Trevor clips into buildings during
wall crawl and web wings). Scratch: data/scratch/claude-clip/ (replay.py: offline tse_game replay of a GTA sbs
session's config; traj.py; rays*.txt for tse_ray).

## 10-05 L: web_wings_perch swings into a building

- Session sbs-perch-c5-20261005-101822 (config of 10-05 morning, msm2 testset.1004-0159/web_wings). Trevor's swing
  crosses bt1_02_0.ybn's storefront between rows 221 and 224 (GTA 15563..15566, at -380.9, -159.2, 43.4): a concrete
  lintel at the waist + 1 m, GLASS_BULLETPROOF below it (tse_ray, options 0). From 225 he is inside the building's
  collision (its box primitive: rays from inside find nothing, roof at 65-68 m above him), 263 on below the street
  (ground 36-37 m, Trevor 19-27 m), the glide at 475 runs at -15..-28 m. The camera follows him in: grey void,
  sky upside down.
- Cause, host: every map query of the host (tse::hostRay / hostCapsuleCast / hostOverlap, used by GtaWorld in GTA
  and EngineWorld in tse_game) used the shape-test options 7, which skip polygons whose material is SEE_THROUGH or
  SHOOT_THROUGH. GTA's windows are such polygons, so the mover's body cast, the wall probes, the swing collider and
  the camera sweeps all passed through glass. GTA's peds collide with them. Options 7 came from the first raycast
  demo (docs/log/gta.md 09-30 16:50), not from a measurement of what peds collide with.
- Not streaming: the host does not query GTA's streamed collision; it reads the engine cache (collision.tsc /
  world.tsc), which has the whole map. The storefront and the street are in it (tse_ray from above hits them).
- Fix: engine_world.cpp kProbe options 0 (the one map probe of both hosts), world.cpp's vehicle LOS options 0.
- Offline (tse_game, the session's own config and start): head build reproduces the GTA path (swing at row 223 at
  -380.82, -159.15, 43.43, GTA -380.81, -159.18, 43.43; glide at 475 at z -15.3). With the fix the swing meets the
  storefront at 222 and MSM2's own logic takes a wall run up it (wall_run 222 .. jump 321 on the roof at 70 m, zip,
  swing jump, glide at 475 at z 81). The config's spot search had recorded Peter's first state difference as
  [222, swing, HeroStateWallRunMove]: Peter wall-ran at 222 in MSM2; the host now does too.
- Current config (dev/web_wings_ref_1005c): head tse_game swings into the same building and aborts at its second
  swing (InitAnim 1: MSM2 ran it 1 times); with the fix: swing 279, wall_run 332 up the storefront, over_ledge 439,
  wall_run, jump 529, zip, swing_jump, glide 627 at z 75, lands on a roof at 664.
- Camera: the camera sweeps from the hero's pivot; inside a box primitive a cast that starts inside it reports no
  hit, so once the hero was inside, the camera was too. No separate camera defect; windows now stop its sweeps too.
- Test: tests/host/map_probe_host (tse cache): the standing body cast along rows 220..224 stops on the glass plane
  and a waist ray hits it; with options 7 both checks fail.

## 10-05 I: peter_wallcrawl_perch crawls into a pilaster

- Session sbs-perch-c3-20261005-100755. Crawl Move rows 221..253 on dt1_09_0.ybn at -291.7, -705.6, 57.4: the
  crawled face is a concrete box (normal -0.94, 0.34; rendered as a glass curtain wall), a pilaster box protrudes
  1.02 m from it with its side face (normal -0.34, -0.94) at y -705.0. Trevor crawls up and toward it at about 69
  degrees from the pilaster's normal (rows 221-253: 1 m sideways, 2.4 m up); from 237 his torso is inside the
  pilaster, legs outside on the face (render frames 237, 245); ToFall at 253.
- Not glass (options 0 and 7 hit the same concrete boxes there) and not the retarget: before the pilaster (row 221)
  Trevor's body is on the face.
- MSM2's logic: Move's edge test (TM +0x530, EdgeTurn 0x13ee1f0) needs the steer within 25 degrees of the edge
  record's normal and TransitionCorner (+0x560) within 45; at 69 degrees neither is taken, and the corner pull of
  the crawl body (0x15317d0) acts on outside edges only (records without +0x225). What stops a crawl at that angle
  is the crawl body itself (MoveProcessorBodyWallCrawl, shape radius 0.75 from 0.3 m off the face, cast along the
  move). Host defect: its requests carry filter bit 0x200 (vf14 0x1531170) and HostBody answered every query of
  such a request with no hit (STAND-IN since 10-02, perch-issue: MSM2's crawl body hit nothing in 501 recorded crawl
  Move frames, and real casts caught on a coplanar seam). Bit 0x200 is the bit the corner hunter's and wall probes'
  requests add to find crawlable walls (wall-corner.md, wall-probe.md), so it does not leave the map out.
- Box world (wallcrawl_host, the side run with a 1 m pilaster at x 10..11): level, Move's edge test stops the crawl in
  Idle 0.4 m short; at 45 degrees up the stand-in crawls straight through it (min x -5.6).
- The seam: CollisionWorld::capsule skips primitives the shape starts inside (MSM2's casts do not report starting
  overlaps, perch-issue 10-02 17:30), but a coplanar neighbour piece of the face is reached edge-on: the 0.75 sphere
  0.3 m off the face touches its edge 0.687 m before the seam, on the face's plane, with a normal 66 degrees from up,
  and stops the crawl there (box world: two coplanar boxes, the hero stuck 0.75 m before the seam). MSM2's 0 hits in
  501 frames across Manhattan faces say such seams carry no contact (welded internal edges; the welding rule itself
  is not located in the exe).
- Fix (msm2host/mover.{h,cpp}): crawl requests answer from the map like the others, without contacts on the crawled
  face's plane: |(contact - mover position) . mover up| <= the crawl capsule radius (0.025, mover +0x78 in crawl
  mode). The pilaster's side is met 0.3 m off the plane and stops the body; a seam is met on the plane and is
  welded.
- wallcrawl_host: the box world's capsuleCast now advances along closest points as CollisionWorld::capsule does
  (box edges met rounded; it grew boxes square before, so a seam met a face at the sphere centre's height). New
  checks: level into the pilaster: Idle short of it; 45 degrees up: held 0.75 m off its side (min x 11.752) and
  climbing; a coplanar seam crossed level (then Corner round the side edge) and at 45 degrees (then Corner over the
  roof). 62/62 with the fix; with the stand-in the 45-degree pilaster check fails (min x -5.6).
- Offline the current config (dev/peter_wallcrawl_ref_1005) grasps the face at 244 and falls at 302 in tse_game, head
  and fixed alike (no crawl Move): the GTA run decides whether it reaches the pilaster.

## 10-05 merged, tests, GTA

- Merged afc73100c (be74a7673 probe options 0 + map_probe_host; 5cfc1bed8 crawl welding + wallcrawl_host checks).
  ctest in the worktree build: surface, groundexit_world, beam, run, ground, dodge_binding, map_probe, aim,
  perch_takeoff, groundexit, wallcrawl, mover, overledge, camera_host 14/14; abilities_wings/tminput, air, airdive,
  padscript, camera_seed_oracle, wallrun_box_ledge pass.
- GTA session data/gta/sessions/clip-20261005-154001 (main 566e13b9d, current configs), renders --diagnostic and
  notes in data/scratch/claude-clip/out/.
- web_wings_perch: swing 279, wall_run 332..448 up bt1_02_0's storefront (Peter: HeroStateWallRunMove there), jump
  off the roof 451, zip, swing jump, glide 627 at 76 m above the city, lands on the street at 745. Nothing inside
  geometry, camera outside. Feel checks pass. The render needed sbs_diff's X/Lean rows to skip the wingsuit grid
  variable 9d1aea3d (this capture predates the graph_direction_pitch column, a2073af94).
- peter_wallcrawl_perch: no crawl in this run. Trevor reaches the face moving along it (rows 240-261, 10-14 m/s),
  TransitionWallGrasp declines (move . normal must be <= -0.9; Peter grasps at 251), he slides into the corner by
  the pilaster, falls down it at 262 and lands in the courtyard at 344; no clipping. The pilaster crawl stays covered
  by wallcrawl_host only.
- Not done: Trevor's crawl hands sit 1-10 cm inside the face on a plain face (sbs-perch-c3 rows 216-246, finger bones);
  MSM2 runs arm IK in the crawl, the host has none (STAND-IN in wallcrawl.cpp). Torso and pelvis stay off the face, so
  no retarget proportion correction was needed for I.
