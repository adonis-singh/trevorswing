# claude-wholemap: the whole GTA map as the swing area (2026-10-05/06)

User request (live play): "Make the whole map the swing area."

## What the host reads (gta/harness/plugin_data.txt, read by gta.sh and play.sh)

| env | file | size | content |
|---|---|---|---|
| `TREVORSWING_VOLUMES` | data/gta/volumes/gta_swing_volumes_world.tsvol | 11.9 MB | 93,776 swing volumes; downtown's 10,231 first, byte-identical to gta_swing_volumes_v1.tsvol |
| `TREVORSWING_LEDGEPATHS` (new) | data/gta/ledgepaths/gta_ledgepaths_world.tslp | 105 MB | 156,191 ledge paths; downtown's 23,843 first, path records and points byte-identical to gta_ledgepaths.tslp |
| `TREVORSWING_ENGINE_CACHE` | data/engine/cache_host_world | world.tsc 89 MB, collision.tsc 4.6 GB (mapped) | the whole map's entities and collision; a 1.5 km square around the ped is built |
| `TREVORSWING_IPL` | data/engine/ipl_active.txt | | unchanged (32 active groups) |
| `TREVORSWING_TUNING`, `TREVORSWING_ANIMGRAPH` | unchanged | | |

- gta.sh start takes plugin_data.txt from the tree the started core was built in (`<tree>/gta/plugin/build/`), so a
  worktree core runs on the data it was written for (merged first, d594b220a). data/engine/cache (Phase 2 renderer)
  is not read or written by the host; tse_game, sbs_host's native side and freeplay_fuzz keep downtown's files.
- Before: CollisionWorld built at init over the whole cache (downtown: 42,576 instances, 4.73 M primitives, 0.85 s,
  0.96 GB RSS natively). drawables.tsc (3.4 GB) and textures.tsc (8 GB) were mapped but never read.

## Import (engine/importer `tsimport --collision`)

- `dotnet data/engine/bin/tsimport/tsimport.dll --collision ~/Games/GTAVb data/engine/cache_host_world -16000 16000 -16000 16000`
  (built from this branch): 127-151 s, world.tsc 89 MB (725,837 entities, 119,741 archetypes), collision.tsc 4.6 GB
  (61.3 M polys, 44.9 M verts, 8,320 static ybns, 821 interior ybns, 4,960 archetype bounds of the 45,425
  archetypes with an HD/orphan-HD user), 17 failures (`entity_no_archetype`, des_* rayfire objects).
- Plus empty drawables.tsc/textures.tsc and hard links to data/engine/cache's timecycle/heightmap/fxtextures/sky/
  cloudhats (tse::Cache maps every file). data/engine/cache (Phase 2 renderer) untouched.
- One new archetype case: `prop_beach_lg_stretch` (time archetype, non-dynamic, plain bound) gets no flags from
  fn_132e3e0; collision.cpp fataled on it, now it meets no probe (the only one in the map).

## Memory: whole map built at once is too big, so it streams

- Whole map in one CollisionWorld (tse_ray): 332,315 instances, 60.1 M primitives, 9.4 s, 8.3 GB RSS (about 6 GB
  anonymous). Too much inside GTA's process next to the user's game.
- Now: CollisionWorld takes an xy box (bounds whose box meets it). GtaWorld::stream keeps the 1.5 km square around
  the ped, rebuilt on a worker thread (std::async, GTA's MXCSR) once the ped is 300 m (per axis) from its centre,
  swapped in when done. covers() = that square and the map's loaded entities' box (x -3956..8675, y -6017..8154),
  each less 60 m. forceEnter waits for the square (streamNow) so a tp + forced entry works.
- Tile builds natively: downtown -1500..0 x -1500..0: 3.65 M prims 0.63 s; Paleto: 2.72 M 0.48 s; Sandy: 3.11 M
  0.53 s; Vinewood: 2.94 M 0.53 s. 3,000 rays per box (vertical + random 50 m) identical to the whole-map world,
  bound names and poly indices included.
- Swap (2026-10-06): freeing the replaced square took 18-30 ms on the script thread (natively, squares at Legion,
  +300 m, +600 m, Vinewood, Del Perro, Paleto, Sandy: 2.4-3.3 M primitives; build 0.63-0.78 s). It is freed on a
  worker now (6079e2233).

## Swing volumes and ledge paths for the whole map (volumes/run_world.sh, merge_world.py)

- 1.5 km tiles x -4500..6000, y -4500..9000 (+150 m margin), run.sh's pipeline per tile in data/gta/world/<x>_<y>/
  (385 MB). The run of 2026-10-05 was killed at 00:01; resumed 2026-10-06 01:26-02:05 (2 tiles at a time, 3 cores
  each, swarm.slice, peak 12.6 GB). 45 tiles done, 18 failed: open sea / no collision (x 4500 column, x -4500 south
  and north, y 7500 except 0 and -1500). Volumes per tile in data/gta/volumes/gta_swing_volumes_world_stats.json
  (e.g. -1500_4500 7,354, 0_4500 7,458, -1500_6000 897 (Paleto), 1500_3000 881 (Sandy Shores)).
- Fixes on the way: the system dotnet was removed at 01:00 (pacman -Rns dotnet-sdk); cwextract, ycdtool and tsimport
  run on data/tools/dotnet10/dotnet (merged c404a9b9f). gen_ledgepaths.py: a tile without poles keeps its roof
  perches (failed 6 tiles with land before). gen_ledgepaths.py's npz holds float64 points: merge_world's downtown
  records came back from float32 before (centres and radii differed in the last bits); merge_world.py now asserts
  downtown's .tsvol records and .tslp path records and points are byte-identical. Regenerating downtown's ledge
  paths from data/gta/features gives byte-identical gta_ledgepaths.tslp and .dat1.
- Incident: a `git rebase` in this worktree at 01:37 swapped volumes/gta_collision.py under a running tile
  (candidates.py of 3000_3000 ran main's copy, without TS_GTA_DATA) and rewrote data/gta/features/candidates.npz
  from downtown's inputs. Downtown's ledge paths regenerated from it are byte-identical; the tile was rerun.

## GTA checks (gta5/gta5b, session.py, gta/harness/wholemap_check.py)

Per spot: tp, wait for the square, then (1) run, A, RT hold, release, A, land; (2) face the nearest wall the host's
own rays find, run, A, hold RT. States from the plugin CSV, feelcheck.checks per log, frame time = CSV dt.

Baseline: main's core (d594b220a), downtown data, wm-base-20261006-020150. Whole map: this branch,
wm-world-20261006-023025, wm-world2-20261006-024256, wm-world3-20261006-025336, wm-travel2-20261006-035108,
wm-travel3-20261006-035523 (contact_sheet.png in wm-world-*023025, wm-world3, wm-world4, wm-travel3), and after the
rebase on main's 9baca9731 (vehicle boxes in capsule casts and overlaps, now on the streamed square)
wm-final-20261006-040303: sbs + every spot + travel:fwy_south (765 m, 3 swaps) + Paleto, rc 0, no fatal.

| spot | baseline (downtown data) | whole map |
|---|---|---|
| Legion Square | swing, zip, swing jump, land | swing, release, land; wall test: jump, swing, wall_run, land |
| Vinewood Blvd (300,200) | not covered: GTA only | swing, wall_run, wall_crawl, land; wall test: swing, wall_run, jump, swing, land |
| Del Perro pier (-1640,-1060) | not covered | swing, wall_run, jump, land; wall test: swing, wall_run, swing, land |
| Paleto Bay (-150,6400) | not covered | jump, wall_run, zip, swing jump, land |
| Sandy Shores (1900,3800) | not covered | hosted jump/land and sprint_mount only: 2 volumes within 50 m, nothing to swing from |
| Sandy Shores hangars (1650,3550) | - | swing, swing jump, land (wall test) |
| Vinewood hills (700,1200, z 326) | not covered | swing, release, zip, swing jump, land |
| travel: swing south for 56 s from the freeway 290 m south of Legion | - | 793 m, 3 squares swapped in during the traversal (at 3.6 s in sprint_mount, 24 s in swing_jump, 47 s in airdive): swing, zip, swing jump, wall_run, wall_crawl, airdive, land; no frame over 34 ms after the padscript start (wm-travel2-20261006-035108) |

- Every hosted landing ends on foot, not ragdolled. feelcheck fails on every run, baseline included: the
  `cut gta>jump` camera step at the hand-over (0.27 m vs 0.24, also in baseline) and, in most whole-map runs,
  `landing_falls` (GTA's falling/ragdoll flag within 2 s of the hand-back).
- Plugin fatal (pre-existing, seen in handoff1-20261005-201946): `HostSprintMount: no clip playing on layer 0 at
  entry`, then an access violation, when the first entry after a padscript restart is a sprint mount (running into
  a wall with RT): Paleto and Sandy wall tests.
- Contact sheets: Trevor swinging over Legion Square, wall running up the Chinese theatre facade on Vinewood Blvd,
  hanging under the Del Perro pier coaster, wall running a Paleto motel wall and jumping onto its roof, swinging
  and climbing a rocky Vinewood hillside, swinging from a tree at the Sandy Shores hangars, swinging over the
  freeway and roofs from Legion Square to Strawberry.
- Travel: 3 runs with squares swapped in during the traversal ran clean (wm-travel2: 3 swaps over 793 m;
  wm-travel3: 3 swaps over 883 m, 2 over 712 m), 1-3 frames of 50-67 ms each besides the padscript start, not all
  near a swap. One earlier run (wm-world4-20261006-030609, the first with the off-thread free) froze the game at
  frame 5722, 4 s after a swap, ~500 m from Legion (jump_land -> jump; no plugin fatal or fault, no reply after);
  not reproduced in the 3 runs since, cause not found.

## Frame time and memory (game on adipc under the swarm's load, 60 fps cap)

| | baseline | whole map |
|---|---|---|
| frames after the padscript start, all spots | median 16.65 ms, p99 20.5, 5 over 33 ms in 6,826 | median 16.67, p99 22.5, 8 over 33 in 13,447 (wm-final) |
| hosted frames | median 16.80, p99 23.2 (312, downtown only) | median 16.68, p99 23.6, 6 over 33 in 7,795 (wm-final) |
| padscript start (Host::restart) | 45-64 ms frame on some runs | 67 ms frame on every run (reloads the 105 MB .tslp: 156 K curve objects) |
| GTA RSS at boot | 5,811 MB | 5,795-6,504 MB (3 boots) |
| GTA RSS after the 6 spots | 6,153 MB | 6,987-7,045 MB; 7,655 MB after 6 spots + 765 m travel (wm-final) |

## Downtown as before

- sbs peter_swing_launch_perch (worktree config) on the whole-map build vs its last result
  (batch-peter_swing_launch_perch-20261005-202319): same state sequence (beam_idle, jump, fall, swing,
  point_launch, launch_jump, fall, jump_land, gta); wm-world-*023025: same host state on all 672 rows, position
  within 1 cm to row 205, 2.5 m at the end; wm-final (rebased): 671 of 672 rows (row 240), 1 cm to row 199, 0.41 m
  at the end. The two earlier runs of that config differ the same way (1 cm to row 178, 1.4 m at the end).
- Legion swing test: wm-final has baseline's sequence (swing, swing_release, zip, swing_jump, fall, jump_land_idle).
- Main's current core leaves the covered area there: the route ends at y -1504, south of downtown's cover (y > -1440),
  so main hands back at row 353 (`uncovered`); the whole-map build does not.

## Left

- IPL groups: 187 map groups of the whole-map cache were never queried by ipl_state.py (iplq.json in
  wm-world-20261006-023025; `mg-flight school 5` has a space and cannot be queried); 64 are active in the 100%
  save, 25 of them with collision, 18 of those outside downtown (canyonriver01, chophillskennel, trevorstrailer,
  trailerpark{a..e}_grp2, dockcrane1, plane_crash_trench, methtrailer_grp3, ...). The host treats them as inactive:
  no collision there. data/engine/ipl_active.txt is shared with tse_game and the renderer, and 17 of the 64 are in
  downtown's cache (7 with collision), so adding them changes downtown; not done.
- Sandy Shores and other low towns have few volumes (the generator is tuned on downtown).
- HostSprintMount fatal above.
