# claude-worldbugs: water, falls through the world, hosted loops (2026-10-06)

## Water (commit "Water for the host", cb1a62166 after the rebase on f37abc4ab)

The previous agent's commit (959929694) had no GTA check and no log: its scratch (data/scratch/claude-worldbugs) has
tse_game runs only (sea1: "the hero entered water (swim)", f124: the LS river bed's 2 cm crack read as "below all
geometry" before the 0.25 m sweep). Rebased on main (conflict in ported.cpp: `o.wings` and the below-all check, both
kept).

GTA check (gta5b, wb1-20261006-131154 and wb2-20261006-131811, data/scratch/claude-worldbugs/worldbugs_check.py, play 1):
an RT press in the air enters the hosted fall; the CSV host state and IS_ENTITY_IN_WATER / IS_PED_SWIMMING polled.

| test | start | hosted | handed to GTA at | in water |
|---|---|---|---|---|
| sea_lsia (sea west of LSIA) | -1816,-2540 z 60 | fall | z 0.9 (sea 0) | yes, swimming |
| alamo_fall (Alamo Sea) | 1300,4000 z 130 | fall | z 30.5 (water 30) | yes |
| alamo_swing (travel pad) | 1500,3900 z 70 | fall | z 30.5 | yes |
| zancudo_fall (Zancudo river) | -1450,2300 z 110 | fall | z 13.7 (river 13.4) | yes |
| ls_riverbed_fall (the 2 cm crack) | 835.2,-548.6 z 140 | fall, jump_land_idle, idle | stands on the bed z 58.4 | no water there |

No hosted row under the water surface in any of them (before: sea-bed walking at z -18.8 to -280 in wm-hang3).

Two fatal_handbacks, both real holes in the host's collision, not false alarms of the below-all check: after GTA's story
scripts moved Trevor (clock 12:00 -> 7:00 and a 440 m / 1.3 km jump: switch scenes) to 360.8,-583.4 and -449.8,-341.4,
the travel pad's A started a pivot_dismount and a jump over a metro / underpass opening; the host world has no
surface under 355.0,-592.3 (metro_topen_step.ybn ends there; the tunnel below is GTA interior collision, which
cache_host_world does not hold) and -447.1,-343.5. Before this commit both were endless hosted falls; now GTA takes
the ped. Interiors (MLO collision) in the host world: not done, reported.

Later checks of the same commit (wb3-20261006-134406): beach_zip (Vespucci, jump and two air zips out over the
sea) lands hosted at -1601.4,-1200.0 with the feet 0.4 m under the surface (shallow water: MSM2's water processor
has no swim depth there, GTA's ped wades), stands, hands back; beach_run: the hosted landing hands the Run to GTA
(Idle/Run hand-back), so running into the sea is GTA's. inside_hill (tp 29 m under the hill's surface at
-485.2,318, RT): `fatal_handback ... hosted fall below all geometry at -485.1 318.0 59.8`, GTA puts him on the
ground at -533.8,320.8: the below-all fatal works.

## Fall through the steep slope (Vinewood hills west, wm-hang2-20261006-051220 travel 4)

Rows 48251-48335 of wm_travel4_delperro_east.csv: sprint_mount (air_to_mount_up2m, sprint_mount_tovault_r) ->
sprint_jump -> sprint_mount -> ... up the rock slope. The second mount ends with the feet at 94.78 on
(-485.07,310.87); the host collision's surface there is 95.2 (tse_ray: ROCK, ch2_07d_0.ybn, normal z 0.35-0.47,
62 deg). The mount target is a vertex of LedgePath 42343 of gta_ledgepaths_world.tslp (roof_edge, PerchType 3) at
(-484.96,310.91,94.80): a roof edge generated on the rock slope (the 1 m heightmap counts the steep hill as a
building tier; the edge probe finds 1 m rock steps). Standing on a 62 deg slope the capsule's lower sphere is ~0.19 m
inside the uphill face. The sprint_jump from there is blocked for 7 rows, the land, then the backflip jump: blocked
for 6 rows (0.01-0.15 m a row at 9.96 m/s), then free from 48322 on: he moves 0.3 m a row through the slope.

Why the collision answers missed the terrain: castPrim (engine/src/physics/collision.cpp) does not hit a primitive the
cast starts more than kOverlap (1 mm) inside, as MSM2's body cast leaves a capsule half inside a crawled face
(testset evidence in its comment). MSM2's mover pushes out of overlaps only when the capsule's shape or up changes
(port/mover/body.cpp Morph). So once the mount had put the capsule inside the slope, every later cast ignored those
triangles and he crossed the hill. The casts are MSM2's; the start inside the slope came from the ledge data: MSM2's
roof edges have a top to stand on (data/gta/msm2_conventions/midtown_ledge_inset.json: path - surface 0.3 m inside
the edge, p10 -0.011 m, p90 0.15 m).

Fix (volumes/gen_ledgepaths.py, TOP_RISE): an edge sample whose surface rises more than 0.15 m at 0.2 m inside the
path and more than 1 m at 1 m inside is no edge (cut like a sample without an edge). The second test keeps GTA roof
edges with a lip a step below the roof behind them. Mini tile -700..-300 x 100..500 (data/scratch/claude-worldbugs/
mini_old, mini_new): before, paths 47 and 218 run over the slope (the mount's vertex is path 47's 12th); after,
no path within 3 m of it; roof-edge length 7.58 -> 6.48 km in that tile. Downtown (run.sh's inputs): roof_edge
99.09 -> 92.52 km, 4528 -> 4576 paths (cut chains); the removed edges are pitched-roof eaves of 50-62 deg and
ledges against a wall (profiles in data/scratch/claude-worldbugs/rej.py output), none on a flat roof.

## The two "stuck for minutes" places: MSM2's states on the travel pad's input, not host loops

The travel pad (wholemap_check travel) repeats RT 70 rows, A 6 rows, 8 rows with the stick forward all the time.
- 267,-719 (wm-hang-20261006-042652 travel 1, rows 4807-10514): Trevor stands on the roof against
  prop_aircon_l_04 (tse_ray: its face 0.06-0.5 m in front of him, a downward-facing chamfer, normal z -0.34, at
  z 82.5-83.8, the box top at 84.5). Every cycle starts at the pad's A (buttons 4096 on the jump row): sprint_jump
  at 20 m/s into the box and up into the chamfer, z rises 0.12 m, jump_land for the rest of the 84 rows; 2 m of
  drift in 50 s. RT is up during the A rows and the 8 after them, so the jump starts without it, and the chamfer
  is no wall-run face.
- FIB facade 119.7,-726.1 (wm-iplsbs-20261006-050028 travel 1, rows 10296-19849): rows 10296-12186 climb the facade
  16 m a cycle (wall_run -> A: wallrun_l_tocrawl -> crawl -> A: crawl_jump -> RT: wall_run, z 48 -> 232). At the
  top (z 235.85, under the tower's overhanging crown) each cycle is wall_run_outro_up (53 rows) -> fall -> the pad's
  A: zip (air_sling) -> swing_jump at vz 18.7 into the overhang -> wall_run again at the same height.
Each state change in both is a transition MSM2's ported code takes on that frame's input; nothing is re-entered by the
host (no hand-back, no fatal, no coverage exit in the spans). Rerun from the same spots on current main
(wb3-20261006-134406, 40 s travel pads): 267,-719 does a sprint_mount onto the aircon box at the second A and
travels away; the FIB start climbs, crawls, swings off and travels 600 m. No host loop to fix.

## Whole-map fuzz in GTA (freeplay_fuzz.py gta --world, gta5b, play 1)

wbfuzz1-20261006-132625 (seeds 9000-9027, 1800 rows) and wbfuzz2-20261006-135027 (9100-9127, 2400 rows), the 14 WORLD_STARTS: 56 scripts,
no hang and no stuck finding. Fatal hand-backs:
| finding | count | spots | area |
|---|---|---|---|
| wall_run "swing anim: no layer-0 instance pushed a pose (f5b6c18d flags 00180200 updates 1)" | 3 (+1 in wb3) | air_delperro_pier, air_paleto, 267 | wall run graph (claude-freeplay called it intermittent) |
| roll "air: no snapshot for jump type 32" | 2 | air_delperro_pier, beach_vespucci | AirTuning has no kind 0x20 (as 0x17 before, claude-freeplay's splice) |
| "hosted ... below all geometry" | 5 (+5 in wb2/wb3) | Pillbox Hill hospital / metro (355,-592), Mount Zonah (-448,-340), Paleto hospital (-244,6325), the storm drain under fwy_04 (247,-476 and 237,-508) | holes in the host world, below |

The below-all fatals are where GTA respawned Trevor after a GTA-state fall killed him (the hospitals: clock +19 h,
teleport) or next to tunnels. tse_ray on cache_host_world finds nothing under those points down to -1000: the metro
bounds (metro_t_stair, metro_t_join, metro_topen_step) end at y -592.0, v_31_tun_07 at y -474.9, v_tunnels_0 holds
only the water, and the Paleto hospital lobby has a roof (36.6) and no floor. GTA has floors there (the ped stands);
these interior pieces are missing from the host's collision (the importer's RunInteriors takes 821 interior ybns of
472 MLO instances; these are not among them). Before the water commit each was an endless hosted fall; now GTA takes
the ped. Not fixed: importing the missing interior collision.

### World data rebuilt with the rule

- data/scratch/claude-worldbugs/rebuild_ledges.sh: run_world.sh's ledge steps on the 45 done tiles (cwextract 3.0 and
  0.3, heightmap, features, candidates, gen_ledgepaths npz; collision and features deleted again; the tiles' volumes
  untouched), downtown's files from run.sh's inputs (data/gta/ledgepaths/gta_ledgepaths.*), then merge_world.py.
  Before: data/scratch/claude-worldbugs/ledges_before.
- gta_swing_volumes_world.tsvol / .npz byte-identical to before. gta_ledgepaths_world.tslp: 156,191 -> 141,341 paths;
  only roof_edge changes: 37,737 paths / 540.5 km -> 22,887 / 371.5 km. Of the 75,249 removed roof-edge points
  41,891 lie on ROCK, then GRASS_SHORT, DIRT_TRACK, SANDSTONE, MUD, GRAVEL; 1,604 on CONCRETE. Kept points: CONCRETE
  first, ROCK 46,490 -> 4,599 (cliff tops that are flat stay). No path within 3 m of the slope's mount vertex.
- Downtown edges removed near the six handback configs' hosted paths: slingshot 3.8 m, web_wings 3.8 m, the others
  56-109 m away; all six re-rendered on this data (below).

## Handback-3 re-render on main (task: anim_dropped and the accepted handback-2 behaviour)

hb3m-20261006-132714 (gta5, main b2cc285c1, old ledge data) and hb3n-20261006-150116 (gta5b, same commit, the rebuilt
ledge data; these are the ones on the Mac, ~/Desktop/trevorswing-videos/handback-3/, mp4 + txt each, replacing the
12:47 files of the same six names; peter_wallcrawl_perch and wings_climb_d150_perch there are still claude-freeplay's).

| config | anim_dropped | landing_falls | hand_back_snap | root_step_max | pass |
|---|---|---|---|---|---|
| corners_turns_perch | [] | [] (hb3m: [[863, 975]], GTA's run vaulting the parapet after the hand-back) | [] | 19.0 | True |
| peter_air_tricks_perch | [] | [] | [] | 112.1 at 300 | False |
| peter_fall_landing_perch | [] | [] | [] | 25.5 at 223 | False |
| peter_slingshot_perch | [] | [] | [] | 22.6 at 470 | False |
| web_wings_perch | [] | [] | [] | 74.2 at 336 (swing kick -> wall run; 58-60 at the same row before) | False |
| peter_jump_zips_perch | [] | [] | [] | 30.5 at 212 | True |

Frames looked at (6 per config, data/scratch/claude-worldbugs/frames2): air_tricks keeps the fast-fall pose through
the fall at 354 and 383 (the handback-2 F1 standing pose is gone); swing kick, wall run, crawl, glide (with wings),
landings and hand-backs look as in handback-2 (upright, no snap). The remaining failing checks are the ones listed in
claude-freeplay.md for handback-2 (air_tricks path divergence, web_wings camera step, slingshot root step).

Render note: another agent's render script moves the same STOP files; two of my composites stopped on
"SBS encoding stopped by owner/root STOP" and STOP / msm2-harness STOP were left as .held after both scripts; I put
them back (no render running) and re-rendered the two.

## Not fixed, for others
- Missing interior collision in cache_host_world (metro at Pillbox Hill 355,-592; storm drain v_31_tun_07 ends
  247,-476 / 237,-508; Mount Zonah ramp -447,-343; Paleto hospital lobby -244,6325): hosted moves there now end in
  the below-all fatal (GTA takes the ped).
- wall_run "no layer-0 instance pushed a pose (f5b6c18d flags 00180200 updates 1)": 4 fatals in 61 GTA scripts.
- roll -> jump "air: no snapshot for jump type 32": 2 fatals; AirTuning needs kind 0x20.
