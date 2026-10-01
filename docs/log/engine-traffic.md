# engine-traffic log

Scope: PENDING Phase 2, row 4 (traffic half) and row 5. That covers path nodes, vehicle population, traffic
driving AI and ambient peds.

## Handoff

- **State (2026-10-01 04:20):** the path graph and the closest-vehicle-node search are ported and bit-exact
  against the mapped GTA5_Enhanced dump. RE notes: `docs/re-gta/paths.md`.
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
