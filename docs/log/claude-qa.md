# claude-qa

Owner: claude-qa (Claude), worktree data/worktrees/claude-qa, scratch data/scratch/claude-qa.
Tasks (2026-10-06): (1) scaledledge_host's sync-bone mismatch, (2) feel-lint limits from current recordings, (3) the
wall-run corner web side-by-side, (4) the free-play fuzzer across the map; plus beam_host on the 14:59 ledge data.

## Handoff (2026-10-06 evening)

- Done and merged: scaledledge_host fix (clip bulk residency), beam_host, tse_game ropes, fuzz harness fixes, corner sbs
  config, limits references and regenerated data/gta/msm2_limits.json (shared data, installed directly).
- Open for others: wamtarget kind 6 / filter 0x80 (claude-wam); Crawl_ToJump_Land unbaked in jump_dodge_land and
  "an air dodge from a ground state" (ground); below-all holes (claude-interiors); tse_game water states; the three
  swing classes only testset.1002 had. No game, lock or service of claude-qa is left running.

## 1. scaledledge_host: the sync-bone sample reads the clip's resident frames (real cause, fixed)

- The 2 + 2 failing samples (testset hitches 6495 Ledge_Wall_Attach_Fwd1m_Up2m 0x8cc14d2c at 0.2006 s, 0.19 m;
  fall_rt100 4442, swing_jump_chain 4872, web_zip 5148 Wall_Mount_Jump_Up_Low_Intro 0x8753d1dc at 0.1667 s, 0.02 m)
  are the only samples of clips that have a bulk part. The other 7 (Air_To_Mount_Up2m, Ledge_Wall_Attach_Fwd1m_Up3m,
  Ledge_Overhang_Attach_Fwd1m) have none.
- Exe oracle (scratch sync_probe.cpp, Spider-Man2.exe mapped: AnimClip_Init 0x28b6a50, clip command 0x291fea0,
  AnimOps_Run 0x2921c50): with the bulk part the exe gives exactly the port's pose (2.1406 0.6992; 1.1074 0.5537);
  with bulk null it gives exactly MSM2's recorded pose (2.1231 0.7109; 1.2795 0.6274). The animset modifier makes no
  difference. 0x28b8c60 samples the bulk frames (header frames at header fps) while record +0xb0 holds the bulk
  part, else the resident frames (+0xc6 at +0xc8, e.g. 99 instead of 295 frames).
- New hooks in scaled_ledge.spec (in the test set union from tonight): sal_proc_sample dumps the instance and blob;
  sal_proc_clipcmd (0x291fea0 within the sample) dumps the clip record; clip_init dumps every AnimClip_Init.
  dev/scaledledge_bulk_swing_jump_chain (7536 frames): 6022 AnimClip_Init calls, none with a bulk part; both samples'
  records have +0xb0 null.
- How MSM2 streams the bulk part: dev/claude-qa-emitclip (peter_swing_jump_chain pad, specs frame + state +
  data/scratch/claude-qa/emitclip.spec: the hero emission's clip commands with their records): 204 clip records
  played, 157 with a bulk part, 133 of those had +0xb0 set while playing, 20 never. +0xb0 is set by something other
  than AnimClip_Init. Over 380 plays of clips that do get it: the first played frame is often without it (43 of 137
  first plays in the take, 25-26 of ~75 plays after gaps over 300 frames), the following frames have it, and it mostly
  stays across gaps (48 of 74 plays after 1200+ frames start with it). So it is a streaming cache: brought in when the
  clip plays, kept, sometimes evicted. Not reproducible from game state.
- Fix (deterministic model of it): assets::AnimClip takes Frames::kBulk / kResident; animgraph::Clips::Get(key, bulk)
  holds both records for a clip with a bulk part; Graph::Emit and Graph::InstancePose take `attached` (clips whose
  bulk part is in; null: all) and Emit `played`. GraphSwingAnim records the clips its frame emissions play
  (played_); jointPosition (0x28da300: the scaled ledge, wall run ToLedge / TopMount / AnimTo and wall crawl samples)
  samples a clip the host has not played with its resident frames. Playback poses keep the bulk frames.
- scaledledge_host: bone 11 samples max 0 m (was 0.19 m); runs: sync bone at most 0.061 m from the ledge point (the
  OnEnter samples the resident frames of a clip not played yet, the processor's later samples and the playback the
  bulk ones once the clip plays; the check reads the OnEnter's). PASS.

## beam_host on the 14:59 ledge data (coordinator's request): the test, not the data

- Failure: `path 2720 move: BeamMove on a short path`. LS path 2720 of the new gta_ledgepaths.tslp is old path 2697,
  point for point (17.87 m roof edge, unchanged by claude-worldbugs' rule); 23 roof-edge paths were split elsewhere, so
  the indices moved and the test's every-5th sample now includes it. At t = 0.5 the hero stands on its 0.24 m corner
  segment (finder sides 0.124 / 0.124 m).
- BeamIdle (port/state/beam.cpp, 0x1204... stick branch) asks BeamMove with mode bit 1 when 0xf93d70 finds an aligned
  finder entry within 1.25 m ahead (BeamFinderAhead strict); mode bit 1 skips the 0.255 m side length. The host does
  what MSM2 does: the hero walks round the corner onto the next segment (finder sides then 2.92 / 0.63 m).
- Fix: the test exempts such paths from "short paths stay" (tests/host/beam_host.cpp). beam_host PASS (496 moves, 388
  short paths stay). Data kept; no generator change needed.

## tse_game: the traversal's ropes had no World (found by the fuzzer)

- Whole-map offline fuzz (tse_game of main 5f4544b6a): 3 of 4 scripts threw `web ropes: a rope's collision query
  before assets() gave the World` in air_dodge / traversal_dodge. Host::init calls `webs().assets(look, world)`;
  tse_game never did, so the kind-7 dodge rope's tracking ray (d89cb55e8) had no World. engine/src/game/game.cpp now
  loads the WebLook and gives it and the World to the traversal's ropes (and on selectHero). Seeds 11000-11003
  rerun: those throws gone.

## The swing jump "inside the FIB tower" (coordinator's request): the fuzz start is inside the tower

- claude-interiors' GTA fuzz (ci1-20261006-163148, seed 9013, start air_fib_facade 119.7,-726.1,236.0 h340): fatal
  hand-back `hosted swing_jump below all geometry at 120.2 -750.1 237.8 (GTA)` at pad frame 1245.
- tse_game on cache_host_world with the same pad and start (data/scratch/claude-qa/fib/run1): the hero lands at the
  start, wall-runs and crawls at 118,-728,239, jumps, zips and swing-jumps south to 113,-751 and 108,-757: all inside
  the tower. tse_ray: the start spot is between v_fib01's floor box (top 233.95, LAMINATE) and a v_fib01 slab (bottom
  236.55); above it the top floor (241.15) and the roof (261.85, dt1_05_0); the tower's north face (dt1_05_0 boxes,
  1.6 m thick) is at y -723.1 .. -729.9, north of the spot's path. At 120.2,-750.1 there is no floor down to 200 in the
  host world, and GTA's own probe found none either ("(GTA)"). No wall was crossed: the hero started in the shell
  (since claude-interiors' MLO import, v_fib01's rooms are there; the spot was never outside the facade).
- Every other fuzz start checked with an up / down ray: only air_fib_facade is enclosed (mazebank_plaza is under the
  Maze Bank canopy, outdoors). Fix: air_fib_facade = (122.0, -716.0, 240.0, 160.0), 7 m north of the face in open air
  (ground 46.1), facing it.

## wallrun_host "Idle falls" (coordinator's request): passes on main

- main b540271c2 (data/build-head/latest): wallrun_host PASS; claude-interiors' build (a5ce92f96): PASS; this branch:
  PASS. The 2 failures were main before e32223136 (claude-ropes: RT released in wall run Idle enters the crawl,
  hosted since 2f2591919; the test now checks the crawl and the fall with the crawl declined). claude-interiors'
  wall-run fixes (7ef93483d, the lane fan's dangling frame) do not change it.
- Playback keeps the bulk frames: an experiment with graph_test playing a clip's first emitted frame from its resident
  frames (bulk from the next frame on) made the entity joints worse (17736 / 18416 bit-exact against 18140 / 18416 on
  main; main and this branch give the same 276 failures, so animgraph's failure is not from this change). The OnEnter
  sample is where MSM2 reads a clip before it plays.

## 3. The wall-run corner web

- Only one MSM2 recording plays Wall_Run_Corner_ToWallRun_4m (0x8c9a5be7): testset swing_walls (Miles, midtown) at
  recording frame 5098 (script row 1259), wall run from 1230, its two HeroRopeAttachEvent webs born at 5106 / 5109
  (claude-ropes' births_testset). No Peter test-set or dev recording has it (scanned 17 test-set and 55 dev Peter
  recordings for anim_request of the class); 14 Peter pads from peter_tower (peter_zip_wings start, swing into the wall,
  stick sideways with and without RT, four camera turns; data/scratch/claude-qa/corner) wall-run up the facade and jump
  off its top or its side, none reaches a corner.
- What the move is (port/wallrun/animto.cpp TransitionAnimToWallRun 0x112b2b0): during a wall run the jump hunt finds
  the next wall more than 2.66 m out (a facade stepping toward the hero, ~4 m in swing_walls: x 238.3 -> 234.3 m) and
  the anim is 0x8c9a5be7 (else 0x8f3b38a1 to the ledge point).
- sbs config gta/harness/sbs/swing_walls_corner.json: hero miles (MSM2's side is Miles; same hero both sides), window
  rows 1230-1300, seed_wallrun. sbs_host's seed_wallrun took the recording's first wall run; it now takes the first one
  from the window start (msm2_wallrun(cfg), cache `_wallrun<row>.txt`; peter_wallrun_side starts its window at its
  first wall run, unchanged). sbs_spot.py does not fit a window 1230 rows into a recording (its path checks and spot
  are row-0 based; every candidate aborted below all geometry), so data/scratch/claude-qa/corner/search.py seeds the
  window's wall run directly on downtown facades in tse_game (facade points from the 1 m heightmap, the wall surface by
  tse_ray, the heading that turns MSM2's wall normal onto the facade's, the spot that maps the recorded wall point onto
  it) and keeps those where the host plays 0x8c9a5be7: 3 of 338 (facades at 88.4,-841.4 / -15.5,-613.3 / 625.0,-1038.0).
- Webs: on all three the host plays the corner clip and creates both of its webs, the clip's two HeroRopeAttachEvents
  (kind-7 ropes, 80 points each, frames.csv native_web_ropes 0 -> 1 -> 2): rows +10 and +13 after the class starts.
  MSM2 (Miles): +8 and +11. 3 rows apart on both sides; the host's two are 2 rows later after the class starts (tse_game
  on GTA's collision, not yet a GTA render). Nothing missing to fix.
- GTA check (gta5b, corner1-20261006-190519, render --diagnostic): Trevor (Miles' graph, as the config's hero) wall-runs
  on that facade, the host requests 0x8c9a5be7 at row 1233 (MSM2 1259: different building) and GTA draws both webs:
  sbs_swing_walls_corner_webs.csv kind-7 ropes slot 0 from row 1243 and slot 1 from 1246 (MSM2: 1267 / 1270; the
  same 10 / 13 rows after the class starts as tse_game). Contact sheet looked at: Miles wall-running and turning the
  corner with two webs at 1275; Trevor on the GTA facade, on the corner clip at 1240-1267 and again at 1299.
  sbs_diff FAILs (other building and timing; diagnostic only). Mac: ~/Desktop/trevorswing-videos/qa/wallrun_corner_*.

## 2. Feel-lint limits from current recordings

- harness/record_limits.py + harness/hook/specs/limits.spec (frame, state and the 7 hooks msm2limits reads): every
  test-set session at MSM2's normal frame rate into data/recordings/limits/<session> (35 takes, 54-60 fps), plus
  corners_turns_2..6 and peter_zip_wings_2..6 for the missing swing classes. msm2limits.references() adds every
  limits take: 107 references (34 test-set sessions of testset.1005-0709, 28 sbs dev references, 45 limits takes).
- Regenerated all of data/gta/msm2_limits.json (camera "states", "swing_facing", "lint") as the max over the 107
  (installed 19:20; before: data/scratch/claude-qa/msm2_limits.before.json; diff: data/scratch/claude-qa/limdiff3.txt).
  Camera states 62 -> 66, swing classes 52 -> 69, lint states 60 -> 66. Back: HeroStateBeamIdleChargeJump (limits/
  swing_dive), SprintMountToVault and VaultDismount (corners_turns, low_swings, peter_zip_wings, web_zip), and 5 of the
  8 dropped swing classes (web_swing_fastfall_loop_1lh, web_swing_jump_high, web_swing_kick_lh_inverted_b,
  web_swing_kick_lh_spin_c, webzip_jump_airpose_lh). Still dropped: web_reswing_fromhighjump_rh,
  web_swing_jump_mid_7_reswing_intro / _kick (only testset.1002-1507 had them; none in 12 corners_turns / peter_zip_wings
  takes).
- Lowered (old value from the deleted set -> MSM2's max now): WallRunTopMount offset 3.8 -> 0.29 m (limits/corners_turns
  844), view 7.16 -> 3.31 deg; BeamMove view 6.94 -> 0.52 deg; web_swing_2rh_pivot_180 59.7 -> 0.02 deg,
  web_swing_kick_lh_spin_c 48.5 -> 3.6, web_swing_intro_flop_lh 123 -> 73; view limits that are now 0 deg (no
  reference turns the camera in them): AirDodge, DodgeToWall, JumpDodge, Roll, BeamIdleChargeJump. 85 lower, 178 higher
  (most cut_p99 values); full list in limdiff3.txt.
- Lint rerun on the 20 configs' latest renders (data/scratch/claude-qa/rerun2.py, old vs new limits; outputs
  lint_before.txt / lint_after.txt): pass flips only peter_roll_perch (sbs-dodgeweb-20261006-133404) True -> False:
  27 roll rows over the roll's new 0 deg view limit. Other changes: peter_wall_dodge_perch camera_over 13 -> 91 rows
  (jump_dodge view limit 0); peter_charge_jump_perch one new cut finding at the hand-over 415 (0.01 m over 0.01);
  peter_zip_wings_perch camera_over 11 -> 1 (beam_idle); peter_swing_kick camera_lag 20 -> 18 rows; wings_climb_d150_perch
  camera_lag 14 -> 0 rows (glide grow); peter_air_tricks_perch same 2 rows, melee_air limit 0.2 -> 1.7 m.

## 4. Free-play fuzzer on main, whole map

- GTA (gta5b, play 1, 1800 rows): qafuzz1-20261006-172906 seeds 12000-12013 (stopped at 12014: `tp -485.2 304.0 83.3`
  timed out with Trevor at the Pillbox hospital respawn; the fuzzer now records that and goes on) and
  qafuzz2-20261006-183000 seeds 13000-13031: 46 scripts over all 16 world starts. Fatal hand-backs: wamtarget
  `targeting kind 6 (0xfaded0 / 0xfb56d0)` 18, `filter flag 0x80 (BotStateKnockUpCommunicator)` 3 (claude-wam);
  12011 air_ls_river frame 672 jump_dodge_land `swing anim: class 634155ef has no baked clip` (Crawl_ToJump_Land, not
  in bake_classes' lists); 13031 alamo_shore frame 889 run `ground: an air dodge from a ground state`; 13019 loop_267
  frame 1710 swing_release below all geometry at 335.4,-592.9,26.9 (the Pillbox metro shaft). No hang, no stuck.
- Offline (tse_game of main 6a4eca492, --world, 2400 rows, seeds 11000-11063): 43 of 64 threw: wamtarget 26 (claude-wam),
  `the hero entered water: the standalone has no water states` 15 (tse_game only), below all geometry 2
  (11036 paleto -152.7,6402.1,33.5; 11042 hills_rockface -455.4,287.8,79.3), one stuck (11015 air_hills_west: RT /
  A / zip input at the rock face, wall run idle while RT is held: MSM2's states on input, not a host loop).
- Fixed here: tse_game's ropes without a World (above); fuzz start air_fib_facade inside the FIB tower (above); the
  fuzzer's hang check counted standing idle as a hang (idle is now a rest state: the hero on foot is always hosted);
  an aborted tse_game's cut-off last row; a failed teleport ended the GTA run.
