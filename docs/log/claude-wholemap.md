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

- IPL groups, the sprint mount fatal and the freeze: next section. Low towns' volumes: its own section.

## 2026-10-06 morning: freeze hunt, IPL state, sprint mount fatal

### Freeze 4 s after a square swap (wm-world4-20261006-030609)

- Instrumentation (merged with this section): the plugin CSV has `sq_build` (a square build running on its worker),
  `sq_free` (the replaced square being freed on its worker), `sq_us` (the script thread's time in GtaWorld::stream that
  frame) and `sq_swaps`; ctl_out.txt has one `evt square frame=.. box=.. build_ms=.. swap_us=..` per square swapped in.
- Hang dump (gta/plugin/src/hangwatch.cpp): a watchdog thread in the core; when core_tick has not run for 3 s it
  writes every thread's stack of the GTA process (module+rva and the nearest export) to `<ctl>/hang.txt`, up to 3
  times 10 s apart. It reads the loader's module list and each module's .pdata itself (no ntdll lookup that could
  wait on a lock a suspended thread holds), no heap. session.py keeps hang.txt and the core DLL; fault_sym.py names
  the core's frames. Checked with the new `stall 5000` command (wm-hang2-20261006-051220): the script thread's stack is
  Sleep <- the core's stall handler <- core_tick <- TrevorSwing.asi <- ScriptHookV's fiber; 150 threads dumped; GTA's
  own hang watchdog (0x12c4c0, docs/re-gta/boot.md) is the thread sleeping at GTA5_Enhanced.exe+0x12c6a4.
  The dump also runs in play.sh sessions, so a freeze while the user plays leaves its stacks in hang.txt.
- Not reproduced: 14 swing runs of 120-180 s (wholemap_check travel, started from Legion, the freeway south of it
  and the Del Perro pier) in wm-hang-20261006-042652, wm-ipl-20261006-044122, wm-iplsbs-20261006-050028 (gta5b) and
  wm-hang2-20261006-051220, then 15 min idle in wm-hang2, and 5 more in wm-hang3-20261006-055545: 82 squares swapped in
  during the first 14 traversals (114 square events with the teleports), up to 3 km from the start, no freeze, no
  fatal.
- One dump in wm-hang3 (hang.txt, 05:58:23): a 3.2 s stall during the teleports before the first travel (no gap in the
  travel CSV; between the square events of frames 2201 and 3024). GTA's game-loop thread (the one that runs the
  script fibers) was in GTA5_Enhanced.exe+0x78268f -> sl.reflex.dll -> sl.common.dll -> nvapi64.dll -> d3d12core.dll
  (vkd3d-proton) -> winevulkan.dll (frame pacing: NVIDIA Streamline Reflex through dxvk-nvapi into a Vulkan wait),
  the render thread was recording a command list and a vkd3d fence thread was in vkWaitForFences; no plugin frame on
  any thread. settings.xml has ReflexMode 0 on both instances. Whether the freeze is this wait never returning is not
  shown: the next freeze leaves its hang.txt.
- Per square: build 0.27-1.94 s on the worker, the swap frame's stream() 140 us to 1.9 ms. Of 151,101 travel frames
  2.5 % had a build running; of the 779 frames over 34 ms, 9.9 % (77) did: a build on the worker makes a slow frame
  about 4 times as likely (the box ran at load 20-40 with MSM2 and builds beside it). No slow frame had a free
  running.
- What the old freeze was not: no plugin wait on a worker happens 4 s after a swap (the script thread joins the build
  thread at the swap, in next_.get(), and the previous free thread when it starts the next free; both at the swap
  frame), and the square's replacement holds no handle into the old square (hits carry entity ids, not instance
  indices). GTA froze the same way before the whole map: GTA's own hang watchdog crash (60 missed main-loop heartbeats)
  is in the CrashLogs of both instances from 09-30, 10-02 and 10-05 (claude-freeplay: once with the game idle at
  Legion for 15 min). Cause still open; the next occurrence has hang.txt.
- Found on the way (not this task): the travel pad gets the hero stuck for minutes in hosted loops at two places:
  (267,-719, z 81.6), jump_land <-> jump moving 2 m in 50 s (wm-hang-20261006-042652 travel 1), and the FIB tower
  facade (119.7,-726.1, z 235.85), wall_run (wall_run_outro_up) -> zip -> swing_jump -> wall_run for over 2 min
  (wm-iplsbs travel 1, both with RT and the stick held).
- Found on the way (not this task): through a steep slope into an endless fall (wm-hang2-20261006-051220 travel 4,
  frames 48306-49723, Vinewood hills west, x -485): Trevor lands hosted on a 62 deg rock slope (ch2_07d_0.ybn, the
  host's ground ray hits z 96.12 at (-485.2,311.4), he stands at 96.14), does stand_sprint_jump_backflip uphill (+y) and
  is 4 m inside the slope 18 frames later (z 94.96 at y 315.6, the slope rises about 1.8 m per m there); GTA's
  height-above-ground reads his z from then on (no ground under him). He swings and falls on inside the hill (z 39
  at y 423, where a host ray from above first hits a roof at z 105), is at z -87 at frame 48724 and z 118.9 at 48824, then stays in hosted
  `fall` with vz -100 m/s until the pad ends (frame 49723) while his z rises from 124 to 150. 15 min later (idle) he
  stands on the ground at (-476,558,119).
- Found on the way (not this task): the sea (wm-hang3 travel 5, frames 58637-62127, west of LSIA): Trevor zips over
  the water hosted, goes under the surface at (-1816,-2540) (frame 58665, zip), keeps zipping and swing-jumping under
  water, lands on the sea bed at z -18.8 (jump_land) and later traverses at z -140 to -280 (through the sea bed) while
  GTA puts him back at (-1828,-2826, z 14) on alternate frames: the host's square flips between the two places, 38
  squares in 9 s (builds of 67-166 ms). The host world has no water and the ported Swim() transition answers false, so
  nothing hands him to GTA in water; downtown never reached the sea.

### IPL state (data/engine/ipl_active.txt, shared)

- engine/src/core/world.cpp had `a scripted ymap never loads` before the group test, and the importer flags every
  map-group ymap scripted (World.cs Scripted(): CMapData's script flag): no map-group ymap ever loaded, in the host,
  tse_game or the renderer; ipl_active.txt only switched static ybns (BoundMapGroup). Now a map-group ymap loads when its
  group is active, another scripted root ymap when it is active by its own name (REQUEST_IPL of a ymap).
- gta/harness/ipl_state.py queries every map group and scripted root ymap of data/engine/cache and cache_host_world
  (ymaps and static bounds) besides its old sources; `s:` native arguments take %XX escapes (`mg-flight school 5`).
  Run in wm-ipl-20261006-044122 (12:00, the 100% save as boot.py loads it): 709 names, 141 active (was 382 queried,
  32 active). engine/tools/ipl_active.py wrote the new data/engine/ipl_active.txt (141 lines; the old one is in
  data/scratch/claude-wholemap/ipl_active_old.txt). No group of the old file is inactive.
- Scripted root ymaps active: the `_lod` ymaps of the active groups and two occluder ymaps (occl_meth_grp1,
  ship_occ_grp2); none has collision.
- What the host gains (data/scratch/claude-wholemap/ipl_diff.py, CollisionWorld's selection): whole map 1,590
  entities with collision and 39 ybns, nothing lost: Vespucci and Chumash day props (vb_30/33/34/35/36_day, ch1_01_day,
  ch1_12_props_day), the Sandy and Grapeseed trailer parks and Trevor's trailer (trailerpark{a..e}_grp2,
  trevorstrailer, methtrailer_grp3), canyonriver01, dockcrane1, plane_crash_trench, farm_burnt_props, triathlon props,
  golf flags, fruit stalls, ... Downtown's cache: 50 entities (FIB atrium glass atriumglstatic 38 at z 263,
  dt1_03_shutter, dt1_21_prop_lift_on, golf flags, id2_14_pre_no_int) and 9 ybns (carwashes, dt1_03 shutter and
  garage, fakeint, id2_14).
- Day/night: the day groups (vb_*_day, ch1_01_day/morning) are GTA's state at 12:00 (and at the side-by-sides' 14:00).
  GTA swaps them by the hour; the file holds the day state.
- Downtown side-by-sides: the nearest changed collision to any config's last GTA hero path (all 29 configs, their
  latest sbs CSV) is 83 m away (bounding sphere; dt1_03_shutter for high_swings_perch and peter_fall_landing_perch),
  farther than the host's map queries reach (kCoverMargin 60 m). Rerun on the new state in wm-iplsbs-20261006-050028
  (scratch sbs_cmp.py, aligned on the padscript start):
  | config | previous run | same host state | first row over 1 cm | at the end | state sequence |
  |---|---|---|---|---|---|
  | high_swings_perch | slingfix-20261005-231059 | 673 of 673 | 192 | 0.22 m | same |
  | peter_fall_landing_perch | part8e-20261006-030533 | 865 of 900 (first difference row 224) | 183 | 0.04 m | same |
  | peter_swing_launch_perch | wm-final-20261006-040303 | 664 of 665 (row 240) | 177 | 2.29 m | same |
  Two earlier runs of each on unchanged state differ more (high_swings_perch 589 of 673, 24 m at the end;
  fall_landing_perch 506 of 900; swing_launch_perch row 240 and 1 cm at 192): the reruns are within GTA's run-to-run
  variation.
- Engine tests on the new file and rule (worktree build): collision_query 0 failures (capsule hits 274 -> 275),
  world_queries_host PASS (rays hitting a prop 60 -> 61), world_queries_oracle PASS (26,809 checks), map_probe_host
  PASS.

### HostSprintMount "no clip playing on layer 0 at entry" + access violation

- The three sessions with the fatal (handoff1-20261005-201946, wm-world-20261006-023025, wm-world2-20261006-024256)
  ran plugins built before 9ba6c9c17 (claude-freeplay: a mount from GTA's ground requests the Run layer).
- Current tree (main + this branch), wm-ipl-20261006-044122: the same Sandy Shores wall test that hit it in wm-world2
  (wall 2, heading 68: gta, jump, fall, jump_land, gta, sprint_mount) and a new mount test (run at the wall with RT held
  from the padscript start: the first entry after Host::restart is a sprint mount from GTA's ground; Sandy wall 1:
  gta, sprint_mount, jump, sprint_mount, jump, jump_land_idle) enter the mount with no fatal. At the other walls
  (Paleto, Legion, Sandy hangars) the RT run enters nothing (GTA keeps the ped).
- The access violation after it is the plugin's own std::abort(): a fatal outside play mode aborts (core_tick), and
  the fault's core frame is core_tick.cold right after `call abort` (fault_sym.py on wm-world2's DLL: core+0x3e82a7;
  objdump: the return address of `call 328387378 <abort>`); the faulting rip 0x6ffff52ac9fe is in a Wine DLL under it.
  Fault reports now name the module and nearest export of a non-core rip.
