# claude-worldq: the world-query boundary for translated MSM2 code

Owner: claude-worldq (Claude), worktree data/worktrees/claude-worldq, branch claude-worldq. Inventory, cut points
and evidence: docs/re/world-queries.md.

## 2026-10-05 — collision query service answered from GTA (component proof; no runtime session reaches it yet)

API for claude-standalone (the Game wires it when hero code runs in the program):
- `tse::ProgramWorldQueries(win, world)` (engine/src/msm2/world_queries_program.h, in tse_msm2_win32): hooks the 21
  cut functions (`Msm2WorldQueries::cut()`) with `Msm2Win32::setHook`, so the translated and the native (oracle) runs
  both reach the service; `world` is the Game's `tse::EngineWorld`. Construct it before the program issues a query.
- `tse::Msm2WorldQueries` (engine/src/msm2/world_queries.h, tse_msm2_world_queries): the service.
- Shared hunk in claude-standalone's files: engine/CMakeLists.txt adds world_queries_program.cpp to tse_msm2_win32 and
  links tse_msm2_world_queries. No change to port/lifted (the platform hooks replace the --call list this used before
  main's --hook-bits landed).

Checks: world_queries_host_test (vs Phase 1 HostBody, 2000 places) PASS, 0 differences; world_queries_oracle
(exe's own API and bookkeeping, 2000 frames) 179,908 checks 0 differences; coll_rec (37 test set sessions)
21,792,355 checks 0 mismatches.

For claude-clip (shared semantics): the Phase 1 adapters differ among themselves on the same native function —
prop hits as entity ids (HostBody, WallProbeWorld), HostBody overlap fraction 0, WallProbeWorld capsule as three
sphere sweeps, map flags 0x43f in zip.cpp / predict.cpp against 0x6bf elsewhere, the sync ray's position. The service
follows the native contract (docs/re/world-queries.md); msm2host/coll_answer.h is the one GTA answer both hosts can
use. The crawl body's welding (HostBody::crawlWelded) needs the mover state, which the query arguments do not carry:
the crawl cast is stopped in the service until the rule is expressed in query inputs.

Next: level-data lookups (attach volumes 0x3159a10 on 0x99e9dc0, LedgePaths 0x2cf93b0 and component lookups,
setup / env volumes answering "none"), in the order Peter's session reaches them.

## 2026-10-05 — one collision answer for both hosts; hit limits

Coordinator (2026-10-05): Phase 1's adapters on the shared native-contract answer, then multi-hit queries.

- msm2host/coll_answer.h is now every Phase 1 collision adapter's answer (aim, beam, camera, dropoff, free run, hunter,
  launch, ledge grab, mover body and ground, perch, attach collider, landing predictor, scaled ledge, sprint mount,
  swing kick, wall crawl, wall probe / wall corner, wall run, ranged entry, wings, zip and dodge to wall). The five
  disagreements are gone: prop hits have no body (entity 0), overlaps report the distance, the wall probe's capsule is
  the capsule cast, map hits are 0x6bf everywhere (zip, dodge-to-wall and the predictor had 0x43f; camera and aim had
  0), sync rays (0x2c00720: mover body and ground, predictor, sprint mount, wall run inner corner) place the hit from
  the fraction. claude-clip's map options (0) and crawl welding are kept; welding now drops each welded contact before
  the request's collector instead of discarding the cast when its nearest contact is welded.
- Hit limits: CollisionWorld::segment / capsule with a limit (one hit per primitive, the nearest kept; limit 1 is the
  single query, bit-identical on 200,000 random queries against the previous build), World::rays / sweeps /
  capsuleCasts (EngineWorld, GtaWorld with its vehicles), coll::rays / sweeps / capsules. The service uses each
  request's limit; WallProbeWorld the filter's (wall corner 8); HostBody the request's (standard 1, crawl 0x40); the
  standard body's overlap keeps the nearest contact (its 0x2bcdee0 request keeps one; Phase 1 kept every contact and
  the body read the first in traversal order).
- Other fixes on the way: wall crawl ToFall's floor probe is the sphere sweep of radius 0.1 the exe casts (0x2c00950,
  was a ray); the camera's collision sweep returns its one hit (it returned the same contact twice, flags 0); the
  wall run to ledge's CollEntity is 0x2bf17e0's id (was a raw GTA handle); mover body Hit38 is -1 (part none, as
  recorded), HitValue the body.
- Checks: world_queries_host_test (service = HostBody = WallProbeWorld records byte for byte, limits 1 and 8;
  CollisionWorld limits 1/8/64 keep the nearest; 2000 places) PASS 0 differences; world_queries_oracle 179,908 checks 0;
  single-hit CollisionWorld answers bit-identical to the previous build on 200,000 queries; the 39 host tests (tests/host,
  camhost, abilities/attach/freerun/launch/perch/predict/scaledledge/sprintmount/swingkick/wallcrawl/wallprobe/wallrun/zip
  *_host) match the 5b0496479 head: same passes, the same two failures there (scaledledge_host, zip_host_aim 123),
  after the four box-world fakes got hit limits (tests/common/box_queries.h); the Windows plugin builds.
- Engine paths (tse_game, EngineWorld, old head vs this build, same pads): peter_wallcrawl_perch, peter_jump_zips_perch,
  peter_fall_landing_perch frames.csv and native poses identical; the answers differ only in the mover's +0x188 contact
  part (0 -> -1, the native none). GTA-side changes come from what EngineWorld does not have: vehicles (unchanged rule),
  props (entity ids), the camera sweep flags (0x6bf has bit 0x40, which port/camera/collision.cpp treats as soft
  geometry: GTA walls now act as MSM2's 0x6bf walls do for the camera).

## 2026-10-05 — request filters and MSM2 surfaces on GTA's world

Coordinator (2026-10-05): request filters (layers / exclusions) and per-surface material / flags mapped from GTA
materials to MSM2's material table, with the evidence. docs/re/world-queries.md "Request filters", "GTA surfaces".

- Correction to the entry above: 0x6bf does not have bit 0x40 (0x6bf = 0x400 | 0x200 | 0x80 | 0x3f). The camera's
  soft-geometry test (port/camera/collision.cpp, flags & 0x40) does not apply to GTA's map walls, before or after.
- Filter: InsomniacCollisionFilter 0x2bd83c0 on the word 0x2bf69e0 builds. Mask: any common bit with the triangle's
  flags, 0 skips the test. Query layer (+8): table .rdata 0x5d4e358; layers 0 and 1 meet the static world (presets get 1
  from 0x35a6a80; 0x2bcdf60 leaves 0, which excludes only layer 9, a subset of layer 1's exclusions), 2-4 stop in the
  service. Exclusion sets match MSM2 collision ids, which GTA surfaces lack: an exclusion set excludes none of them, an
  include set (+0x14 bit 0) meets none (the service passes mask 0x800).
- coll_answer.h, World::rays / sweeps / capsuleCasts / convexCasts, EngineWorld / GtaWorld and the engine collision
  (Probe::accept, a surface filter on material type and entity) take the request's mask; the hit limit applies to the
  surfaces it meets. Every Phase 1 adapter passes the mask of the preset its exe function builds (the 0x2bcdee0 call
  read from the disassembly; list in world-queries.md). New request details found on the way: the dodge-to-wall fan
  (type 1) is 0x1151b60's preset 3 and its verification probes (type 2) 0x11520c0's preset 1; the launch path clear test
  0x13a9b50, floor sweep and sling validation are preset 5; the wall crawl IK rays (0x1020ce0) mask 9; the crawl body's
  vf14 0x1531170 is `(mask == 0xffff ? 0 : mask) | 0x200` with limit 0x40; the mover ground request is preset `filter`
  (0x2bce260) then the body processor's vf14, and GroundMask is that request's mask (was the constant 0x3f).
- Surfaces (engine_world.cpp msm2Surface, by GTA material type and prop / map): flags per class from the recorded
  static-world hits (map solid 0x6bf, props 0x43f, fences 0x4e7, foliage 0x42f, water 0x120, vehicles CAR_METAL props),
  material = the PhysicsAVMaterials entry of each of the 213 GTA materials, key = that entry's most recorded key or the
  install's most used material asset of it. Hit flags are per triangle (one material carries 0x6bf, 0x43f, 0x2bf, 0x6bb,
  0xbf, 0x280 in the recordings), so a class rule is the established part; which GTA polygons should carry 0x2bf / 0x6bb
  / 0xbf is open.
- Behaviour changes for GTA: props are 0x43f (movement masks still meet them, but their hits lack kWallRun 0x80 and
  kWallCrawl 0x200, so the code that tests those flags rejects them, and masks 0x80 / 0x200 alone, presets 15 / 16, pass
  them); fences 0x4e7 are not met by projectile, targeting (aim preset 13 mask 8, hunter preset 10 mask 0x10) or crawl
  masks; foliage 0x42f is not met by targeting, camera obstruction, wall run or crawl; water 0x120 is met only by
  kCamera / kWater masks (no hero movement mask: the web-zip probes, ground and wall probes pass over it); camera
  collision sweep (preset 11, mask 0x20) meets map, props, fences, foliage, water; hits carry material and key (were 0).
- Found on the way: wall crawl's grasp transition (0x112c300 / 0x112c7e0) Fall, an `unreachable` while every GTA hit was
  0x6bf, is reachable on props / fences / foliage now: hosted as ToWallRun's Fall (the host's fall, forced; native
  TransitionFall(&0, 0, null) is not forced, which needs groundGap < -0.07) — claude-crawl's area, a minimal hunk.
  world_queries_host_test's "keeps the nearest" check fired on a tie within float rounding (two triangles hit on their
  shared edge, t 0.200767726 / 0.200767741: the BVH slab test culls the node of the later one, in the single query too);
  the check now allows that rounding.
- Checks: world_queries_host_test (random preset per query on all three sides, 2000 places, 16,000 query sets; masked
  engine queries = unmasked hits the mask meets) PASS 0 differences; world_queries_oracle (random presets, query layers
  0 / 1, include sets) 176,146 checks 0 differences; coll_rec passes; the 43 host and collision tests (tests/host,
  *_host, crawl_perch_host, camera_collquery, collision_query, webdraw_host) match the 30da479a9 head: the same two
  failures there (scaledledge_host, zip_host_aim 123); the Windows plugin (snapshot files) builds. tse_game on
  EngineWorld, 30da479a9 vs this build, same pads: peter_wallcrawl_perch, peter_jump_zips_perch,
  peter_fall_landing_perch frames.csv, native_pose.csv, native_parts.csv, graph.csv identical; the answer records differ
  in heap pointers, a tracker hit's flags 0x6bf -> 0x42f (foliage, wallcrawl rows 251+) and one InitAnim near-zero float
  (fall landing frame 180).
- GTA configs to rerun (plugin behaviour changes: props, fences, foliage, water hits): sbs-perch-b1 (wallcrawl_perch,
  jump_zips_perch), sbs-landing-perch (fall_landing_perch), and any session whose path touches props, fences, bushes or
  water (wall run / crawl on props now falls or does not start; aim and hunter no longer target fences or foliage).

## 2026-10-05 — level data for Phase 2: attach volumes in, setup volumes none, LedgePaths located

Coordinator (2026-10-05): level-data cuts in Peter's order. docs/re/world-queries.md section 2 "In the standalone".

- The registries: GameplayBuiltVolumeSystem<SwingHintVolumeBuilt> (0x99e9da0; Init 0x1469140 gives the sphere database
  0x99e9dc0 its storage, 20 K entries from SharedSettings), LedgePathPoolSystem (0x99e83f0) and the scene's per-type
  databases (scene init 0x2ce9f90 from engine init) are all set up at application init, before the parked run loop,
  and empty without a zone.
- Attach volumes: engine/src/msm2/attach_volumes.h inserts every .tsvol record (the native 0x74-byte zone record)
  through the database's insert 0x3159140 as the system's zone update 0x1469630 does, record i in slot i;
  ProgramAttachVolumes runs it after Msm2Program::start (game.cpp: two lines and a member next to the world queries).
  The program's GatherVolumes and the rest run unchanged. Phase 1's VolumeIndex::spheres now tests as the query
  0x3159a10 does (squared distance against (r + R)^2, R >= 0; it compared lengths). Check: attach_volumes_oracle
  (exe code natively: Init, the inserts, the query) 10,231 records in their slots, 40,000 queries including
  2-ulp boundary and over-cap ones: 0 differences against VolumeIndex::spheres. The program run itself is not
  exercised here (no translated module in this worktree's build).
- Setup and environment volumes: HeroSetupVolume lookup 0x14544d0, 0x1454640 and VolumeHunter's 0x33dda50 /
  0x33ddbe0 read registries that are empty without a level (scene component registry, the component's handle lists
  filled from the empty scene Volume database): "none" natively, nothing cut.
- LedgePaths: the type-4 query reads the scene Curve database, filled by the scene sync for curve transforms that
  LedgePathPoolSystem shows after a zone load fills its pool slots from the zone's LedgePaths sections. The cut is the
  .tslp's DAT1 body handed to that zone load (the zone section lookup to locate); next.

## 2026-10-05 — wall grasp Fall the native way

Coordinator (2026-10-05): the wall grasp's Fall forced the fall; host it as the native call evaluates.

- The crawl host's fall exit takes TransitionFall's force: the wall grasp (0x112c300 / 0x112c7e0) passes 0, ToFall,
  the swing grasp and ToWallRun 1. The host decides it with the port's TransitionFall (AirDriver::fallTaken: forced,
  or the mover's ground gap +0x6dc below -0.07) and returns false when not taken; past the gate force changes
  nothing, so the deferred enterFall enters the same Fall.
- Oracle: state_transition_fall replays every recorded native call of 0x1103dc0 (18,580 on the test set, 18,246
  unforced, the gate's decisions and the request data byte for byte): 0 mismatches. wallcrawl_host and
  crawl_perch_host pass. The accepted crawl session crawl-20261005-190018 (peter_wallcrawl_perch and _t1004) rerun in
  tse_game: frames.csv, graph.csv, native_pose.csv, native_parts.csv identical to the 9122c9c17 head and to the
  session's own offline outputs.
