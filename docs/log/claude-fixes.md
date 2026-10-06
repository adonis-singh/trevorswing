# claude-fixes

Owner: claude-fixes (Claude), worktree data/worktrees/claude-fixes, scratch data/scratch/claude-fixes.
Tasks (2026-10-06, from claude-qa's fuzz): (1) classes the hosted states can request that are not baked, with a boot
check; (2) "ground: an air dodge from a ground state"; (3) the below-all fatals at 13019, 11036, 11042; (4) camera-turn
limits of 0 deg for Roll, AirDodge, JumpDodge, DodgeToWall, BeamIdleChargeJump; (5) the GTA fuzz again.
Round 2 (2026-10-06 evening, section 6): the wall pass-through against MSM2 takes, 14031 map::at, 14037's roll branch,
14033 stuck, 11010 below all, and the GTA fuzz again.

## Handoff

- Merged (round 1): bake_classes config + event classes (6e9e14878), ground air dodge (308bece6d), checkBaked's data
  classes (db423b331), limits takes (f146365f4, c7a14ddfe), BelowAll hand-back (2e1664e8d). Bake from main 6e9e14878
  installed 19:58. msm2_limits.json regenerated and installed 20:20.
- Merged (round 2, main 9ad3f4073): fuzzer keeps finding runs + --start (82e102353), web rope freed-query fix for
  14031's map::at (471ed43e9), the roll's web zip with a type for 14037 (2a8f7ca70), convex start-inside casts at
  minus the depth (4f849afec), the wall crawl's HeroMoverManager lifts and the state-change lift reset (432727026).
- Nothing of claude-fixes is running; no game, lock or unit is held. The lsmap install in ~/Games/MSM2-lsmap is back
  as it was (byte-identical toc and d/mods/lsmap). Open: tse_game water states; the offline stucks are input, not loops.

## 1. Classes the hosted states request that were not baked

- 634155ef Crawl_ToJump_Land comes from data: JumpDodge's land request (port/state/jump_dodge.cpp JumpDodgeVf28) puts
  the current clip's HeroParkourTransitionEvent +0x154 into the request (+0x64); JumpDodgeLandProcAnim requests it.
  Crawl_ToJump's clip 69172c76 names Crawl_ToJump_Land there. bake_classes.py's lists had no source for classes that
  clip events name.
- Static enumeration (data/scratch/claude-fixes/closure.py, cfgnames.py, lists.py): the class sources the hosted states
  read are code constants (bake: SOURCES), tuning snapshot words (TUNING), the swing anim list (CLASSES), the config
  assets the port loads (HeroDodgeConfig: 8 jump, 3 air, 8 ground entries; hero_trickconfig_peter; the unique hero and
  character list configs name no class) and the TSAG clip events' fields. Class record words and swinganims.tsal name
  no unbaked class.
- Unbaked and reachable, 12: from clip events (transitively from the baked classes): Crawl_ToJump_Land,
  Sprint_Vault_Handspring_Land (HeroParkourTransitionEvent), Water_Slide_Jump_ReSwing_Intro / _Kick (HeroReswingEvent);
  from HeroDodgeConfig: Dodge_FromWall (DodgeJumpFromWall's JumpAnimName), Dodge_Over, Dodge_Over_Land, JumpOffTarget,
  Dodge_Counter_Strafe, Dodge_Counter_Away, Air_Dodge_Counter_Strafe, Air_Dodge_Counter_Away. 12 more were unbaked only
  because the 17:09 bake predates their code constants (React_*, Air_React_Knockback_Traversal, Airborne,
  WebSling_Strike*, WebYank_*); every one has its clips exported.
- anim/bake_classes.py: CONFIGURED (hand list) replaced by config_classes() (the HeroDodgeConfig entries LoadDodgeConfig
  reads, the trick config's strings) and event_classes() (closure over TSAG clip events in the clips a listed class's
  root reaches, every group variant). tsag_groups became tsag_read (classes, groups, events).
- Boot check: GraphSwingAnim::dataClasses() computes the same set from the loaded HeroDodgeConfig, swing anim list,
  trick config and the graph data; checkBaked() first throws on any playable one without a baked clip (playable as the
  bake's: nodes, and every reached clip node has a clip lookup key). On the 17:09 bake it threw listing the 12; on the
  new bake: `checkBaked: 956 classes, 1622 resolvable clip pick sets, each baked` (cliptags_host).
- Bake: from main 6e9e14878 (data/scratch/claude-fixes/bake.sh: a detached worktree of main, under data/locks/bake),
  every variant: 956 classes in 5 dictionaries, class0 95.3 MB, class1 81.0, class2 53.7, class3 113.5 (108.3 MiB, the
  largest, under 128 MiB), class4 37.3. Installed 19:58 (install.sh): dictionaries, peter_clips.tsv, clips.tsc.

## 2. "ground: an air dodge from a ground state"

- MSM2: a ground state keeps running while mover contact is above -0.07 s (Run's fall transition), so for a few frames
  after Run leaves an edge contactTime is <= 0. B then goes through TM +0xc8 TransitionRoll 0x11048d0: DodgeType
  0x1087060 gives 0x24 without contact and TransitionRoll takes TransitionJump: HeroStateAirDodge from Run.
- GroundHostImpl::roll threw on that request; it now stores it (dodgeReq_) and returns true, and groundLeft's
  dodgeEnter enters the AirDodge after the ground state's OnExit, as the air states do.
- Reproduced offline (tse_game, cache_host_world): Run off the Maze Bank roof edge (-75,-819,326.2 h0, stick forward
  from frame 40, Run -> Fall at 176), B on frame 171: main (6e9e14878) aborts `ground: an air dodge from a ground
  state`; with the fix Run -> air_dodge at 175 -> fall 210 -> landing. B on 172-175 lands in Fall first, then AirDodge.
  The GTA fuzz seed 13031 does not reproduce offline (other peds and frame timing). dodge_host, ground_host pass.

## 3. The below-all fatals

Live probe: gta5, session holes-20261006-200724 (data/scratch/claude-fixes/holes_probe.py): per spot a 13 x 13 grid of
vertical rays (1 m apart, from z+5 to z-60) with GTA's LOS probe (flags -1) and the plugin's hostray, the path
segments, then Trevor put at the fatal point in GTA control (settings control=off) and his position every 0.25 s.

| spot | under the fatal point | grid differences | walls on the path | GTA's ped at the point |
|---|---|---|---|---|
| 13019 metro 335.4,-592.9,26.9 | nothing in both | 12 cells: v_serv_tu_stay2_ stairs (host, an MLO room entity GTA instances only while the interior is active) above the metro floor at y -591.9 / -590.9; the floor (16.76) the same | - | falls into the shaft, catches the floor edge 0.95 m north, stands on the metro floor at 335.0,-591.8,17.76 after 2.5 s |
| 11036 Paleto -152.6,6402.1,33.6 | nothing in both | 2 cells: GTA has a sloped surface at 31.85 at -150.6,6402-6403 (entity 580873) the host lacks | cs1_04_0 box at -152.108,6402.108, identical | falls through the world (z -41.8 at 3.8 s) |
| 11042 West Vinewood -455.4,287.6,80 | nothing in both | 60 cells: the host has v_comedy's floor (77.52, the comedy club MLO) south of the point, GTA does not instance it there | ss1_12_0 box face at -458.718,285.968, identical | falls through the world (z 4.7 at 3.8 s) |

- No importer gap under any fatal point: GTA has nothing there either. The host has more than GTA (interior entities
  and an interior GTA had not instanced); GTA has one sloped surface at Paleto the host lacks (not on the hero's path).
- How the hero got there (tse_game with a temporary mover log, data/scratch/claude-fixes/mv42.log, mv36.log): in both
  he went through a solid box wall because his capsule started inside it, and a capsule cast that starts more than 1 mm
  inside a primitive does not hit it (engine castPrim, MSM2's 0x2c00830 as measured on the test set).
  - 11042: Run toward the wall moved the capsule offset 0.15 m back (Run's LiftFeet); Run's exit (MoverManagerExit)
    snaps it to 0; PivotDismount sets mover +0x154 bit 0, which skips the body's Morph (the only overlap push-out),
    while vf13 still saves the history; the capsule is now 1.3 cm inside the 1.34 m thick ss1_12_0 box, and the pivot's
    jump into it passes through and falls into the building shell.
  - 11036: during the crawl's corner class 0x479D08A5 the standing capsule is half inside the crawled cs1_04_0 box
    (as MSM2 leaves it, collision.cpp's note); the jump off the crawl curves back toward the wall and passes into the
    Paleto Bank apartment shell (no floor in either world).
  Both follow the ported code; whether MSM2 itself would pass through needs an MSM2 take at such a wall. Not changed
  here; section 6 has the takes: MSM2's casts report a start inside a box, and the crawl exits lift the capsule off
  the face. Fixed there.
- Handling: what GTA's ped does there is fall (and land where GTA's physics puts it). Ported::belowAllCheck now throws
  BelowAll (traversal.h) instead of a fatal; Host::belowAll hands the ped to GTA with its velocity (exit "below_all"),
  starts a fresh traversal and holds MSM2 mode off while GTA's ped is airborne. tse_game (no GTA ped) stops with
  `hosted <state> below all geometry at x y z (GTA): the plugin hands the ped to GTA, the standalone has no GTA ped`.
  freeplay_fuzz gta reports each such hand-back as kind below_all (fuzz csv last_exit). 11042 offline: that message.

## 4. Camera-turn limits

- harness/limits/*.json (record_limits reads harness/testset and harness/limits) with pads harness/pads/dodges/*_turn.pad:
  the dodge references' pads with the right stick full right through the state. Takes (msm2b, frame + state + limits
  specs): limits/peter_roll_turn (Roll 355-421), peter_air_dodge_turn (JumpDodge 105, AirDodge 133-168,
  TraversalDodge 298), peter_wall_dodge_turn (WallGrasp, JumpDodge 269-361; the B went into the dodge grasp, not
  DodgeToWall), peter_ground_wall_dodge_turn (DodgeToWall 350-418), peter_beam_charge_turn (BeamIdleChargeJump 160-251).
- data/gta/msm2_limits.json regenerated over 112 references (msm2limits main + lint; before:
  data/scratch/claude-fixes/msm2_limits.before.json). Camera view limits: Roll 0 -> 4.03 deg, AirDodge 0 -> 3.97,
  JumpDodge 0 -> 4.15, DodgeToWall 0.34 -> 4.09, BeamIdleChargeJump 0 -> 4.28; offsets AirDodge 0.26 -> 0.37 m,
  JumpDodge 0.28 -> 0.94, BeamIdleChargeJump 0.003 -> 0.31. Lint: AirDodge dist 4.89 -> 5.11 m, DodgeToWall ground_v
  7.25 -> 7.74, JumpDodge grow 1.40 -> 1.49, BeamIdleChargeJump dist 4.35 -> 4.43. Other states only cut_p99 moved
  (percentiles over more frames). Swing facing unchanged.
- Lint rerun (data/scratch/claude-fixes/lint.sh, rerun2.py: the 20 configs' latest renders with the old and the new limits): peter_roll_perch (sbs-dodgeweb-20261006-133404) passes again (camera_over 27 -> 0); peter_wall_dodge_perch camera_over 91 -> 0 (still fails on its other checks, as before); peter_air_dodge_perch camera_lag 1 -> 0. No other change.

## 5. Fuzz after the fixes

- GTA (gta5, main 2e1664e8d + the fuzzer fix f93460dfb, session fixfuzz-20261006-202753, play 1, 1800 rows, seeds
  14000-14041, 3 scripts on each of the 14 WORLD_STARTS; data/scratch/claude-fixes/gfuzz): 4 findings in 42 scripts.
  No "no baked clip", no "air dodge from a ground state", no wamtarget throw.
  - 14024 air_paleto frame 994 below_all: hosted jump at -183.6,6331.2,33.6, GTA took the ped (the new hand-back).
  - 14031 alamo_shore frame 1101 fatal_handback in air_dodge: `map::at` (a std::map / unordered_map lookup of a key it
    lacks; the pad mashes LB, X, A+B, RB+Y with both triggers during the AirDodge). Not reproduced offline (tse_game on
    the same pad: Run, jump, air_dodge 1024-1059, no throw). Not traced: the fuzzer deletes the run's csv.
  - 14037 air_alamo frame 813 fatal_handback in roll: `HostGround: roll: TM +0x3e0 with +0x04` (ground.cpp:1334, an
    unhosted HeroStateRoll branch; B, B with the stick back-left).
  - 14033 loop_267 frame 703 stuck: 21.1 s within 6 m over air_dodge / dodge_to_wall / fall / idle / jump / melee /
    run / swing_jump / wall_crawl / wall_run / zip (a button mash at the loop_267 roof).
- Offline (tse_game of this branch, --world, 2400 rows, seeds 11000-11063 as claude-qa's offline2): 25 findings in 64.
  Water 19 (tse_game has no water states), stuck 1 (11015 air_hills_west, as before), below all 5, now stopped by
  BelowAll's message: 11036 and 11042 (section 3) and three more, each with nothing under the point and a box of the
  host's world above it: 11000 hills_rockface -484.5,306.2,83.3 (under ss1_12_0's BUSHES box, bottom 83.52: inside the
  hedge box), 11040 loop_267 293.2,-700.3,37.4 (under dt1_06_0's roof box at 86.87: inside the Pillbox hospital shell),
  11010 air_ls_river 875.1,-470.3,45.7 (under prop_bush_med_03, nothing down to -100). No wamtarget, no class or ground
  dodge throw (offline2 on 6a4eca492 had 26 wamtarget throws).

## 6. Second round (2026-10-06 21:00-23:30): wall pass-through, map::at, roll web zip, stuck, 11010

### Fuzzer keeps every finding's run (82e102353)

- freeplay_fuzz.py: a script with a finding keeps its run in `<out>/runs/<seed>_<start>` (gta: the plugin's
  fuzz_<seed>*.csv logs and ctl.txt, the script's slice of the ctl output; offline: tse_game's output and stderr.txt);
  findings.json names it ("run"). Scripts without a finding are deleted as before. `--start NAME` runs every script
  from one start, so `--seed S --count 1 --start NAME` reruns one finding's pad.
- Reruns of 14031 / 14037 / 14033 in a fresh GTA boot (gta5b, session repro1-20261006-210348, main 6b2b701b6): none
  reproduced (the originals were the 32nd-38th scripts of a session; peds and frame timing differ).

### 14031 map::at in air_dodge: a web rope reads a freed cone query (471ed43e9)

- Found by reading, then reproduced: msm2host/webropes.cpp kept the end cone's query results in a std::map for two
  updates and answered `Ready` true for any handle. A rope whose auto release runs out skips that update (UpdateBase's
  `continue` after Release), so the cone's sweep or its four leg rays issued the update before are read two updates
  after their issue: `queries.at` throws `map::at`. The dodge ropes (kind 7, AutoReleaseTime 0.3 s) hit this when the
  release lands on the update after the cone's leg rays (splat state 4).
- MSM2 (disassembly): Live 0x2beead0 is false for a handle of generation 0 or slot 0xffff and for a slot the frame
  recycle 0x2bf4010 freed; Coll_GetResult 0x2beea10 -> 0x2bf3110 always writes 0xffff to the handle and returns the
  result only when the slot's generation matches and it has hits (+0x3a > 0), else null.
- Fix: Ready = the result still exists; Result returns 0 for a freed result or one without hits and sets the handle to
  0xffff; host handles start at 0x10000 (never 0 or 0xffff).
- Test: webdraw_host releases a dodge rope on each of its first 10 updates. The old webropes.cpp aborts with
  `std::out_of_range: map::at` (the fuzz message) on update 3 (splat states 1 4 4 5: state 4 held over the skipped
  update); the new one passes. webropes_host, dodge_host, kick_host pass.

### 14037 roll: TM +0x3e0 with +0x04 hosted (2a8f7ca70)

- HeroStateRoll's air exit (0x119fb80 on a roll that left the ground) calls TM +0x3e0 TransitionWebZip(0x20, request
  +0x04, 0). The type (r8d) only picks the zip press window, and with flags bit 5 the window is 0.2 s whatever the
  type (webzip.md, ZipPressWindow). GroundHost::webZip now takes the type and passes it to the zip request; the roll's
  `unhosted` throw is gone. ground_host, melee_land_host pass.

### Wall pass-through (11042, 11036, 11000, 11040): what MSM2 does

MSM2 takes in lsmap's hard-linked copy of the install (~/Games/MSM2-lsmap; the shipped install is never written): a
scratch script (data/scratch/claude-fixes/wall/boxes.py, lsmap's collision/zone/install modules, lsmap/ untouched)
adds hknpBoxShape walls (surface flags 0x6BF, as GTA's map polygons) to tile_m24's collision around the peter_street
save's spawn (Peter on a fence pole at 216.80, 7.48, -23.89). Hooks (wall/wallpass.spec, msm2b): the hero's mover
every frame, the body processor's vf10 / vf11 / vf13, its slide's picked hits (vf15), the capsule casts of vf16 and
the morph (0x2c007d0 / 0x2c00830), the morph's overlaps 0x2c006c0, the crawl casts. Reader wall/ana.py. The lsmap
install was backed up and put back byte for byte afterwards. Takes (data/recordings/dev/claude-fixes-wall-*):

| take | boxes | what MSM2 did |
|---|---|---|
| gap5-jump | one 1.34 m box, face 5 cm off the capsule | jump slid along the face; hits 1 cm off the face (the box keeps the template's ~1 cm convex radius), the capsule held 0-0.3 cm off its surface |
| in13-jump | 1.34 m box 1.3 cm into the capsule (11042's depth and ss1_12_0's thickness) | the hero was already 2.6 cm out of it at the script's first frame (0.3 cm off the rounded surface: the skin) |
| in10-jump | 1.34 m box 10 cm in | 11.3 cm out at the first frame, same skin gap; the perch pulled him back in each frame, every cast hit at a positive fraction |
| thin10-jump | four 0.3 m boxes 10 cm into the capsule from all sides | the load pushed him 11.3 cm out of two of them and 22 cm into the other two; then every body cast reports one of them at fraction **-0.223** (= minus the depth), normal out of the box, position on its surface, for moves along x, z or up; he could not move sideways at all through the jump and fall |
| crawl-crawl2 | four 1.34 m walls 2.4 m off, 30 m tall | jump, fall, crawl on a box wall, WallCrawlToJump: the capsule offset (mover +0x4c) is (-0.5, -1, 0) world (half the wall normal, 1 m down), the standing capsule 0.5 m off the face; it decays at 5.59 m/s through the jump. Steered back into the wall: stopped 1.1 cm off it, fell to the ground |
| crawl-corner | same ring | ran into a corner and held there in Run, jumped in the corner (up 1.9 m and down), ran into the other corner, jumped into a crawl. No pass-through |

What MSM2 does differently from the host:
1. hknp's shape cast reports a start inside a box: a hit at fraction = minus the penetration depth (metres), every
   cast, any move direction. vf11 takes a fraction below 1e-4 as 0 and pushes the capsule out of the hit position by
   the skin (or, held from two sides, does not move it). The host's castPrim gave no hit for any start more than 1 mm
   inside a primitive, so a capsule that started a move inside a GTA box went through it.
2. The wall crawl's exit states hand the hero mover HeroMoverManager offsets (0x350d190 capsule, 0x350d2f0 probe,
   0x350d030 lift4, world, snapped): ExitVelocity 0x13dad90 is that offset, not a velocity. The host stored it as a
   jump velocity it never used, so its standing capsule began the jump on the crawled face (11036). The other crawl
   states' feet / speed calls and Shared LeaveCrawl's +0xf38 were STAND-INs too, and HTM 0x11396f0's lift reset on
   every state change was not run.
GTA's collision is not thinner or one-sided than MSM2's in these spots: ss1_12_0 and cs1_04_0 are solid boxes in both
games (claude-fixes section 3 probes).

Fixes:
- 4f849afec engine collision castPrim: a start more than 1 mm inside a box, sphere, capsule or cylinder hits at t =
  minus the depth (dist > 0: rr - dist, normal from the primitive's closest point; core inside: the separating
  direction of least shift: box faces, cylinder axis both ways and radial, sphere / capsule radial); `t <= tMax`
  keeps the nearest-hits bound. Triangles keep the old rule: MSM2's mesh walls do not report the standing capsule
  whose axis lies in the crawled face (testset zip_wall 9384, perch-issue 10-02). Coll records carry the negative
  fraction (dist = t |move|). The test box worlds (tests/common/box_queries.h) cast like CollisionWorld
  (castConvexPrim); world_queries_host's nearest check takes negative t.
- 432727026 wall crawl: HeroVelocity / HeroSpeed (ToJump, ToFall), EnterState HeroMove / HeroTimeScale, Shared
  HmmFeet / HmmF38, ToWallRun Feet / HmmSpeed, FromWallRun HeroMove / HmmCapsuleLift, Perch HmmFeet / HmmSpeed,
  Grasp Feet / FeetReach (+0xd98) set HostMover's lift channels as MSM2's setters do; HostMover::stateChangeReset (HTM
  0x11396f0 -> 0x10bae50 -> 0x350cfe0 -> vf14 0x350ada0, disassembled: every channel toward 0 at +0xf38, 1 when
  negative, the rate kept when the target is already 0) runs in Ported::stateChange. WallCrawlHost::jump lost its
  unused velocity. wallcrawl_host checks the capsule held off the face at ToJump's jump: (0, -1, -0.5) on its -z face,
  MSM2's (-0.5, -1, 0) on an east wall.
- Before the crawl lifts, the box worlds showed what the collision rule alone does: crawl_perch_host's perch jump on a
  box face fell 4.8 m in one frame (PushAlong down the capsule axis, the axis on the face) and below all geometry.
  With the lifts it jumps 2+ m out and lands, as before.
- Checks (this branch's build): 37 host tests pass (wallcrawl, crawl_perch, groundexit, wallrun, wallprobe, ground,
  run, air, dodge, kick, zip, launch, perch, beam, mover_host, world_queries_host, collision_query, ...). camera_host
  ran past ctest's 280 s limit here (a test-set replay, not collision); not compared.
- Offline, tse_game of this branch on cache_host_world: 11042 / 11036 / 11000 / 11040 / 11010 (their pads and starts)
  no longer go below all geometry.

### 14033 stuck: input in a covered recess, no host loop

- The stuck point 246.3,-677.4,37.7 (GTA) is a 2.2 m pocket under dt1_06_0's canopy (ceiling 38.97, floor 36.74),
  bulletproof glass 0.44 m east and 1.2 m north/south, open to the west (tse_ray on cache_host_world). GTA's own ped
  put there stands on the same floor (37.74). The pad from frame 700: RT + stick into the walls for 118 and 147 frames,
  304 frames idle, charge jumps of 50 / 72 / 28 frames: under a 2.2 m ceiling against glass the jumps, wall runs and
  crawls stay within 6 m. Same pattern in the two offline "stuck" findings below (a 3.5 m recess under dt1_14_0 at
  342,-766, walls on three sides; a street-level wall at Paleto, with 4-5 s of idle each). No repeating state cycle
  under an idle pad; not changed.

### 11010 below all under a bush: a hole in GTA's own world

- The hero went into id2_21_a_tun1's tunnel by the LS river (swinging under its overhang at 864.7,-472.7, legit
  geometry), crawled and zipped inside, then swing-jumped north past the end of the tunnel's ramp box (y -470.5) under
  an opening in the terrain covered by prop_bush_med_03 and ferns. Probe (gta5b, session gfuzz2-20261006-220357,
  data/scratch/claude-fixes/holes2_probe.py): every downward ray agrees between GTA's LOS probe and the host (nothing
  down to -60 under the point; 14 of 203 rays differ, all upward rays hitting tree / bush undersides GTA's probe sees);
  GTA's own ped put at 875.1,-470.3,45.7 falls along the ramp and through the world (z -11.6 after 3.8 s). The
  below-all hand-back gives GTA the ped as it should. Not changed.

### Fuzz after these fixes

- GTA (gta5b, main 9ad3f4073 = this branch rebased, session gfuzz2-20261006-220841, play 1, 1800 rows, seeds
  15000-15041: 3 scripts on each of the 14 WORLD_STARTS; data/scratch/claude-fixes/gfuzz2): **0 findings in 42
  scripts**. No fatal hand-back, no below-all hand-back, no hang, no stuck. (Before, 14000-14041: 4 findings.)
- Offline (tse_game of this branch, --world, 2400 rows, 64 scripts; data/scratch/claude-fixes/ofuzz2 = seeds
  11000-11037 with claude-qa's offline2 starts, ofuzz2b = seeds 11038-11063 restarted from start 0 with 2 jobs to keep
  the load under 15): 22 findings. Water 20 (tse_game has no water states), stuck 2: 11012 loop_267 frame 866 (the
  recess under dt1_14_0 at 342,-766, section above) and 11037 air_paleto frame 1131 (street-level wall at Paleto,
  4.5 s idle). No below-all, no throw of any other kind. (Before, 11000-11063: 25 findings: water 19, stuck 1, below
  all 5.)
- What remains: the two offline stucks (input in recesses, not host loops) and tse_game's missing water states. The
  earlier GTA findings 14024 (air_paleto below all at -183.6,6331.2) and 14033 did not come back in 42 scripts; their
  seeds' runs were not kept by the old fuzzer and did not reproduce in a fresh boot.
