# claude-fixes

Owner: claude-fixes (Claude), worktree data/worktrees/claude-fixes, scratch data/scratch/claude-fixes.
Tasks (2026-10-06, from claude-qa's fuzz): (1) classes the hosted states can request that are not baked, with a boot
check; (2) "ground: an air dodge from a ground state"; (3) the below-all fatals at 13019, 11036, 11042; (4) camera-turn
limits of 0 deg for Roll, AirDodge, JumpDodge, DodgeToWall, BeamIdleChargeJump; (5) the GTA fuzz again.

## Handoff

- Merged: bake_classes config + event classes (6e9e14878), ground air dodge (308bece6d), checkBaked's data classes
  (db423b331), limits takes (f146365f4, c7a14ddfe), BelowAll hand-back (2e1664e8d). Bake from main 6e9e14878 installed
  19:58. msm2_limits.json regenerated and installed 20:20.
- Nothing of claude-fixes is running; no game, lock or unit is held. Open items: section 5's findings and the wall
  pass-through in section 3.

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
  Both follow the ported code; whether MSM2 itself would pass through needs an MSM2 take at such a wall. Not changed.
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
