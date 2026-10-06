# claude-interiors: the "missing interior collision" spots, the wall run layer-0 fatal, jump type 0x20, web_wings 336 (2026-10-06)

Worktree data/worktrees/claude-interiors. Scratch data/scratch/claude-interiors.

## 1. The below-all spots: GTA has no floor there either

Task: the host's collision has nothing under spots where GTA has floors (Pillbox Hill hospital and metro 355,-592; the
storm drain 247,-476 / 237,-508; Mount Zonah -447,-343; Paleto hospital -244,6325; later Rockford Hills City Hall
-544,-190).

### What the host imported there (offline)

- tsimport `--bounds-near` and a new `--entities-at` (every entity of every .ymap in the archives, mounted or not, whose
  archetype box holds the point; MLOs by their rooms' boxes, as MLO archetypes have bbMin = bbMax = 0): the metro
  (metro_t_join, metro_t_stair, metro_topen_step) and the drain (v_31_tun_06, v_31_tun_07) MLO instances are imported
  with every interior .ybn their manifests list (hi@ ones included). Their room entities at the points have no bounds.
  Mount Zonah, Paleto and City Hall: no MLO instance holds the points; the buildings (bh1_22, cs1_05, bh1_21) are
  shells with a roof and no floor (fake interiors: bh1_22_fakeint, dt1_06_pillbox_int, no collision).
- tse_ray / scratch vline.py (every triangle a vertical line meets, per bound): nothing under the exact fatal points.

### What GTA has there (gta5b ip-20261006-155551, interior_probe.py; gta5 ip2-..., probe2.py)

Per fatal point: GTA LOS probe straight down from 0.5 m above the point (all include flags) and the host's hostray on
the same segment; Trevor tp'd to the point.

| spot (fatal row) | GTA probe down | host ray | Trevor after the tp |
|---|---|---|---|
| Pillbox 355.0,-592.3,30.6 | nothing to -29 | nothing | falls into the metro, lands at 355.2,-589.5,17.9 (interior metro_t_join) |
| Pillbox 362.2,-576.6,23.4 | nothing | nothing | 362.3,-578.7,17.8 (metro_topen_step) |
| drain 247.5,-475.9,39.3 | nothing (the freeway deck at 41.16 above, both) | nothing | 246.9,-480.1,34.5 |
| drain 245.8,-475.9,35.4 | nothing | nothing | 245.6,-479.8,34.4 |
| drain 237.0,-508.2,32.2 | nothing (deck at 32.87 above, both) | nothing | stands on the deck |
| Mount Zonah -447.1,-343.5,35.9 | nothing | nothing | falls through the world (z -28 at 27 m/s) |
| Mount Zonah -448.4,-339.8,18.5 | nothing | nothing | falls through the world |
| Paleto -244.3,6324.8,33.2 | nothing (lobby roof at 35.34 above, both) | nothing | falls through the world |

GTA's and the host's answers agree on every segment (the hits above match to the mm). The host has not lost GTA
collision at these spots. The fatals have two causes:

- The hospitals (Pillbox, Mount Zonah, Paleto): the spot is inside the hospital lobby, a fake interior with no floor.
  GTA's respawn after a death walks Trevor out of it; the fuzz pad (A, RT) started a hosted move during that walk-out
  (wb2 sea_pier: gta -> pivot_dismount at -447.2,-342.8,35.5 -> jump -> fatal; wbfuzz2 9124 at Paleto). City Hall
  -544,-190 is inside bh1_21's shell (roof 51.2, nothing under it in either world; the plaza around it, -534,-200
  and -549,-180, has ground at 37.2).
- Openings: the Pillbox Hill metro shaft (the street has a hole; the metro floor ends at y -591.95) and the gaps under
  freeway fwy_04 above the drain. The below-all check swept a 0.25 m sphere straight down: a hero 0.35 m past the
  metro floor's edge is caught by his capsule (GTA's ped lands on it), but the check found nothing and threw.

### Fixes

- Below-all check (ported.cpp belowAllCheck): sweeps the hero mover's capsule radius (moverFull().capsule.radius)
  instead of 0.25 m.
- Respawn walk-out (gta5b ip2-20261006-162724, probe2.py: Trevor killed at -470,-330, polled every 0.6 s):
  dead for 9 s, then GTA puts him at -447.20,-342.84,35.50 (the sea_pier fatal's pivot_dismount point exactly;
  height above ground 35.5: no floor) and walks him out to -452.1,-346.1,34.4 over 6 s with IS_PLAYER_CONTROL_ON
  false from 9.1 s to 14.8 s; control comes back at 15.4 s on the pavement. The host's entry test (host.cpp `ready`)
  does not look at player control, so a pad press during the walk-out enters a hosted move inside the lobby. Not
  changed here: host.cpp's entry condition is claude-ground's rework (uncommitted in its worktree); the fix is
  `PLAYER::IS_PLAYER_CONTROL_ON(PLAYER::PLAYER_ID())` in that condition while the host is not active (the host itself
  turns control off only while active).
- City Hall (same session): Trevor tp'd to -544,-190,45 falls through the world in GTA too (z -20 at 27 m/s); GTA's
  and the host's probes agree at -544,-190 (nothing), -544,-205 (37.22), -544,-215 (36.65), -534,-200 (37.21). The
  spot is inside bh1_21's shell; the plaza in front has ground in both.

### Importer: MLO room entities (a real gap, not the cause of these fatals)

- RunInteriors placed each MLO instance's interior .ybns, but none of the instance's rooms' entities: interior props
  with collision (counters, beds, scaffolds, generators) were missing in every interior.
- WorldImport now adds each region MLO instance's CMloArchetypeDef entities (not the entity sets, which scripts
  toggle) at their world placement (CodeWalker's MloInstanceData: instance position + orientation applied to the
  offset; orientation the instance's times the entity's inverted rotation, written as the CEntityDef rotation the
  engine's entityMatrix reads), in the instance's ymap, no LOD parent.
- Whole map (data/scratch/claude-interiors/chw_new, 209 s): entities 725,837 -> 761,985 (36,148 room entities),
  archetypes 119,741 -> 126,348, archetype bounds 4,960 -> 6,479, polys 61,345,595 -> 61,370,535; failures +33
  `mlo_room_entity_no_archetype` (des_* rayfire props of v_finalebank, v_31_tun_swap, v_jewel2, as the 17 existing
  `entity_no_archetype`).
- Downtown unchanged outside interiors: 20,000 random rays (half vertical, half 40 m random) in -1100..700 x
  -1500..100 on the old and new cache: 19,998 identical answers; the 2 different ones hit new room entities in
  underground tunnels (v_serv_tu_stay_ at -8.2,-630.1,17.1 and prop_scafold_01a in v_31_tun_05 at 155.7,-587.1,19.0).
- Placement against GTA (ip2-20261006-162724, plugin on the new cache): metro_topen_step's prop_generator_01a: GTA's
  probe down at 359.57,-583.75 hits object 0xE73BD4BB at z 17.3681, the host at 17.368; v_31_tun_05's scaffold: GTA
  and host both hit 155.72,-587.13 at 18.99 (normal -0.012,1.000,0) and the floor at 16.83. v_serv_tu_stay_ (in
  v_31_tun_swap, map group v_tunnel_hole_swap, active in ipl_active.txt): GTA hits its static floor at 14.71 and not
  the prop, the host the prop at 17.58: GTA had the interior not populated (Trevor at -8.0,-627.9,16.3, interior 0).
  GTA instances an interior's entities only while the interior is active; the host has them always, as it has the
  interior .ybns.
- Deployed: data/engine/cache_host_world is the new import (the previous one in data/scratch/claude-interiors/chw_old
  until this lands).

## 2. Wall run "no layer-0 instance pushed a pose (f5b6c18d flags 00180200 updates 1)"

- Graph::Insert (0x28cff60) clocks a new instance once, without a command buffer: `updates` becomes 1 and kPushed
  stays clear. claude-freeplay's skip tested `updates == 0`, which a requested instance never has, so the fatal stayed.
- The fatal frame: every layer-0 instance was requested after the frame's advance (Wall_Run_Intro_R from the wall run
  entry; Insert's UpdateBlends drops instances an earlier request of the same frame blended out in 0 s), so none of
  them pushed a pose. MSM2 composed that frame at the advance, from instances that are gone.
- Fix (swing_anim_graph.cpp): frameStart records layer 0's instance handles at the advance; layer() returns nothing
  (the playing clips stay) when no instance on layer 0 was in that advance, and still throws when advanced instances
  pushed no pose. current() (AnimDriver::stack) picks only among the advanced instances: it showed a 0 s blend's
  unclocked instance alone (web_wings_perch 336, task 4).
- Checks: GTA world fuzz seeds 9000-9027 (gta5b ci1-20261006-163148, freeplay_fuzz.py gta --world, play 1; the seeds
  of wbfuzz1 that had 2 of these fatals): no layer-0 fatal, no "no snapshot for jump type". The run is weaker evidence
  than its count: 19 of its 25 findings are claude-wam's new targeting throws ("wamtarget: not ported: targeting kind 6
  (0xfaded0 / 0xfb56d0)", "filter flag 0x80 (BotStateKnockUpCommunicator)") and one "melee: TM +0x168 requested
  HeroStateMeleeSynced", which hand scripts back early. The other 3: below-all at Mount Zonah twice (-446.9,-343.2 and
  -447.0,-346.0: respawn walk-outs, section 1) and 120.2,-750.1,237.8 inside the FIB tower (under v_fib01's floor at
  241.15, the roof 261.85 above, nothing within 10 m sideways: the hero went into the tower shell; v_fib01-04 are in
  the cache).

## 3. Jump type 0x20 (roll, then A)

- HeroStateRoll's Jump (TM vf+0xe0 TransitionJump, kind 0) on the ground: DodgeType 0x1087060 gives 0x20, a
  HeroStateJumpDodge (driver vtable 0x5456460). No recording had it (scan_types.py over testset, airtuning and dev: 0
  calls).
- Recorded dev/claude-interiors-rolljump-1 (Peter, peter_street, five rolls with A during them; state-machine.spec,
  dodge.spec, air_dodge.spec): one JumpDodge 0x20 entry, 171 vf20 calls (1 distinct), 42 0xf3c540 calls (1 distinct),
  46 processor images. JumpDodge never calls vf21 0x12e9a80 (its vf22 is 0x12e2960): the slot holds 0x22's, as the
  0x21 kind does. Against kind 0x22 (same state class): vf20 config 14 of 112 bytes differ (HeroDodgeConfig's
  DodgeJumpFromGround vs FromPerch), driver 312 of 960, data 40 of 176.
- TSAIR020 (data/gta/tuning/high_swings.tsair20) = tsair19 + kind 0x20 (scratch splice20.py); airtuning.py KINDS and
  format, air.h kJumpDodgeGround / jumpDodgeGround, air.cpp loader and kind(), ported.cpp path, tests.
  air_host / airdive_host on the test set PASS; air_host on the new take 412 checks, 0 mismatches.
- Other reachable types without a snapshot: the roll's AnimMotion fall (FallRequest +0x58 = 0x2a, landingFall) made the
  Fall look up kind(0x2a). 0xf3c0d0 and 0xf3c610 (data/re/decomp) take their default case for 0x2a, as for 0xb, 0x3e,
  0 and 3; the recorded default-case kinds (0, 3, 0xb) have identical vf20/vf21/0xf3c540 configs. cfgKind() now
  treats +0x358 = 0x2a as the Fall's own (FALL_OWN_CONFIG in airtuning.py too). A take rolling off a roof
  (dev/claude-interiors-rolloff-1, peter_tower) left the roof before a roll; deleted.
- Types recorded by MSM2 that no host path requests: 0x1a (vtable 0x5457d18), 0x34, 0x35, 7 with vtable 0x546db90,
  Fall type 0xc (the dive fall's config is taken by type only through JumpConfigF10).

## 4. web_wings_perch root step at 336-337

| session | commit | kick clips at 330 | root step 336 / 337 / 338 |
|---|---|---|---|
| hb2b-20261006-050013 | 05:00 | kick_lh_spin_x5000_l5000 + l2500 | 8.6 / 44.2 / 47.8 |
| hb3-20261006-122828 | 12:28 | kick_lh_spin_x5000_l2500 + x10000_l2500 | 9.7 / 58.3 / 32.3 |
| hb3m-20261006-132714 | b2cc285c1 | as hb3 | 10.0 / 60.3 / 30.1 |
| hb3n-20261006-150116 | b2cc285c1 (new ledge data) | as hb2b | 8.6 / 74.2 / 18.7 |

- hb3n has the same requests and blend weights as hb2b on every row 330-340; the ~92 deg turn over rows 337-338 is
  the same, GTA split it 74 / 19 instead of 44 / 48 (GTA's frame timing). hb3 / hb3m drew the other kick variant.
  No code change made 74.
- Row 336 itself is not MSM2's: Wall_Run_Out_2m was requested after the advance with a 0 s blend (weight 1), the
  layer had more than 3 clips, AnimDriver::stack used current(), which picked that unclocked instance and showed it
  alone (weights 0|1|0 at 336, then back to the kick blend at 337). MSM2 shows the advance's composition at 336.
  Fixed with task 2's current().
- Re-render (ci1-20261006-163148, plugin with the fix): this run drew the l2500 kick (as hb3 / hb3m); rows 333-340 as
  hb3 / hb3m, root step 10.0 / 60.9 / 31.2 at 336 / 337 / 338. Wall_Run_Out_2m is requested by the ported
  AnimToWallRun (TransitionAnimToWallRun 0x112b2b0, clip setup 0x142b630) with class blend word 0.1 s; the ~90 deg
  root turn over two rows is that clip's entry, in every run; how GTA splits it between the two rows moves with frame
  timing.

## User feedback part 12: peter_fall_landing_perch (C1 corner, C2 crawl into the louvres)

- tse_game on the GTA run's pad (scratch eng.py) ran the same corner at 127.1,-725.3 differently on every run.
- Cause: HostWallRun::probeFrame did not bind its frame; the probe's lane fan calls Lane (port/wallrun/steer.cpp)
  through Impl, whose LaneCamera() read f->camera from the last bind's frame, a caller temporary already gone.
  Fan B (the lane fan TransitionWallRunInnerCorner needs) looked a random way: one run took the inner corner at 241,
  others did not (LANE v -0.94,-0.06,-0.34 in one run, -0.10,0.99,-0.04 in another for the same normal and stick).
- Without the corner: the wall run kept steering into the inside corner (wall B dt1_05_0 box faces normal
  0.342,0.94 and wall A -0.94,0.342), xy fixed, only z rising (GTA hb3n 290-320: X 0.86 sideways run with no sideways
  motion: the "climbing weirdly"); then the crawl along wall A into the louvre panel, which is a 2.2 cm thick box
  (25219146, z 46.1-52.8): GTA ped origin 0.02 m from its face at 696.
- Fix: probeFrame binds its frame first. tse_game: two runs identical (frames.csv byte-identical), inner corner onto A
  at 241 (sharp, 0x4321ca74), back onto B at 277, runs up B to z 96, jumps off, lands, runs, hands back; no crawl at the
  panel.
- GTA re-render (ci1-20261006-163148, gta5b): the same path as tse_game: wall_run_corner_int_toup at 244,
  wall_run_corner_int_tohoriz at 284, up the face to 380, wall jump off the top at 381, land on the plaza at ~543,
  hand-back, GTA runs on. Checks: anim_dropped [], landing_falls [], camera_over_msm2 0, root_step_max 25.4 at 223
  (diagnostic: Peter swings from 224). Frames looked at: 244 (corner turn up the side face), 284 (running sideways on
  the recess face), 324 (straight up the main face), 394 (jump off the top), 543 (landing on the plaza), 691 (GTA
  running). Copied to the Mac ~/Desktop/trevorswing-videos/handback-3/peter_fall_landing_perch.mp4 + .txt.
- C2 (the crawl into the 2.2 cm panel) needs the stuck corner to happen; with the fix neither tse_game nor GTA reaches
  the panel, so the crawl's contact with a 2 cm box was not reproduced.

## Open

- wallrun_host fails 2 checks on main and this branch (frame 0 "Idle falls", "the fall's velocity is twice the wall
  normal"); not touched.
- freeplay_fuzz offline on main: throws "web ropes: a rope's collision query before assets()" and "wamtarget: not
  ported: targeting kind 6"; a tse_game abort leaves a short frames.csv row that stops the fuzz script (ValueError).
