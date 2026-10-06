# claude-freeplay: live play with a controller (2026-10-05)

## Coverage guard (host.cpp, world.cpp)

- `GtaWorld::covers(x, y)`: the xy box of the engine cache's in-region entities (`fmt::EntInRegion`, the import's
  region plus its 60 m entity margin) shrunk by `kCoverMargin` 60 m. Today's cache gives -1100,-1500 .. 700,100,
  which is `region_xy` of import_report.json; entity collision continues 60 m past every edge of it. `swing` status
  prints it as `cover=`.
- Outside it: no ground jump check, no air RT entry, `forceEnter` throws, and none of GTA's controls are disabled
  (A, LT, RT, melee are GTA's), nor is GTA's fall ragdoll held. Inside a traversal that leaves it: `exit("uncovered")`,
  GTA gets the ped with his velocity (on foot or in its fall), notice on screen.
- gta5b check: A + air RT at Sandy Shores 1700,3600: enters stays 0; same pad at Legion Square enters. Swinging east
  from 670,-620,110: `last_exit=uncovered` at x=709, Trevor lands upright on the freeway (GTA landing), notice shown.

## Play-build fatal hand-back (main.cpp core_tick, Host::recover)

- play.sh exports TREVORSWING_PLAY=1 (`play [0|1]` sets it in a running game). An exception out of the tick then:
  `evt fatal_handback frame= state= <what>`, a line in `<ctl>/play_fatals.txt`, Host::recover (exit("fatal") if
  active, rebuild as restart(), own entries off 3 s), and the message on screen for 12 s. Without it: hard fatal.
- gtactl treats only `evt fatal ` as fatal, so harness clients keep running over a hand-back.
- gta5b: `air_sling has no baked variant` in swing_jump (fuzz pad 5000_legion) handed back; Trevor upright, game ran on.
- Runtime `std::abort()`s on input paths became throws (recoverable in play): airtrick StateValue clock, HostMover
  unhosted paths, crawl curves, WallProbeWorld shape/platform.

## Free-play fuzzer (gta/harness/freeplay_fuzz.py)

- `offline <tse_game>`: random plausible pad scripts (A taps/charge, RT swings and releases, swing jumps, LT, LT+RT
  point zip + A launch, B, X/Y melee, LS, Back/D-pad/chords, mashing, stick-only runs) from 7 downtown starts (street,
  plaza, Maze Bank roof, four mid-air); tse_game prints `throw frame= host= state= what=`.
- `gta <out>`: the same scripts in a booted gta5b with `play 1`; each `fatal_handback` is a finding.

| fatal | where | live input | fix |
|---|---|---|---|
| air: not hosted: Dodge actor/component binding (21/28 scripts, fuzz0) | air.cpp TransitionJump, B in the air | yes | no-op without dodge states (predecessor) |
| HeroStateDodgeToWall: HeroStateJumpDodge not hosted (3/600) | dodgewall.cpp WallJump, A on a wall after a dodge | yes | no-op |
| wall grasp exit 2 (10/600), swing wall grasp exit (1/600) | ported.cpp wallGrasp (air, swing, swing kick): grasp whose first crawl step took a fall | yes | grasp declined, hero stays in his air state |
| unordered_map::at (5/600) | port/animgraph Graph::RefreshBindings: a clone's Insert ran UpdateBlends and dropped an emptied layer still in `order` | yes | skip the dropped layer (native slot count 0) |
| swing anim: air_sling / air_sling_lh has no baked variant (gta5b, 2 sessions) | swing_anim_graph.cpp | yes | claude-variants (8c71fb6fc, ed61d548b) |
| swing anim: no layer-0 instance pushed a pose (layer 0: f5b6c18d flags 00180200) (gta5b 6001_mazebank_plaza, twice) | swing_anim_graph.cpp GraphSwingAnim::layer, state wall_run: RT held running into a wall at the Maze Bank plaza | yes | anim owner; tse_game does not run this path, only GTA finds it |
| GTA hang watchdog crash: GTA5_Enhanced.exe+0x12c6eb writes 0 after 60 missed main-thread heartbeats (watchdog 0x12c4c0, docs/re-gta/boot.md) | gta5b twice: during fuzz pad 5000_legion (22:14) and with the game idle at Legion Square, no input sent, after 15 min (22:57). Older dumps on both instances (gta5 and gta5b CrashLogs) show the same address | not input | open: the dumps keep 0x200 bytes of stack per thread, no plugin frame on them; a >8 s stall caught with gdb had no plugin frame either |

Counts (offline, tse_game, 2400-frame scripts, seeds 2000-2599): before (main 6929a36d1 + predecessor's air dodge
fix) 19 of 600 scripts threw; after (main ff95ca760, claude-variants included) 0 of 600; seeds 3000-3899 on the fixed
tree 0 of 900. The anim-layer fatals only show in GTA (tse_game does not build GTA clip plays).

## 2026-10-06: fuzz rerun with hang detection, part-8 hand-back review, claude-bones review

### Hang detection (freeplay_fuzz.py)

- A hang is a hosted state other than REST (gta, beam_idle, wall_crawl) that holds the ped within 5 cm of one point,
  with no state change, for more than 3 s while the pad is idle (no button, trigger or left stick). Offline from
  tse_game's frames.csv (60 Hz), in GTA from the plugin's `log fuzz_<seed>` csv (game_ms). Scripts now let go of the
  pad for 3.5-5.5 s at random (6 % of moves) so every state gets the chance to end on its own.
- Check: the pole-top pivot pad (claude-pivot pj_40 rows 0-59, then 6 s idle, --ground 1) on build 77008982c (before
  the pivot fix): `hang: pivot_dismount holds the ped still for 6.0 s`; on ddd087aa7: no pivot hang.

### Counts (offline tse_game, 2400-frame scripts)

| seeds | before (main ddd087aa7) | after (327cbc4ce) |
|---|---|---|
| 2000-2599 | 1 throw, 0 hangs | 0 throws, 0 hangs |
| 3000-3599 | 2 throws, 0 hangs | 1 throw, 0 hangs |

GTA (gta5b, `play 1`, seeds 7000-7013, 1800 frames): before (main d594b220a) 0 findings in 14 scripts; after
(6bdb82423) 1: 7001 mazebank_plaza frame 1780, `swing anim: no layer-0 instance pushed a pose (layer 0: f5b6c18d
flags 00180200)` in wall_run (Wall_Run_Intro_R not pushed yet; the anim-layer fatal of the table above, third sighting,
GTA runs are not deterministic: the same pad passed in the before run). 0 hangs in both.

| finding | fix |
|---|---|
| `glide air state query in jump_land` / `jump_land_idle` (seeds 2052, 3450): TmUpdateInput runs the glide input test every frame the glide input is down; the host's AirState threw in ground states | the ground states answer 0 (none): Idle, Run, Roll and their children (JumpLand under Run, JumpLandIdle and IdleChargeJump under Idle, data/re/statedump) are not HeroStateJump 0xb245e90 |
| `air: no snapshot for jump type 23` (seed 3118, air_low_strawberry frame 2261): wall_run (graph WallRun_Corner_Glance_Release) -> jump with Jump type 0x17 | open: AirTuning has no kind 0x17. HeroStateJumpLocal_OnEnter calls with type 0x17 exist in data/recordings/dev/air-crest-1, dev/air_dodge, airtuning/swing_jump_chain_0256 (seq 57) and others (data/scratch/claude-freeplay/t17/scan.log); needs the airtuning.py kind, TSAIR018 and whatever 0xf3c0d0 / 0xf3c610 read for the type |
| `HostSprintMount: no clip playing on layer 0 at entry` (claude-handoff's handoff1-20261005-201946 air_tricks GTA frame 8955: a mount from GTA's ground 46 frames after a hand-back from hosted Run) | groundRunLayer requests the Run class on GTA's ground also when the last hosted state was Idle/Run (move_ Ground); the layer had emptied while GTA ran |

### Part-8 hand-back (claude-handoff's three commits, cherry-picked here: they were not on main)

- Ped collision off while hosted (feb967bd3 part): reverted. Switching GTA's collision off at any point in
  an episode made the grounded hand-back's held clip vanish: Trevor stood up in one frame (corners_turns_perch 397,
  slingshot 730). Experiments expcoll/expcoll2/expcoll3-20261006 (corners_turns_perch): collision given back at the
  exit, at the held clip's release, at the landing, 0.35 s after the release (the ped sank 0.25 m), or with
  SET_ENTITY_COMPLETELY_DISABLE_COLLISION: hand_back_snap spine 1205-1369 (limit 343), upright in one frame. Never off:
  no snap, the landing pose rises over ~8 frames. Kept: vehicle impulses from the mover's pushes, perch start freeze.
- Hand back only on the ground (59e614549 contact time) was not enough for air_tricks: its mount ends in Run on a
  parapet top that the traversal's world has and GTA's does not (GTA height above ground 17.95 m). With collision on
  GTA ran Trevor off it into its own fall for 80 rows (part8c 249-328). Now the hand-back also needs GTA's ground
  under the feet (Observed::hostGround = GET_ENTITY_HEIGHT_ABOVE_GROUND - 1 m, under 0.3 m).
- Held clip blends out once GTA plays it (6852ccfa4): kept.

### Part-8 review renders (diagnostic; copied to the Mac ~/Desktop/trevorswing-videos/handback-part8/ with notes)

Sessions part8e-20261006-030533 (corners_turns, air_tricks, fall_landing) and part8d-20261006-030145 (slingshot,
web_wings, jump_zips), build 0d1fbef50 (main + the handoff commits + the fixes above).

- corners_turns: hand_back_snap lint empty (was spine 1025-1369 with collision off); the landing crouch rises over ~8
  frames at 397. GTA then made him stumble and fall in this run (397-415), not in part8c (same hand-back code).
- air_tricks: frame 249 the mount ends in Run on the parapet and stays hosted (run, jump at 250): no GTA fall. Frame 430
  he leaves the covered area mid-fall (y > 100) and GTA takes him (coverage guard). The path differs from Peter's from
  227 (Peter jumps out of JumpLand, Trevor mounts). V1: the overlay's X / Lean on the mount and vault classes are
  Vault_Distance / Vault_Height in metres (2.35 / 1.08 here), not 0..1 grid values.
- fall_landing_perch: diverges at 225 (wall run where Peter swings); no hand-back in the window.
- slingshot: still snaps at the hand-back (730, lint neck 2856): the land roll (fastfall_land_roll, Trevor sitting at
  the ledge edge) ends at 729 and the graph puts Idle in at full weight on 730, which the hand-back holds. Peter lands
  standing. Not fixed.
- web_wings: zips 528-581 without a visible jump; no hand-back in the window.
- jump_zips: the crouched get-up at ~4.8 m/s (486-536) is the clip's: Peter does the same at the same speed; the
  hand-back at 541 is in a running pose and carries into GTA's run.

### claude-bones review: not merged

- Code: MinHook on GTA's motion-tree finish 0x22dd7c0, BoneOverride applies the crawl IK's end-joint turn/shift to
  Trevor's composed skeleton and solves on trevor.tsik; plus a finger contact rule. The hook and the solve are written
  carefully (locals rebuilt from solved objects, junk lanes kept, per-compose application).
- Data from its own GTA run with a crawl (bones-20261005-195155, 189 rows with IK, 175 applications): the contact rule's
  finger target is 0.21 m behind the wall plane on one arm (median finger height -0.213 m) and garbage on the other
  (4.4e35); the solve moved that arm's lowest finger from 0.018 m to 0.133 m into the wall. Its two TEMP commits debug
  exactly these contacts and rays (no log was written).
- Frames: aligned captures against the accepted crawl (crawl-20261005-190018): the hands leave the glass (right hand
  pulled to the face) where the accepted crawl has them on it. ~/Desktop/trevorswing-videos/crawl-hands/
  bones-vs-accepted.png.
- No current config reaches the crawl in GTA: gta/harness/sbs/peter_wallcrawl_perch.json (dev/peter_wallcrawl_ref_1005)
  goes zip, swing jump, fall, land; the accepted config's recording testset.1004-0159 was deleted, and the 1005 test set's
  peter_wallcrawl has other frame times (the same pad gives another path).
- Branch claude-bones left as it was (f4b9da9ff).

## 2026-10-06 (2): kinematic hosted ped, hand-back on a settled Idle / Run, Jump type 0x17, wall crawl config

### Ped physics while hosted (host.cpp enter / exit)

Experiment switch (not kept) over corners_turns, slingshot, web_wings, jump_zips, fall_landing (hp-20261006-032647):
drift = |GTA position at tick start - commanded| on hosted rows.

| mode | drift | GTA fall task while hosted | corners_turns hand-back 397 |
|---|---|---|---|
| collision on, dynamic (main) | 0.5-1.3 m on 278-759 rows per config | yes (tasks 422/423 from the first hosted jump; GTA landing, stumble, fall 59 rows after 849) | pose kept: GTA's fall task ignored the forced motion state |
| collision off (keepPhysics) | up to 1.08 m (the set velocity integrated) | no | upright in one frame |
| FREEZE_ENTITY_POSITION | 0.0 m on every hosted row | no | upright in one frame |

- The upright-in-one-frame snap is FORCE_PED_MOTION_STATE at the hand-back: on a ped whose GTA tasks are its idle
  on-foot ones (6, 10, 35, 38) the forced run drops the held secondary clip. Seen in the video, not in the bones csv
  (bones show a one-frame 20-27 deg Spine1-3 step only): video frames are the check for this. Tried and not helping:
  shouldReset / updateState / forceAIPreCameraUpdate, TASK_FORCE_MOTION_STATE, forcing one tick later (the drop moves
  with it), forcing during hosted ground states (the drop moves into jump_land), torso / head / arm IK off, ambient anims
  off, AF_NOT_INTERRUPTABLE on the held clip. No force: the pose holds but GTA brakes from 5 to 0.7 m/s (jump_zips walks
  away from a run); SET_PED_MIN_MOVE_BLEND_RATIO for 0.6 s does not stop the brake.
- Kept: frozen while hosted, thawed first thing in exit(). Hand-back on Idle / Run only once the hero graph's layer 0
  holds that class alone (ported.cpp groundHandBack): MSM2's crossfade from the landing / roll into Idle or Run plays
  hosted, the held clip is the Idle / Run class's, and the forced run replaces a run pose with GTA's run.
- hb2a-20261006-045327 / hb2b-20261006-050013 (renders --diagnostic, ~/Desktop/trevorswing-videos/handback-2 on the Mac):
  drift 0.0 m on every hosted row of all six; landing_falls empty on all six; hand_back_snap empty on all six.
  corners_turns hands back from Run at 414 (8.4 m/s) and 863 (9.4): runs on into GTA's run, every feel check passes.
  slingshot: the roll's end blends into Idle hosted, hand-back at 750 standing (was the sitting -> standing snap).
  jump_zips: Run at 555 (4.6 m/s) runs on. air_tricks: hand-back from Idle at 782. Remaining failures are not at the
  hand-back: slingshot root step 92 deg at 650 and swing_jump camera lag, jump_zips clavicle pose snap 454, web_wings
  glide camera step 738-740 and wall-run foot slide, air_tricks path divergence from 227 (camera inside Trevor ~690).
- Hand-over camera "0.26 m cut" (gta>jump, corners_turns 738): only in the raw follow-camera check (hcam, the Follow
  node). The displayed camera (SET_CAM = the blend from GTA's view node into Follow) passes camera_over_msm2 on all six.
- Not covered: a car driving into a frozen hosted ped hits a fixed body (the mover's own pushes still move vehicles).

### Jump type 0x17 (wall run corner hook's jump)

- Fuzz seed 3118 air_low_strawberry threw at 2261 in the fall after CornerHook's jump: the jump ran on the wall jump's
  kind (stand-in) and its fall read the config of driver +0x358 = 0x17. AirTuning kind 0x17 (driver vtable 0x5446e00,
  airtuning/swing_jump_chain_0256 seq 57), TSAIR019 = tsair18 + the kind (data/scratch/claude-freeplay/t17/splice19b.py);
  the wall jump stand-in is gone (enterJumpData(wallJump_.type)). Seed 3118 runs to the end (2457 rows); air_host passes
  (testset/abilities_ground has 26 Jump 0x17 vf41s, 0 mismatches).

### wall_run "no layer-0 instance pushed a pose"

- The single layer-0 instance (Wall_Run_Intro_R f5b6c18d) was requested after the frame's advance (the ground states
  advance the graph in their motion); MSM2 composed that frame before it. layer() is empty when every layer-0 instance is
  unclocked (updates 0) and AnimDriver keeps the playing clips; clocked instances without a pose still throw, now naming
  each instance's clock count. GTA fuzz 7000-7013 (gta5b, fuzzF-20261006-052457): 0 findings in 14 scripts (before:
  1, 7001 mazebank_plaza; intermittent, so this is not proof).

### Wall crawl config

- gta/harness/sbs/peter_wallcrawl_perch.json: same perch, heading 300 (tse_game over 21 headings 278.5-303 and 0.5 m
  shifts). GTA crawl2-20261006-050556: grasp 266 (Peter 251), crawl to the jump off at 439 (Peter 439), fall 484 (484),
  landing 569 (653). Same pilaster beside the glass as the accepted t1004 crawl (both videos in handback-2).

## 2026-10-06 (3): Trevor standing in a hosted fall / swing (feedback part 9 F1, wings-2 dive_pullup)

### What happened

- hb2b-20261006-050013 peter_air_tricks_perch rows 1310-1383 (fall, webzip_jump_fastfall_rh, phase 0.24) and
  wings2-before-20261006-114322 wings_climb_d150_perch rows 858-896 (swing, web_swing_kick_2rh_pull, phase 0.67): the
  host kept requesting the same clip, GTA stopped playing it (IS_ENTITY_PLAYING_ANIM 0), the pose blended to GTA's
  standing pose over 14 rows (the task's 0.25 s blend-out) and stayed until the graph requested a new clip. Same in
  crawl2-20261006-050556 wallcrawl rows 1250-1261 (zip). The clips are baked and were playing; nothing was missing.
- Cause (hook trace, gta-re TrevorSwingRE.asi on CTaskScriptedAnimation ShouldAbort 0x1a08be0 and the TASK_PLAY_ANIM
  handler 0x225d860; hb3idlerec-20261006-115555, hb3pa-20261006-120724): a story script, called from the script VM,
  plays MOVE_M@DRUNK@TRANSITIONS VERY_TO_MODERATE on the player with TASK_PLAY_ANIM flags 0x30 (upper body +
  secondary). A new secondary task aborts the running one (ShouldAbort priority 0, no event), so the host's
  TASK_SCRIPTED_ANIMATION ends. This is the drunk switch scenes' script (boot scenes -3068,130 / -146,867 /
  118,-1286 / 419,-788; the hb2b, crawl2 and wings2-before sessions all booted into one). It plays the transition
  ~24 s after the switch at -3068,130 and -146,867, once.
- Why only since the freeze (0c6e7ca8d): a frozen ped is not in the air or falling for GTA, so the script sees an
  idle player and plays the transition while hosted. Dynamic, the hosted ped was falling for GTA and the script
  waited: 0 drops of more than 3 rows in 148 renders of 10-05 / 10-06 before the freeze.
- Reproduction without the traversal (data/scratch/claude-freeplay/hb3/idle_drop.py: Trevor frozen, the host's
  blend sink holding a clip): drop at 24.5 / 24.1 / 24.7 s in hb3idle, hb3idlerec, hb3pa (drunk scenes, player control
  on); no drop in 60 s with player control off at the same scenes (hb3e1 at -146,867, hb3scene3 at -3068,130).
  AF_NOT_INTERRUPTABLE would not help: ShouldAbort aborts any scripted animation when the abort has no event.

### Fix (host.cpp)

- enter(): SET_PLAYER_CONTROL(false) after the freeze, exit() gives it back right after the thaw; recover() thaws and
  gives control back when enter() threw. Flags SPC_LEAVE_CAMERA_CONTROL_ON | ALLOW_PLAYER_DAMAGE |
  DONT_STOP_OTHER_CARS_AROUND_PLAYER | PREVENT_EVERYBODY_BACKOFF | ALLOW_PAD_SHAKE, so GTA treats the world around him
  as before. The pad still reaches the host (it reads the player control's ioValues; all eight configs played their
  pad scripts through, hb3-20261006-122828).

### Check (feelcheck.py anim_dropped)

- Fails a run when more than ANIM_DROP_MAX_ROWS = 3 consecutive traversal rows request a clip GTA does not play
  (anim_playing on the next row). New tasks start within 3 rows on all 148 renders; the 90 % anim_playing ratio let a
  74-row drop pass on a long run. Old sessions: hb2b air_tricks [360, 74, fall, webzip_jump_fastfall_rh], crawl2
  wallcrawl [156, 12, zip], wings2-before wings_climb (swing 858-896, 39 rows); every other handback-2 config [].

### Renders (hb3-20261006-122828, --diagnostic, ~/Desktop/trevorswing-videos/handback-3 on the Mac)

- All eight: anim_dropped [] (corners_turns, air_tricks, fall_landing, slingshot, web_wings, jump_zips, wallcrawl,
  wings_climb_d150 --to 688). Frames looked at: air_tricks fastfall pose through the whole fall (305-411), wings_climb
  kick pull pose through the swing (239-335). This session booted a sober scene, so these renders show no regression;
  the drunk case is covered by the idle reproduction above.
- Accepted behaviour kept: landing_falls [] and hand_back_snap [] on all except corners_turns landing_falls
  [[863, 980]]: after the hand-back at 863 GTA's own run (stick still forward) reaches the parapet 0.5 m further than in
  hb2a (frame times under load 28 vs idle; same velocities row for row from the hand-back at 414) and GTA vaults it and
  drops 1.7 m, landing upright at 993. GTA's locomotion, not the hand-back.
