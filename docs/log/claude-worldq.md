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
