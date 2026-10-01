# engine-traffic log

Scope: PENDING Phase 2, row 4 (traffic half) and row 5. That covers path nodes, vehicle population, traffic
driving AI and ambient peds.

## Handoff

- **State (2026-10-01 06:32):** paths, node queries, node pair, driving controls and the route search wander
  are ported and bit-exact against the mapped exe. Since 06:30 the cruise task is translated with
  `engine/tools/lift.py` (as engine-world and engine-vehicle do) instead of ported by hand: GTA-layout objects,
  every GTA global named by RVA (`gdXXXXXXX` arrays in `engine/src/traffic/lifted.cpp`), virtual calls bound to
  functions there, the route search calls bound to my port. RE: `docs/re-gta/paths.md`, `docs/re-gta/traffic.md`.
  - Build dir: `data/scratch/engine-traffic/build2` (repo-root CMake; the old `build` dir has no msm2port).
    Paths cache: `data/engine/cache/paths.tsc`.
  - Route search (b5e9352): `tse_route_oracle ... 1000000` = 1M searches, 0 mismatches on all 8 checks.
  - Cruise task (4dfbb21, 96d5bda): `tse_cruise_oracle data/engine/cache/paths.tsc
    data/gta-re/GTA5_Enhanced.dump.exe 20000`: follow-route build 0x1621d30 20,000/0, state 0 OnEnter 0xf87830 +
    OnUpdate 0xf87c30 20,000/0 (exe with its own route search vs translation on the port; states after: 2
    cruising 14,584, 5: 2,956, 10: 2,460), arena + globals + rand/MWC/viewport/probe log equal. Mutations caught
    in all three translations. Regenerate with `engine/tools/traffic/lift.sh`.
  - Host functions the program sets: `gProbeStart/Poll/Cancel` (navmesh path server line test, three-point-turn
    check 0xf8a7c0) and `gNavmeshLoaded` (0x11320b0). The engine has no navmesh yet.
  - Not ported (fatal when reached): state 4 route to target (0x161ae70), flags 0x200080 next node (0x161faf0),
    flags 0x20 keep-ahead in state 0, f5e2d0 lane pass, vehicle gadgets (driving flag 0x100000).
- **Next:** cruise state 2: OnEnter 0xf87fb0 (creates subtask 0x1cc, allocator), OnUpdate 0xf881d0 (target speed
  0xf8b570, follow-route progress 0x1626e40/0x1626fa0/0x1627080), then the 0x1cc avoidance task and 0x1cb goto
  (lift instead of the hand port), lane change 0xf86ae0; then vehicle population and ambient peds.

### Older state (2026-10-01 04:20)

- The path graph and the closest-vehicle-node search are ported and bit-exact against the mapped GTA5_Enhanced
  dump.
  - Import: `dotnet <tsimport>/tsimport.dll --paths ~/Games/GTAV <out_dir>` writes `paths.tsc` and
    `import_report_paths.json`. Current output: 274 regions, 77,437 nodes, 161,630 links, 3,111 junctions.
    My scratch copy is in `data/scratch/engine-traffic/cache/`.
  - Build: `cmake -S build/engine-only-src -B <build> -G Ninja -DCMAKE_CXX_COMPILER=clang++
    -DCMAKE_C_COMPILER=clang && cmake --build <build> --target tse_paths_oracle`.
  - Test: `<build>/engine/tse_paths_oracle <paths.tsc> data/gta-re/GTA5_Enhanced.dump.exe [queries]`.
    ctest `paths_oracle` expects `data/engine/cache/paths.tsc`, which is not written there yet.
- **Verified (in-process against the exe, 5,000,000 random queries, 89 s):**
  - node_position: 75,640 checks, 0 mismatches
  - segment_dist: 2,000,000 checks, 0 mismatches
  - node_link_dist: 75,640 checks, 0 mismatches
  - axis_alignment: 75,640 checks, 0 mismatches
  - closest_in_region: 5,000,000 checks, 0 mismatches
  - closest_to_coors: 5,000,000 checks, 0 mismatches. 2,182,207 of these queries returned a node.
- **Open:**
  - Which .ynd set the game loads (update.rpf or mpvalentines). `engine/tools/gta_paths_probe.py <out>` needs
    the gta5 lock. It dumps the live region table and records GET_CLOSEST_VEHICLE_NODE and
    GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING results.
  - Not ported: the zone filter (0x12d5070) and the z <= -200 ground path.
- **Driving controls (2026-10-01 04:40):** the GoToPointAutomobile batch step and its control functions are
  ported in `engine/src/traffic/goto_point.cpp`. `tse_drive_oracle <dump> [cases]` ran 3,000,000 cases with 0
  mismatches on all five checks, and 6 of 6 mutations were caught. The task chain is in
  `docs/re-gta/traffic.md`.
- **Next:**
  - GoToPointWithAvoidance (0x1cc, batch 0x443bec0 via 0xf78a20).
  - The cruise task's route: node list 0x161b5b0, follow-route helper, target coords and speed 0xf8b570.
  - Then vehicle population and ambient peds.

## 2026-10-01 04:20 — Closest vehicle node, bit-exact

- Ported 0xf4df20, 0xf58920, 0xf58730, 0xccffd0, 0xf59330 and 0xf60d20.
- The oracle maps the dump, puts the port's region pointers into CPathFind+0x1640, and calls the exe functions
  through ms_abi function pointers.
- First run: 48 of 20,000 region scans differed. The exe binary-searches using the vehicle node count at
  +0x1c, not the total count at +0x18, because ped nodes are sorted separately. After that fix: 0 mismatches.

## 2026-10-01 06:10 — Route search wander, bit-exact

- Ported CPathNodeRouteSearchHelper: construct 0x1619eb0, start 0x161b5b0, run 0x16150f0, states 0/1/2/3/5/6,
  the wander fill 0x161a390, NextNode 0x161b940, TurnClass 0x161f810, StoppedVehicleOnLink 0x161e560, lane ends
  0x161e0d0, merge link 0x161f6c0, 0x161da80, lane pass 0xf57310, recent junctions 0xf633d0, start link 0xf78010.
- The oracle binds the exe's rand import to an LCG shared with the port, stubs the camera frame 0xd6ba20, the
  viewport sphere test 0x160e10 and the streaming request 0xf4dd70, keeps the bias point's thread-safe static
  closed with a TLS epoch of INT_MAX, and builds a fake vehicle pool.
- First full run: 14/2000 searches differed. A direct NextNode test showed the cause: the take-at-once condition
  in pass 2 is `(lanesDiffer || notOuterLane) && (laneP < straightLanes) == (link is the straight one)` in the asm
  (0x161cfe3); Ghidra printed it as `lanesDiffer || (notOuterLane && ...)`. After that: 0 mismatches.

## 2026-10-01 06:32 — Cruise task state 0 and follow-route build, translated

- Switched from hand ports to lift.py translations for the cruise task: the rest of the vehicle AI is large
  (0x1621d30 alone is 19 functions, 7,200 lines translated) and the swarm already runs translated GTA code on
  GTA-layout objects.
- `engine/src/traffic/lifted.cpp`: the runtime header is included inside `tse::traffic`, so `liftCode` /
  `liftBadTarget` are defined there without clashing with other modules. Task vfuncs (0x240 node list, 0x250
  follow route, 0x230 target, 0x2a8 search flags = 0xa, 0x2b8, 0x2c0, 0x90) switch on the vtable and trap on unknown
  ones. Vehicle vfuncs 0x1b0 / 0x1d0 / 0x78 are the same in every automobile vtable (0x263bf70, 0x263e0f0,
  0x263ee40: 0xc14d80, 0xc153c0, 0xf33740), dispatched with `@`.
- Findings: 0x8baa0 (regd entity ref) returns [ref+8] unless the network flag 0x29cb211 is set. 0xe90870 is the
  vehicle's road record or the handling's AI handling (+0x150: curves +0x20, count u16 +0x28; record +8 angle in
  degrees, +0xc speed). The three-point-turn check 0xf8a7c0 calls the navmesh path server (0x112ebf0 request,
  0x112ff40 status, 0x1130d60/0x1131040 results, 0x1131cc0 cancel) through 0x16195e0/0x1619530/0x1618860, and
  0x11320b0 before it. Callers leave the w lane of probe positions uninitialised.
