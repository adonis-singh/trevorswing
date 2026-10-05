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
